"""Compare anonymous 4 Hz infantry tracks. A loop is not a collision sensor."""
import argparse
from collections import defaultdict
from pathlib import Path
import numpy as np


def segments(rows):
    for slot in np.unique(rows[:, 2]):
        group = rows[rows[:, 2] == slot]
        dt = np.diff(group[:, 0])
        reset = ((dt <= 0) | (dt > .43) | (np.diff(group[:, 3]) != 0) |
                 (np.diff(group[:, 4]) != 0) |
                 (np.linalg.norm(np.diff(group[:, 5:8], axis=0), axis=1) > 4))
        yield from np.split(group, np.flatnonzero(reset) + 1)


def report(rows, seconds=100):
    events = defaultdict(list)
    exposure = 0
    for part in segments(rows[rows[:, 0] >= rows[-1, 0] - seconds]):
        t = part[:, 0]
        exposure += t[-1] - t[0]
        if len(t) < 41:
            continue
        pos = part[:, [5, 7]]
        travel = np.r_[0., np.cumsum(np.linalg.norm(np.diff(pos, axis=0), axis=1))]
        yaw = np.r_[0., np.cumsum(abs(np.diff(np.unwrap(part[:, 8]))))]
        masks = {k: np.zeros(len(t)-1, bool) for k in ('idle', 'loop', 'turn')}
        for i in range(0, len(t)-40, 2):
            j = i+40
            w = slice(i, j+1)
            if abs(t[j]-t[i]-10) > .3 or np.ptp(part[w, 9]) > .1 or np.ptp(part[w, 6]) > 1.6:
                continue
            span = np.linalg.norm(np.ptp(pos[w], axis=0))
            if span < 1:
                masks['idle'][i:j] = True
            if span <= 7 and travel[j]-travel[i] >= 15 and np.linalg.norm(pos[i]-pos[j]) <= 2.5:
                masks['loop'][i:j] = True
                if yaw[j]-yaw[i] >= 4*np.pi:
                    masks['turn'][i:j] = True
        for kind, mask in masks.items():
            for i, j in np.flatnonzero(np.diff(np.r_[False, mask, False])).reshape(-1, 2):
                events[kind].append((round(t[j]-t[i], 2), int(part[i, 2]), round(t[i], 2),
                                     round(travel[j]-travel[i], 2), round(np.linalg.norm(pos[i]-pos[j]), 2),
                                     tuple(part[i, 5:8].round(1))))
    return exposure, events


def escort_changes(rows, columns, seconds=100):
    """Compare adjacent 4 Hz observations of automatically moving medics.

    'partner' is the one-based bot slot. Zero covers unpaired medics and
    player escorts. The goal metric includes other squad orders as well.
    """
    mode, enemy, manual, medic, partner, tx, tz = (
        columns.index(k) for k in ('mode', 'enemy', 'manual', 'medic', 'partner', 'tx', 'tz'))
    pairs = switches = steps = changes = 0
    for track in segments(rows[rows[:, 0] >= rows[-1, 0]-seconds]):
        active = ((track[:, mode] == 3) & (track[:, enemy] == 0) &
                  (track[:, manual] == 0) & (track[:, medic] > 0))
        eligible = active[1:] & active[:-1]
        leader = track[:, partner]
        paired = eligible & (leader[1:] > 0) & (leader[:-1] > 0)
        pairs += np.count_nonzero(paired)
        switches += np.count_nonzero(paired & (leader[1:] != leader[:-1]))
        goals = track[:, [tx, tz]]
        shift = np.linalg.norm(np.diff(goals, axis=0), axis=1)
        valid = eligible & np.isfinite(shift)
        steps += np.count_nonzero(valid)
        changes += np.count_nonzero(valid & (shift > 10))
    return (switches, pairs), (changes, steps)


def area_visits(rows, area):
    """First entry per continuous track. Count an exit only after 1 s outside.

    An empty result means no recorded visit. Leaving the area can include
    retreating through the same entrance. Never count a respawn as an exit.
    """
    x, y, z, radius, height = area
    if not np.isfinite(area).all() or min(radius, height) <= 0:
        raise ValueError('Expected X Y Z, positive radius and positive half-height')
    for track in segments(rows):
        dist = np.hypot(track[:, 5]-x, track[:, 7]-z)
        dy = track[:, 6]-y
        hits = np.flatnonzero((dist <= radius) & (abs(dy) <= height))
        if not len(hits):
            continue
        entry = hits[0]
        outside = (dist > radius+1) | (abs(dy) > height+.5)
        start = None
        for i in range(entry+1, len(track)):
            if not outside[i]:
                start = None
                continue
            if start is None:
                start = i
            if track[i, 0]-track[start, 0] >= 1:
                yield int(track[0, 2]), round(track[start, 0]-track[entry, 0], 2), 'exit'
                break
        else:
            yield int(track[0, 2]), round(track[-1, 0]-track[entry, 0], 2), 'incomplete'


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('tracks', nargs='+')
    parser.add_argument('--escort', action='store_true',
                        help='Also read mode, enemy, manual, medic, partner, tx, tz columns')
    parser.add_argument('--area', nargs=5, type=float, metavar=('X','Y','Z','RADIUS','HALF_HEIGHT'),
                        help='Report first visits over the full recording, including interrupted tracks')
    args = parser.parse_args()
    for path in args.tracks:
        rows = np.loadtxt(path, delimiter=',', skiprows=1, ndmin=2)
        exposure, events = report(rows)
        print(Path(path).stem, round(exposure))
        for key in ('idle', 'loop', 'turn'):
            values = events[key]
            total = sum(v[0] for v in values)
            share = f'{total*100/exposure:.2f}%' if exposure else 'n/a'
            print(key, len({v[1] for v in values}), round(total, 1), max(values, default=None), share)
        if args.area:
            print('area (slot, seconds, outcome)', list(area_visits(rows, args.area)))
        if args.escort:
            with open(path, encoding='utf-8-sig') as stream:
                columns = stream.readline().strip().split(',')
            if not set(('mode', 'enemy', 'manual', 'medic', 'partner', 'tx', 'tz')) <= set(columns):
                parser.error(f'{path} lacks required --escort columns')
            for label, (count, total) in zip(('partner switch', 'goal shift >10m'),
                                              escort_changes(rows, columns)):
                print(label, count, '/', total, f'{100*count/total:.2f}%' if total else 'n/a')
