"""Learn short-window movement risk on a dry NAV5 graph, offline only.

Training labels are derived from complete recorded matches. The predictor
uses the grid alone at inference. Predictions are soft path costs, never
evidence that a door is closed or a wall is traversable.
"""
import argparse
import hashlib
import json
from dataclasses import dataclass
from pathlib import Path

import numpy as np

if __package__:
    from .env import NavigationEnv, ACTION_FEATURES, episode
    from .grid import load_grid
else:
    from env import NavigationEnv, ACTION_FEATURES, episode
    from grid import load_grid


# First ten columns are shared with compare_motion.py. Optional combat and
# order columns are deliberately required for training, not for viewing.
FIELDS = 'sec count slot life team x y z yaw hp mode enemy manual hold cover give place tx tz'.split()
WIDTH = 13  # 3 seconds at 4 Hz, both endpoints included


def windows(path, allow_partial=False):
    """Yield disjoint intent-filtered windows, one life and team at a time."""
    with Path(path).open(encoding='utf-8-sig') as stream:
        names = stream.readline().strip().split(',')
    if len(set(names)) != len(names):
        raise ValueError('Duplicate CSV field names')
    missing = set(FIELDS) - set(names)
    if missing and not (allow_partial and missing <= {'hold', 'cover', 'give', 'place'}):
        raise ValueError(f"{path.name} lacks {sorted(missing)}")
    keep = [i for i, field in enumerate(FIELDS) if field in names]
    columns = [names.index(FIELDS[i]) for i in keep]
    if 'end' in names:
        columns.append(names.index('end'))
    data = np.loadtxt(path, delimiter=',', skiprows=1, ndmin=2, usecols=columns)
    if 'end' in names:
        if not len(data) or data[-1, -1] != 1:
            raise ValueError('Incomplete final frame')
        data = data[:, :-1]
    if missing:
        complete = np.zeros((len(data), len(FIELDS)))
        complete[:, keep] = data
        data = complete
    # The live sampler uses NaN for absent destinations. Keep the position
    # in the movement record but never use an unknown goal as intent.
    if not len(data) or not np.isfinite(data[:, :17]).all() or (np.diff(data[:, 0]) < 0).any():
        raise ValueError("Require time-ordered finite observations")
    for slot in np.unique(data[:, 2]):
        a = data[data[:, 2] == slot]
        dt = np.diff(a[:, 0])
        cut = ((dt <= 0) | (dt > .43) | (np.diff(a[:, 3]) != 0) | (np.diff(a[:, 4]) != 0) |
               (np.linalg.norm(np.diff(a[:, 5:8], axis=0), axis=1) > 4))
        for life in np.split(a, np.flatnonzero(cut)+1):
            n = len(life)//WIDTH
            if not n:
                continue
            block = life[:n*WIDTH].reshape(n, WIDTH, -1)
            start = block[:, 0]
            goal_distance = np.linalg.norm(start[:, [5, 7]]-start[:, 17:19], axis=1)
            good = ((abs(block[:, -1, 0]-start[:, 0]-3) <= .16) &
                    (np.ptp(block[:, :, 9], axis=1) <= .1) &
                    (block[:, :, 10] == 3).all(1) & (block[:, :, 11:17] == 0).all((1, 2)) &
                    np.isfinite(goal_distance) & (goal_distance >= 8))
            if good.any():
                yield block[good, :, 5:8]


def samples(grid, paths, allow_partial=False):
    starts, labels, runs, pairs = [], [], [], []
    for path in paths:
        tag = path.with_suffix('.map')
        if tag.exists() and tag.read_text(encoding='ascii').strip() != grid.name:
            raise ValueError(f"Recorded map differs from {grid.name}")
        blocks = list(windows(path, allow_partial))
        if not blocks:
            raise ValueError(f"No eligible windows in {path}")
        xyz = np.concatenate(blocks)
        a, b = xyz[:, 0], xyz[:, -1]
        travel = np.linalg.norm(b-a, axis=1)
        stalled = (travel < 3) & (np.ptp(xyz[:, :, 1], axis=1) < 1.6)
        src = grid.nearest(a, radius=2, height=.8)
        dst = grid.nearest(b, radius=2, height=.8)
        good = src >= 0
        if good.mean() < .5:
            raise ValueError(f"Fewer than half of starts match {grid.name} in {path}")
        starts.append(src[good])
        labels.append(stalled[good])
        pairs.append(np.column_stack((src, dst))[good & (dst >= 0) & (travel > 10)])
        runs.append(dict(run=path.parent.name if path.name == 'trace.csv' else path.stem,
                         windows=len(src), matched=int(good.sum()), slow=int(stalled[good].sum())))
    return np.concatenate(starts), np.concatenate(labels).astype(float), runs, np.concatenate(pairs)


def features(grid):
    """Graph convolution inputs [X, D^-1 A X] with directed dry neighbors.

    Tanh(X W + D^-1 A X V + b) learns how much each local feature and
    its neighboring mean contribute. There are no world coordinates,
    map identifiers, soldier IDs, outcomes or future signals in X.
    """
    links = grid.neighbors
    connected = links >= 0
    valid = np.maximum(links, 0)
    degree = connected.sum(axis=1)
    denom = np.maximum(degree, 1)
    other = np.bincount(grid.ids//6)[grid.ids//6]-1
    dy = (grid.xyz[valid, 1]-grid.xyz[:, 1:2])*connected
    reciprocal = (links[valid, (np.arange(8)+4)%8] == np.arange(len(links))[:, None]) & connected
    x = np.column_stack((degree/8, connected[:, ::2].sum(1)/4,
                         (connected[:, :4] & connected[:, 4:]).sum(1)/4,
                         reciprocal.sum(1)/denom, dy.max(1), -dy.min(1),
                         abs(dy).sum(1)/denom, np.minimum(other, 3),
                         (abs(dy) > .5).sum(1)/denom))
    # Accumulate by direction to avoid an N x 8 x features temporary.
    avg = np.zeros_like(x)
    for i in range(8):
        avg += x[valid[:, i]]*connected[:, i:i+1]
    return np.column_stack((x, avg/denom[:, None]))


def matmul(x, y):
    # Small batches on Windows can spend more time dispatching BLAS
    # threads than multiplying these narrow feature matrices.
    return np.einsum('ij,jk->ik', x, y)


def sigmoid(z):
    return 1/(1+np.exp(-np.clip(z, -30, 30)))


@dataclass
class Policy:
    mean: np.ndarray
    scale: np.ndarray
    encoder: np.ndarray
    head: np.ndarray

    def predict(self, x):
        hidden = np.tanh(matmul(normalized(x, self.mean, self.scale), self.encoder))
        return sigmoid(np.einsum('ij,j->i', hidden, self.head[:-1])+self.head[-1])

    def risk(self, grid):
        return self.predict(features(grid))

    def save(self, path):
        np.savez_compressed(path, version=1, mean=self.mean, scale=self.scale,
                            encoder=self.encoder, head=self.head)


def load_policy(path):
    with np.load(path, allow_pickle=False) as data:
        if data['version'].item() != 1:
            raise ValueError("Unsupported model version")
        arrays = [data[k] for k in ('mean', 'scale', 'encoder', 'head')]
        for value, shape in zip(arrays, ((18,), (18,), (19, 12), (13,))):
            if value.shape != shape or not np.isfinite(value).all():
                raise ValueError("Invalid navigation model")
        if (arrays[1] <= 0).any():
            raise ValueError("Invalid feature scales")
        return Policy(*arrays)


def normalized(x, mean, scale):
    return np.column_stack((np.clip((x-mean)/scale, -5, 5), np.ones(len(x))))


def fit(x, y, seed, epochs=100):
    """Full-batch Adam on a one-layer graph convolution and logistic head."""
    if not len(y) or not 0 < y.mean() < 1:
        raise ValueError("Need both moving and low-progress observations")
    rng = np.random.default_rng(seed)
    mean, scale = x.mean(0), np.maximum(.03, x.std(0))
    z = normalized(x, mean, scale)
    w = rng.normal(0, .18, (z.shape[1], 12))
    out = np.r_[rng.normal(0, .1, 12), np.log(y.mean()/(1-y.mean()))]
    moments = [(np.zeros_like(p), np.zeros_like(p)) for p in (w, out)]
    for step in range(1, epochs+1):
        h = np.tanh(matmul(z, w))
        diff = (sigmoid(np.einsum('ij,j->i', h, out[:-1])+out[-1])-y)/len(y)
        head = np.r_[np.einsum('ij,i->j', h, diff), diff.sum()]
        hidden = matmul(z.T, diff[:, None]*out[:-1]*(1-h*h))
        for p, gradient, (m, v) in zip((w, out), (hidden, head), moments):
            gradient[:-1] += 1e-4*p[:-1]
            m[:] = .9*m+.1*gradient
            v[:] = .999*v+.001*gradient**2
            p -= .025*m/(1-.9**step)/(np.sqrt(v/(1-.999**step))+1e-8)
    return Policy(mean, scale, w, out)


def evaluate(y, prediction, prior):
    """Brier score and AUC. Rank ties contribute half a pair."""
    _, idx = np.unique(prediction, return_inverse=True)
    positive = np.bincount(idx.ravel(), weights=y)
    negative = np.bincount(idx.ravel(), weights=1-y)
    total = positive.sum()*negative.sum()
    auc = (positive @ (negative.cumsum()-.5*negative))/total if total else None
    return dict(n=len(y), slow=int(y.sum()), rate=float(y.mean()),
                baseline_brier=float(np.mean((prior-y)**2)),
                model_brier=float(np.mean((prediction-y)**2)), auc=auc)


def external(folder, grid_path, trace_path):
    """Score a new trial with existing weights and prior; no fitting or writes."""
    result = json.loads((folder/'metrics.json').read_text(encoding='utf-8'))
    path = folder/'policy.npz'
    if hashlib.sha256(path.read_bytes()).hexdigest() != result['model_sha256']:
        raise ValueError('Model does not belong to this metrics file')
    policy = load_policy(path)
    grid = load_grid(grid_path)
    with trace_path.open(encoding='utf-8-sig') as stream:
        missing = sorted(set(FIELDS) - set(stream.readline().strip().split(',')))
    nodes, truth, runs, pairs = samples(grid, [trace_path], allow_partial=True)
    risk = policy.risk(grid)
    scores = dict(map=grid.name, omitted_filters=missing, runs=runs,
                  **evaluate(truth, risk[nodes], result['prior']))
    if 'actor' in result:
        with np.load(folder/'actor.npz', allow_pickle=False) as data:
            weights = data['weights']
            if (data['features'].tolist() != list(ACTION_FEATURES) or
                    not np.isfinite(weights).all() or
                    not np.array_equal(weights, [result['actor']['weights'][k]
                                                  for k in ACTION_FEATURES])):
                raise ValueError('Actor does not belong to this metrics file')
        scores['actor'] = score_actor(grid, risk, pairs, weights, result['seed'])
    return scores


def preview_pairs(grid, rng, count):
    """Use only actual links to create a set of preview goals on an unseen map."""
    starts = rng.permutation(np.flatnonzero((grid.neighbors >= 0).sum(1) >= 3))
    pairs = []
    for start in starts[:200]:
        frontier = [int(start)]
        visited = set(frontier)
        for _ in range(16):
            layer = []
            for u in frontier:
                for v in grid.neighbors[u].tolist():
                    if v >= 0 and v not in visited:
                        visited.add(v)
                        layer.append(v)
            frontier = layer
            if not layer:
                break
        if frontier:
            delta = abs(grid.xyz[frontier, 1]-grid.xyz[start, 1])
            pairs.append((int(start), frontier[int(delta.argmax())]))
        if len(pairs) >= count:
            break
    return np.asarray(pairs, int).reshape(-1, 2)


def routes(grid, risk, pairs, rng, count, source):
    """Replay both planners on shared queries. A pass means graph validity only."""
    env = NavigationEnv(grid, risk)
    if not len(pairs):
        return dict(requested=0, compared=0, changed=0, missed=0), []
    picks = rng.permutation(len(pairs))[:count]
    cases, misses = [], 0
    for index in picks:
        start, goal = map(int, pairs[index])
        base = env.plan(start, goal, baseline=True)
        learned = env.plan(start, goal)
        if not base or not learned:
            misses += 1
            continue
        cases.append(dict(map=grid.name, source=source, start=start, goal=goal,
                          baseline=base, learned=learned,
                          before=env.replay(base), after=env.replay(learned)))
    changed = sum(c['baseline'] != c['learned'] for c in cases)
    # Prefer a visually distinct route in the viewer. The summary counts
    # every query, including unchanged paths and search misses.
    cases.sort(key=lambda c: (c['learned'] != c['baseline'],
                              abs(grid.xyz[c['start'], 1]-grid.xyz[c['goal'], 1])), reverse=True)
    return dict(requested=len(picks), compared=len(cases), missed=misses, changed=changed), cases[:3]


def reinforce(grid, forecast, starts, y, pairs, seed, episodes):
    """Train a local softmax actor on the graph, separately from A*.

    Rewards use training-only observed low-progress frequencies, smoothed
    toward the training mean with two pseudo-observations per cell.
    The policy sees only its local features and the fitted forecast.
    """
    if not len(pairs):
        raise ValueError("No eligible crossing episodes")
    rng = np.random.default_rng(seed)
    total = np.bincount(starts, minlength=len(grid.xyz))
    low = np.bincount(starts, weights=y, minlength=len(grid.xyz))
    env = NavigationEnv(grid, (low+2*y.mean())/(total+2))
    weights = np.zeros(len(ACTION_FEATURES))
    weights[0] = 1.5
    # REINFORCE with a moving average control variate and delayed returns.
    baseline = 0.
    grad = np.zeros_like(weights)
    for i in range(episodes):
        start, goal = pairs[rng.integers(len(pairs))]
        _, rewards, dlog = episode(env, forecast, weights, start, goal, rng)
        future = 0.
        returns = np.empty(len(rewards))
        for t in range(len(rewards)-1, -1, -1):
            future = rewards[t]+.96*future
            returns[t] = future
        if len(returns):
            grad += (returns-baseline) @ dlog / 20
            baseline = .98*baseline+.02*returns.mean()
        if i % 16 == 15 or i == episodes-1:
            weights += .15*grad/max(16., np.linalg.norm(grad))
            grad.fill(0)
    return weights


def score_actor(grid, forecast, pairs, weights, seed):
    """Hold out full matches. Neither control policy calls the route planner."""
    rng = np.random.default_rng(seed)
    env = NavigationEnv(grid)
    chosen = pairs[rng.permutation(len(pairs))[:256]]
    greedy = np.zeros_like(weights)
    greedy[0] = 1
    result = dict(episodes=len(chosen), budget=24)
    for name, w in [('greedy', greedy), ('trained', weights)]:
        reached = revisits = 0
        for a, b in chosen:
            ok, _, _ = episode(env, forecast, w, a, b)
            reached += int(ok)
            revisits += int(env.steps+1 > len(env.visited))
        result[name] = dict(reached=reached, revisited=revisits)
    return result


def train(args):
    if bool(args.transfer) != bool(args.transfer_trace):
        raise ValueError("Use --transfer and --transfer-trace together")
    groups = args.train + args.holdout + (args.transfer_trace or [])
    hashes = [hashlib.sha256(path.read_bytes()).hexdigest() for path in groups]
    if len(set(hashes)) != len(hashes):
        raise ValueError("Duplicate match data, including byte-identical copies")
    grid = load_grid(args.grid)
    starts, y, train_runs, training_pairs = samples(grid, args.train)
    x = features(grid)
    policy = fit(x[starts], y, args.seed)
    prior = float(y.mean())
    result = dict(version=1, seed=args.seed, map=grid.name, prior=prior,
                  train=dict(runs=train_runs, **evaluate(y, policy.predict(x[starts]), prior)),
                  routes=[], maps={})
    if args.actor_episodes:
        weights = reinforce(grid, policy.predict(x), starts, y, training_pairs, args.seed,
                            args.actor_episodes)
        result['actor'] = dict(episodes=args.actor_episodes, algorithm='REINFORCE',
                               weights=dict(zip(ACTION_FEATURES, weights.tolist())))
    for split, path, files in [('holdout', args.grid, args.holdout),
                               ('transfer', args.transfer, args.transfer_trace)] + [
                                   ('preview', p, None) for p in args.preview_grid]:
        if path is None:
            continue
        current = grid if split == 'holdout' else load_grid(path)
        if current.name in result['maps']:
            raise ValueError(f"Map repeated across evaluation splits: {current.name}")
        info = dict(split=split, sha256=hashlib.sha256(path.read_bytes()).hexdigest())
        rng = np.random.default_rng(args.seed)
        risk = policy.risk(current)
        if files:
            nodes, truth, runs, pairs = samples(current, files)
            info.update(runs=runs, **evaluate(truth, risk[nodes], prior))
            if args.actor_episodes:
                info['actor'] = score_actor(current, risk, pairs, weights, args.seed)
                print(current.name, 'actor', info['actor'])
            print(current.name, 'held-out', info['n'], 'baseline', info['baseline_brier'],
                  'model', info['model_brier'], 'auc', info['auc'])
        else:
            pairs = preview_pairs(current, rng, args.queries)
        info['plans'], display = routes(current, risk, pairs, rng, args.queries, split)
        result['routes'] += display
        result['maps'][current.name] = info
        print(current.name, 'plans', info['plans'])
    args.out.mkdir(parents=True, exist_ok=False)
    policy.save(args.out/'policy.npz')
    if args.actor_episodes:
        np.savez_compressed(args.out/'actor.npz', weights=weights, features=ACTION_FEATURES)
    result['model_sha256'] = hashlib.sha256((args.out/'policy.npz').read_bytes()).hexdigest()
    (args.out/'metrics.json').write_text(
        json.dumps(result, ensure_ascii=False, indent=2, allow_nan=False)+'\n', encoding='utf-8')
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--grid', type=Path, required=True)
    parser.add_argument('--score', type=Path, nargs=2, metavar=('MODEL_DIR', 'TRACE'),
                        help='Only evaluate a frozen model on one fresh recording')
    parser.add_argument('--train', nargs='+', type=Path)
    parser.add_argument('--holdout', nargs='+', type=Path)
    parser.add_argument('--transfer', type=Path)
    parser.add_argument('--transfer-trace', nargs='+', type=Path)
    parser.add_argument('--preview-grid', action='append', default=[], type=Path)
    parser.add_argument('--out', type=Path)
    parser.add_argument('--seed', type=int, default=156)
    parser.add_argument('--queries', type=int, default=12)
    parser.add_argument('--actor-episodes', type=int, default=0,
                        help='Additionally train a local agent on the offline grid')
    args = parser.parse_args()
    if args.score:
        if any((args.train, args.holdout, args.out, args.preview_grid, args.transfer,
                args.transfer_trace, args.actor_episodes)):
            parser.error('Use --score with --grid and no training options')
        print(json.dumps(external(args.score[0], args.grid, args.score[1]), allow_nan=False, indent=2))
        return
    if not args.train or not args.holdout or not args.out:
        parser.error('Training requires --train, --holdout and --out')
    if args.queries <= 0 or args.actor_episodes < 0:
        parser.error('Use at least one route query and a non-negative episode count')
    train(args)


if __name__ == '__main__':
    main()
