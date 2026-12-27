"""Learn infantry progress and team stalls from local navigation traces, split by round."""
import argparse
from pathlib import Path
import numpy as np


def samples(path):
    names = "sec slot life team x y z hp enemy manual medic frame flag owner fx fy fz".split()
    with path.open(encoding="utf-8-sig") as stream:
        header = next(stream).strip().split(",")
        data = np.loadtxt(stream, delimiter=",", usecols=[header.index(k) for k in names], ndmin=2)
    frames, starts = np.unique(data[:, 11], return_index=True)
    if np.any(np.diff(starts) <= 0):
        raise ValueError(f"out of order frames in {path}")
    blocks = np.split(data, starts[1:])
    rows, routes = [], []
    next_at = frames[0] + 1800
    for stamp, block in zip(frames, blocks):
        if stamp < next_at:
            continue
        next_at = stamp + 165
        idx = np.searchsorted(frames, stamp+352)
        if idx >= len(frames) or frames[idx] > stamp+375:
            continue
        later = {(r[3], r[1], r[2]): r[4:7] for r in blocks[idx]}
        flags = block[np.isfinite(block[:, 12]), 13:17]
        if len(flags) < 2 or not flags[:, 0].any():
            continue
        for team in (1, 2):
            dest = flags[flags[:, 0] != team, 1:]
            group = block[block[:, 3] == team]
            if not len(dest) or len(group) < 3:
                continue
            p = group[:, 4:7]
            dist = np.linalg.norm(p[:, None] - dest, axis=2)
            goal = dest[dist.argmin(1)]
            d = dist.min(1)
            local = np.linalg.norm(p[:, None] - p, axis=2)
            near = (local < 16) & ~np.eye(len(group), dtype=bool)
            engaged = group[:, 8]
            crowd = np.minimum(1, near.sum(1)/8)
            contact = np.minimum(1, (near @ engaged)/4)
            ahead = np.minimum(1, ((np.linalg.norm(goal[:, None] - p, axis=2) <
                                    d[:, None]-4) & (local < 32)).sum(1)/6)
            height = np.minimum(1, abs(p[:, 1]-goal[:, 1])/10)
            range_ = np.minimum(d/160, 1)
            hp = np.minimum(1, group[:, 7]/100)
            x = np.column_stack([np.ones(len(p)), hp, engaged, group[:, 10], range_,
                                 height, crowd, contact, ahead, crowd*contact,
                                 range_*range_, hp*engaged])
            # Score each possible destination, not just the nearest. Approximate
            # the main clash from friendly combatants only. No target positions.
            hot = p[engaged > 0]
            centre = (hot if len(hot) >= 2 else p).mean(axis=0)
            separation = np.minimum(1, np.linalg.norm(dest-centre, axis=1)/160)
            local_fire = np.minimum(1, (dist[engaged > 0] < 44).sum(0)/4)
            support = np.minimum(1, (dist < 32).sum(0)/7)
            offset = np.minimum(1, np.linalg.norm(p-centre, axis=1)/70)
            for j, r in enumerate(group):
                if r[9] or not np.all(np.isfinite(x[j])):
                    continue
                q = later.get((team, r[1], r[2]))
                for k, point in enumerate(dest):
                    if dist[j, k] < 24:
                        continue
                    fraction = min(1, dist[j, k]/240)
                    routes.append([1, hp[j], engaged[j], crowd[j], contact[j], offset[j],
                                   fraction, fraction**2, min(1, abs(p[j, 1]-point[1])/10),
                                   separation[k], local_fire[k], support[k],
                                   int(q is not None and np.linalg.norm(q-point) <= dist[j, k]-10)])
                if d[j] < 18:
                    continue
                # No credit for a respawn or a new objective closer to the soldier.
                advanced = q is not None and np.linalg.norm(q-goal[j]) <= d[j]-9
                rows.append([*x[j], int(advanced)])
    if not rows or not routes:
        raise ValueError(f"no complete infantry windows in {path}")
    return np.asarray(rows), np.asarray(routes)


def predict(x, weights):
    return 1 / (1 + np.exp(-np.clip(x @ weights, -30, 30)))


def fit(data):
    x, y = data[:, :-1], data[:, -1]
    w = np.zeros(x.shape[1])
    penalty = np.diag([0]+[3.]*(len(w)-1))
    for _ in range(20):
        p = predict(x, w)
        step = np.linalg.solve((x.T*(p*(1-p))) @ x + penalty, x.T @ (p-y) + penalty @ w)
        w -= step
        if np.linalg.norm(step) < 1e-7:
            break
    return w


def fronts(path):
    """One sample per side every three seconds, with an untouched 9 s future.

    A death, disappearance or a different life never earns progress. Keep
    the same destination for both comparisons, including during a flag flip.
    """
    names = "frame slot life team x y z hp enemy flag owner fx fy fz".split()
    with path.open(encoding="utf-8-sig") as stream:
        header = next(stream).strip().split(",")
        data = np.loadtxt(stream, delimiter=",", usecols=[header.index(k) for k in names], ndmin=2)
    frames, starts = np.unique(data[:, 0], return_index=True)
    if np.any(np.diff(starts) <= 0):
        raise ValueError(f"out of order frames in {path}")
    blocks = np.split(data, starts[1:])
    rows = []
    next_at = frames[0]+900
    for stamp, block in zip(frames, blocks):
        if stamp < next_at:
            continue
        next_at = stamp+180
        a, b = np.searchsorted(frames, [stamp-188, stamp+532])
        if b >= len(frames) or frames[b]-stamp > 552 or stamp-frames[a] < 168:
            continue
        past, future = [{(r[3], r[1], r[2]): r[4:7] for r in blocks[k]} for k in (a, b)]
        flags = block[np.isfinite(block[:, 9]), 10:14]
        if len(flags) < 2 or not flags[:, 0].any():
            continue
        for team in (1, 2):
            group = block[block[:, 3] == team]
            targets = flags[flags[:, 0] != team, 1:]
            if len(group) < 4 or not len(targets):
                continue
            p = group[:, 4:7]
            dist = np.linalg.norm(p[:, None]-targets, axis=2)
            goals = targets[dist.argmin(1)]
            d = dist.min(1)
            engaging = group[:, 8].mean()
            recent, success = [], []
            for r, g, gap in zip(group, goals, d):
                key = (team, r[1], r[2])
                last, q = past.get(key), future.get(key)
                recent.append(last is not None and np.linalg.norm(last-g) >= gap+4)
                success.append(q is not None and np.linalg.norm(q-g) <= max(14, gap-12))
            rows.append([1, np.mean(recent), engaging, (d <= 18).mean(),
                         np.minimum(d/160, 1).mean(), np.minimum(group[:, 7]/100, 1).mean(),
                         (flags[:, 0] == team).mean(), (flags[:, 0] == 3-team).mean(),
                         1-np.mean(success)])
    if not rows:
        raise ValueError(f"no complete team windows in {path}")
    return np.asarray(rows)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("train", nargs="+", type=Path)
    parser.add_argument("--holdout", nargs="+", required=True, type=Path)
    parser.add_argument("--out", type=Path)
    args = parser.parse_args()
    paths = args.train + args.holdout
    if len({p.resolve() for p in paths}) != len(paths):
        parser.error("use distinct rounds for training and validation")
    def collect(p):
        return (*samples(p), fronts(p))
    train = [collect(p) for p in args.train]
    holdout = [collect(p) for p in args.holdout]
    header = "/* Generated by Learning/train_siege.py */\n#pragma once\n"
    names = ("advance", "raid", "stall")
    for index, name in enumerate(names):
        data = np.vstack([sample[index] for sample in train])
        w = fit(data)
        baseline = data[:, -1].mean()
        print(f"{name} rounds={len(train)} rows={len(data)} mean={baseline:.4f}")
        for path, sample in zip(args.holdout, holdout):
            test = sample[index]
            p, y = predict(test[:, :-1], w), test[:, -1]
            base = np.mean((baseline-y)**2)
            model = np.mean((p-y)**2)
            metric = "MSE" if name == "stall" else "Brier"
            print(f"{path.parent.name} n={len(y)} {metric} baseline={base:.5f} fitted={model:.5f}")
            if not model < base:
                raise SystemExit("no improvement on held-out round, weights not exported")
        header += f"static const float bp_{name}_w[{len(w)}]={{\n    " + ", ".join(
            f"{v:.8f}f" for v in w) + "\n};\n"
    if args.out:
        args.out.write_text(header, encoding="ascii")


if __name__ == "__main__":
    main()
