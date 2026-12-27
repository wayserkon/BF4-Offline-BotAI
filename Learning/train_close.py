"""Fit a tiny combat choice model with noisy simulated encounters.

The rewards approximate time to effective damage under fire. They do not
measure BF4 damage, animation timings or the probability of a melee kill.
"""
import argparse
from pathlib import Path
import numpy as np


def scenes(n, seed):
    rng = np.random.default_rng(seed)
    distance = rng.uniform(.45, 36, n)
    near = np.clip(1-distance/32, 0, 1)
    pressure = rng.integers(0, 2, n)
    side = rng.integers(0, 2, n)
    bolt = (rng.random(n) < .22).astype(float)
    hp = rng.uniform(.2, 1, n)
    rear = rng.integers(0, 2, n)
    mag = rng.integers(0, 10, n)
    other = rng.integers(0, 12, n)
    empty = mag == 0
    m, a = np.minimum(1, mag/5), np.minimum(1, other/5)
    X = np.column_stack([np.ones(n), near, pressure, side, bolt, hp, rear,
                         m, a, empty, near*side, pressure*hp, m*near, a*near,
                         bolt*side, near*bolt, side*m, side*a, pressure*near])
    # A shorter window rewards a loaded secondary over a long reload.
    budget = rng.uniform(.8, 3.1, n) * (.70+.50*hp) * (1-.46*pressure)
    budget *= 1.1-.30*near
    target = rng.uniform(.38, 1, n)

    def fire(pistol, rounds, delay):
        slow = (1-pistol)*bolt
        rate = np.where(pistol, 6, np.where(slow, 1.15, 9))
        damage = np.where(pistol, .27, np.where(slow, .69, .25))
        hit = np.where(pistol, .14+.60*near, np.where(slow, .64-.24*near, .36+.37*near))
        available = np.minimum(rounds, np.maximum(0, np.ceil(rate*(budget-delay))))
        hits = rng.binomial(available.astype(int), hit)
        return np.minimum(1, hits*damage/target) - .085*delay

    stay = fire(side, mag, .06)
    reload = fire(side, 18, rng.uniform(1.15, 2.3, n))
    draw = fire(1-side, other, rng.uniform(.34, .66, n))
    # Distance, facing, posture and clear space are checked before melee
    # is admitted. Train its conditional payoff given a reachable target.
    knife = ((budget > .44) & (rng.random(n) < .35+.56*rear)).astype(float)-.13
    Y = np.column_stack([stay, reload, draw, knife])
    return X, Y, mag, other, distance


def fit(n=160000, seed=7812):
    x, y, *_ = scenes(n, seed)
    return np.linalg.solve(x.T@x + np.eye(x.shape[1])*3, x.T@y).T


def evaluate(w, n=40000, seed=7813):
    x, y, mag, other, distance = scenes(n, seed)
    logits = (x@w.T)*6
    logits[mag==0, 0] = -np.inf
    logits[mag>0, 1] = -np.inf
    # Do not draw a pistol at long range or abandon a serviceable rifle.
    switch = (mag<=3) | ((x[:,4]>0) & (distance<=13)) | ((x[:,3]>0) & (distance>18))
    switch &= (x[:,3]>0) | (distance<=26)
    logits[~switch | (other==0), 2] = -np.inf
    logits[distance>1.85, 3] = -np.inf
    p = np.exp(logits-logits.max(1, keepdims=True))
    p /= p.sum(1, keepdims=True)
    return float(y[np.arange(n), (mag==0).astype(int)].mean()), float((p*y).sum(1).mean()), p.mean(0)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("out", type=Path)
    args = parser.parse_args()
    w = fit()
    baseline, score, weights = evaluate(w)
    print("Synthetic utility", baseline, score, "action mass", weights)
    if not np.isfinite(w).all() or score <= baseline:
        raise SystemExit("no simulated improvement")
    text = "/* Learning/train_close.py, simulated encounters */\n#pragma once\n"
    text += "static const float bc_weights[4][19]={\n"
    for row in w:
        text += "    {" + ", ".join(f"{v:.8f}f" for v in row) + "},\n"
    args.out.write_text(text+"};\n", encoding="ascii")


if __name__ == "__main__":
    main()
