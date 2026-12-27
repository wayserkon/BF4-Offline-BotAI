"""Predict nine-second on-foot continuity from one friendly snapshot (S05, C05).

Each example is the first sighting of a *new* infantry life in a team/slot
with a recorded previous life. Leaving a vehicle or returning after a missed
body read can also start a life. No spawn type, eligibility or cause of death
is inferred. Split whole rounds before fitting and keep the test set fixed.
"""
import argparse
import hashlib
from pathlib import Path

import numpy as np

if __package__:
    from .train_siege import fit, predict
else:
    from train_siege import fit, predict


COLUMNS = "sec frame slot life team x y z hp enemy manual flag owner fx fy fz end".split()
HORIZON = 9.0


def features(p, allies, engaged, flags, team):
    """All distances are 3D metres. Allies exclude the new soldier.

    flags contains [owner,x,y,z] per objective, including neutral objectives.
    No opposing soldier position or future observation enters this function.
    """
    targets = flags[flags[:, 0] != team, 1:]
    if not len(targets):
        return None
    distance = np.linalg.norm(targets-p, axis=1)
    goal = targets[distance.argmin()]
    local = np.linalg.norm(allies-p, axis=1)
    close = local < 16
    return np.minimum(1, [
        1, close.sum()/8, (local < 40).sum()/16, (close & (engaged > 0)).sum()/4,
        distance.min()/160, abs(goal[1]-p[1])/10,
        (np.linalg.norm(allies-goal, axis=1) < 32).sum()/8,
        np.mean(flags[:, 0] == team),
    ])


def extract(data):
    """Return [eight start features, same infantry life at +9 s].

    An absent body in a complete later snapshot is a negative observation.
    A missing snapshot, truncated tail or unknown start is censored instead.
    """
    if not len(data):
        return np.empty((0, 9))
    starts = np.r_[0, np.flatnonzero(np.diff(data[:, 1]))+1]
    sec, frame = data[starts, :2].T
    if (not np.isfinite(data[:, :5]).all() or np.any(np.diff(sec) <= 0)
            or np.any(np.diff(frame) <= 0)):
        raise ValueError("expected one chronological round")
    blocks = np.split(data, starts[1:])
    # Check the writer's frame terminator, not just the existence of a row.
    # A normal step is 0.25 s / ~15 ticks. Never join across a lost snapshot.
    indices = np.cumsum(np.diff(data[:, 1], prepend=data[0, 1]) != 0)
    ends = np.r_[starts[1:], len(data)]-1
    expected = np.zeros(len(data))
    expected[ends] = 1
    incomplete = (data[:, -1] != expected) | (data[:, 0] != sec[indices])
    incomplete |= ~np.isfinite(data[:, 5:11]).all(axis=1) | (data[:, 8] <= 0)
    broken = np.logical_or.reduceat(incomplete, starts)
    breaks = np.cumsum(broken | np.r_[False, (np.diff(sec) > .40) | (np.diff(frame) > 24)])

    order = np.argsort(data[:, 2], kind="stable")
    old, new = order[:-1], order[1:]
    if np.any((data[old, 2] == data[new, 2]) & (indices[old] == indices[new])):
        raise ValueError("duplicate slot in frame")
    # Only the transition row qualifies. Filtering a first row must not
    # turn the next position in that same life into a synthetic start.
    first = ((data[old, 2] == data[new, 2]) & (data[old, 4] == data[new, 4])
             & (data[new, 3] == data[old, 3]+1) & (data[new, 10] == 0))
    flag_ids = np.unique(data[np.isfinite(data[:, 11]), 11])
    rows = []
    for before, index in zip(old[first], new[first]):
        a, b = indices[before], indices[index]
        c = np.searchsorted(sec, sec[b]+HORIZON)
        if (c >= len(sec) or sec[c]-sec[b] > HORIZON+.40
                or broken[a] or breaks[c] != breaks[a]):
            continue
        r, group = data[index], blocks[b]
        slot, life, team = r[2:5]
        # Flags are distributed across unrelated rows of this snapshot.
        flags = group[np.isfinite(group[:, 11]), 11:16]
        if (team not in (1, 2) or len(flag_ids) < 2 or not np.isfinite(flags).all()
                or not np.array_equal(np.sort(flags[:, 0]), flag_ids)
                or not np.isin(flags[:, 1], (0, 1, 2)).all()):
            continue
        mates = group[(group[:, 4] == team) & (group[:, 2] != slot)]
        x = features(r[5:8], mates[:, 5:8], mates[:, 9], flags[:, 1:], team)
        if x is None:
            continue
        later = blocks[c]
        present = np.any((later[:, 2] == slot) & (later[:, 3] == life) & (later[:, 4] == team))
        rows.append([*x, int(present)])
    return np.asarray(rows).reshape(-1, 9)


def samples(path):
    with path.open(encoding="utf-8-sig") as stream:
        header = next(stream).strip().split(",")
        data = np.loadtxt(stream, delimiter=",", usecols=[header.index(k) for k in COLUMNS], ndmin=2)
    rows = extract(data)
    if not len(rows):
        raise ValueError(f"no usable new-life windows in {path}")
    return rows


def brier(data, baseline, weights):
    y = data[:, -1]
    p = predict(data[:, :-1], weights)
    return np.mean((baseline-y)**2), np.mean((p-y)**2)


def train(train_paths, holdout, extra=()):
    """Require improvement on each primary holdout and the pooled validation."""
    if not train_paths or not holdout:
        raise ValueError("supply training and primary holdout rounds")
    rounds = [*train_paths, *holdout, *extra]
    if len({hashlib.sha256(p.read_bytes()).digest() for p in rounds}) != len(rounds):
        raise ValueError("duplicate round or copied trace across splits")
    data = np.vstack([samples(p) for p in train_paths])
    baseline = data[:, -1].mean()
    if not 0 < baseline < 1:
        raise ValueError("training needs both outcomes")
    weights = fit(data).astype(np.float32)
    print(f"train rounds={len(train_paths)} n={len(data)} mean={baseline:.5f}")
    tests = [samples(p) for p in [*holdout, *extra]]
    passed = True
    for j, (path, test) in enumerate(zip([*holdout, *extra], tests)):
        base, model = brier(test, baseline, weights)
        primary = j < len(holdout)
        if primary and not model < base:
            passed = False
        print(f"{'primary' if primary else 'extra'} {path.parent.name} n={len(test)} "
              f"mean={test[:, -1].mean():.5f} Brier baseline={base:.6f} fitted={model:.6f}")
    pooled = np.vstack(tests)
    base, model = brier(pooled, baseline, weights)
    print(f"pooled rounds={len(tests)} n={len(pooled)} Brier baseline={base:.6f} fitted={model:.6f}")
    if not passed or not model < base:
        raise ValueError("failed held-out Brier gate, weights not exported")
    return weights


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("train", nargs="+", type=Path)
    parser.add_argument("--holdout", nargs="+", required=True, type=Path)
    parser.add_argument("--extra", nargs="*", type=Path, default=[])
    parser.add_argument("--out", type=Path)
    args = parser.parse_args()
    weights = train(args.train, args.holdout, args.extra)
    if args.out:
        values = ", ".join(f"{w:.9f}f" for w in weights)
        args.out.write_text(
            "/* Learning/train_relay.py. P(same observed infantry life at +9 s). */\n"
            "#pragma once\nstatic const float bp_relay_w[8]={\n    " + values + "\n};\n",
            encoding="ascii")


if __name__ == "__main__":
    main()
