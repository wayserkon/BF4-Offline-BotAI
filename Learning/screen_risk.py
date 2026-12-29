"""Forecast contact or health loss within 3.5 s of a Metro approach.

Fit whole recordings and score separate matches. No opponent observations,
future route, slot, map coordinates or kit are features. This estimates
exposure under the recorded policy, not the effect of throwing a grenade.
"""
import argparse
import csv
import hashlib
import json
import math
from collections import defaultdict
from pathlib import Path
from typing import NamedTuple

import numpy as np

if __package__:
    from .metro_flanks import trace
else:
    from metro_flanks import trace


class Walker(NamedTuple):
    sec: float
    team: int
    life: int
    pos: tuple
    yaw: float
    hp: float
    enemy: bool
    sprint: bool
    distance: float


def features(actor, peers):
    """Same normalizations as bf_front_risk in smoke.h."""
    x, y, z = actor.pos
    dx, dz = math.sin(actor.yaw), math.cos(actor.yaw)
    close = ahead = fighting = injured = rear = 0
    for m in peers:
        if m is actor or m.team != actor.team or abs(m.pos[1]-y) > 2.3:
            continue
        u, v = m.pos[0]-x, m.pos[2]-z
        dist = math.hypot(u, v)
        if dist > 27:
            continue
        close += dist < 16
        if u*dx+v*dz > .38*dist:
            ahead += 1
            fighting += m.enemy
            injured += m.hp < 85
        else:
            rear += m.enemy
    if not close:
        return None
    return [1, min(1, actor.distance/100), min(1, actor.hp/100), int(actor.sprint),
            min(1, close/5), min(1, ahead/5), min(1, fighting/2),
            min(1, injured/2), min(1, rear/2)]


def outcome(rows, i):
    first = prev = rows[i]
    for j in range(i+1, len(rows)):
        a = rows[j]
        if (a.life != first.life or a.team != first.team or not 0 < a.sec-prev.sec <= .45
                or math.dist(a.pos, prev.pos) > 4):
            break
        if a.sec-first.sec > 3.5:
            return 0
        if a.enemy or a.hp < prev.hp:
            return 1
        if a.sec-first.sec >= 3.5:
            return 0
        prev = a
    return None


def examples(folder):
    path = folder/'trace.csv'
    _, tracks = trace(path)
    by_slot, frames = defaultdict(list), defaultdict(list)
    with path.open(encoding='utf-8-sig', newline='') as stream:
        reader = csv.reader(stream)
        header = next(reader)
        cols = [header.index(k) for k in 'slot yaw hp tx tz enemy sprint mode manual'.split()]
        for row in reader:
            slot, yaw, hp, tx, tz, enemy, sprint, mode, manual = (row[k] for k in cols)
            i = int(slot)
            sec, team, life, pos = tracks[i][len(by_slot[i])]
            distance = math.hypot(float(tx)-pos[0], float(tz)-pos[2])
            if mode != '3' or manual != '0' or not math.isfinite(distance):
                distance = 0
            actor = Walker(sec, team, life, pos, float(yaw), float(hp),
                           enemy != '0', sprint != '0', distance)
            if not math.isfinite(actor.yaw+actor.hp):
                raise ValueError('Invalid soldier state')
            frames[sec].append(actor)
            by_slot[i].append(actor)
    for rows in by_slot.values():
        after = 0
        for i, a in enumerate(rows):
            if a.sec < after or a.enemy or a.hp < 50 or a.distance < 10:
                continue
            x = features(a, frames[a.sec])
            if x is None:
                continue
            after = a.sec+3.5
            y = outcome(rows, i)
            if y is not None:
                yield x+[y]


def forecast(x, w):
    return 1/(1+np.exp(-np.clip(x @ w, -25, 25)))


def fit(data):
    x, y = data[:, :-1], data[:, -1]
    if len(np.unique(y)) != 2:
        raise ValueError('Need both classes')
    w = np.zeros(x.shape[1])
    reg = np.eye(len(w))*2
    reg[0, 0] = 0
    for _ in range(20):
        p = forecast(x, w)
        grad = x.T @ (p-y)+reg @ w
        step = np.linalg.solve((x.T * (p*(1-p))) @ x+reg, grad)
        w -= step
        if np.max(abs(step)) < 1e-8:
            break
    return w


def split(train, test):
    a, b = ([p.resolve() for p in paths] for paths in (train, test))
    if len(set(a+b)) != len(a+b):
        raise ValueError('Use distinct match folders')
    seen = set()
    for folder in a+b:
        digest = hashlib.sha256()
        with (folder/'trace.csv').open('rb') as src:
            for block in iter(lambda: src.read(1 << 20), b''):
                digest.update(block)
        if digest.digest() in seen:
            raise ValueError('Duplicate match recording')
        seen.add(digest.digest())
    return a, b


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('train', nargs='+', type=Path)
    cli.add_argument('--test', nargs='+', type=Path, required=True)
    cli.add_argument('--export', type=Path)
    args = cli.parse_args()
    train, test = split(args.train, args.test)
    data = np.array([row for run in train for row in examples(run)])
    if not len(data):
        raise ValueError('No complete training examples')
    w = fit(data)
    prior = data[:, -1].mean()
    print(json.dumps(dict(training=len(data), prevalence=prior, weights=w.tolist())))
    for run in test:
        held = np.array(list(examples(run)))
        if not len(held):
            raise ValueError(f'No complete test examples in {run.name}')
        p, y = forecast(held[:, :-1], w), held[:, -1]
        print(json.dumps(dict(match=run.name, n=len(y), prevalence=y.mean(),
                              brier=np.mean((p-y)**2), constant=np.mean((prior-y)**2))))
    if args.export:
        values = ', '.join(f'{v:.8f}f' for v in w)
        args.export.write_text('/* Generated by Learning/screen_risk.py. */\n#pragma once\n'
                               'static const float bf_risk_w[]={' + values + '};\n', encoding='ascii')


if __name__ == '__main__':
    main()
