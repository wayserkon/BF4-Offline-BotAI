"""Refit split/join returns from completed trials, preserving frozen corner weights."""
import argparse
from pathlib import Path
import re

from metro_flanks import segment
from train_field_returns import fit, network, np, predict


def samples(lines):
    """One row per resolved choice. Keep repeats in training at their observed frequency."""
    prefix = 'formation: sample '
    raw = [line[len(prefix):] for line in lines if line.startswith(prefix)]
    if not raw:
        raise ValueError('No resolved formation choices')
    rows = np.loadtxt(raw, comments=None, ndmin=2)
    if (rows.shape[1] != 11 or not np.isfinite(rows).all() or
            not np.isin(rows[:, 0], (0, 1)).all() or
            not ((rows[:, 1] >= 0) & (rows[:, 1] <= 1)).all() or
            not (rows[:, 2] == 1).all() or (np.abs(rows[:, 2:]) > 1).any()):
        raise ValueError('Malformed formation training record')
    return rows


def datasets(archive, training, holdout):
    """The archive predates the snapshots. Read exactly one generation per snapshot."""
    with archive.open(encoding='utf8', errors='replace') as src:
        history = samples(line[9:] for line in src if re.match(r'^\d\d:\d\d:\d\d ', line))
    paths = [p.resolve() for p in [*training, *holdout]]
    if len(set(paths)) != len(paths):
        raise ValueError('A trial directory was supplied twice')
    trials = [samples(text for _, text in segment(p, None)) for p in paths]
    if len({rows.tobytes() for rows in [history, *trials]}) != len(trials) + 1:
        raise ValueError('Duplicate formation trial')
    return np.vstack([history, *trials[:len(training)]]), trials[len(training):]


def unseen(train, tests):
    """Exclude repeated openers by features alone, independent of arm and outcome."""
    seen = set(map(tuple, train[:, 2:]))
    fresh = []
    for test in tests:
        keep = []
        for row in test:
            key = tuple(row[2:])
            keep.append(key not in seen)
            seen.add(key)
        fresh.append(test[keep])
    return fresh


def errors(train, weights, test):
    x, y = test[:, 1:], test[:, 0]
    _, ridge = fit(train)
    estimates = (train[:, 0].mean(), x @ ridge, predict(weights, x))
    return np.array([np.mean((estimate - y)**2) for estimate in estimates])


def check(name, scores):
    if not np.isfinite(scores).all() or scores[2] >= .98 * min(scores[:2]):
        raise ValueError(f'{name} did not clear both baselines by 2%')


def train_pair(train, tests):
    novel = unseen(train, tests)
    models = {}
    for arm, name in enumerate(('split', 'join')):
        def chosen(rows):
            return rows[rows[:, 0] == arm, 1:]
        training = chosen(train)
        all_rows = chosen(np.vstack(tests))
        unique = chosen(np.vstack(novel))
        if len(training) < 400 or len(unique) < 100:
            raise ValueError(f'Insufficient {name} samples')
        # Validate the actual exported parameters. Never refit on the held-out matches.
        model = [w.astype(np.float32) for w in network(training)]
        print(name, 'train', len(training), 'MSE: mean, ridge, MLP')
        for cohort, rows in (('all', all_rows), ('unseen', unique)):
            scores = errors(training, model, rows)
            print(cohort, len(rows), *(f'{v:.8f}' for v in scores))
            check(name, scores)
        for i, match in enumerate(novel, 1):
            rows = chosen(match)
            if len(rows):
                print('unseen match', i, len(rows), *(f'{v:.8f}' for v in errors(training, model, rows)))
        models[name] = model
    return models


def render(header, models):
    """Only touch the enable flag and the two formation networks."""
    newline = '\r\n' if '\r\n' in header else '\n'
    if re.findall(r'(?m)^static const float bpf_corner_([abcd])\[', header) != list('abcd'):
        raise ValueError('Missing frozen corner model')
    base, flags = re.subn(r'(?m)^#define BPF_PAIRED [01](?=\r?$)', '#define BPF_PAIRED 1', header)
    base = re.sub(r'(?m)^static const float bpf_(split|join)_[abcd]\[.*\r?\n?', '', base)
    if flags != 1 or set(models) != {'split', 'join'}:
        raise ValueError('Expected a complete pair and a single BPF_PAIRED switch')
    lines = []
    for name in ('split', 'join'):
        weights = models[name]
        if [w.shape for w in weights] != [(9, 16), (16,), (16, 1), (1,)]:
            raise ValueError('Unexpected return network shape')
        for key, w in zip('abcd', weights):
            if not np.isfinite(w).all():
                raise ValueError('Non-finite return weights')
            values = ','.join(f'{v:.9e}f' for v in w.flat)
            lines.append(f'static const float bpf_{name}_{key}[{w.size}]={{{values}}};')
    return base.rstrip('\r\n') + newline + newline.join(lines) + newline


if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--archive', type=Path, required=True, help='Earlier, training-only aggregate log')
    p.add_argument('--train', nargs='+', type=Path, required=True, help='Completed trial directories')
    p.add_argument('--holdout', nargs='+', type=Path, required=True, help='Later, independent trials')
    p.add_argument('--baseline', type=Path, default=Path(__file__).resolve().parents[1]/'BotPolicy/field_returns.h')
    p.add_argument('--output', type=Path, required=True)
    args = p.parse_args()
    pair = train_pair(*datasets(args.archive, args.train, args.holdout))
    body = render(args.baseline.read_bytes().decode('ascii'), pair)
    args.output.write_bytes(body.encode('ascii'))
