"""Metro Conquest Large, 4 Hz. Compare rear progress and first visits near B.

Each sample represents an overlapping 10 s window, not an independent event.
Low progress can include support or detours. Orders and remote targets overlap.
B visits count each team/slot once across all lives, including the opening rush.
"""
import argparse
from pathlib import Path

import numpy as np


# Coordinates measured in the offline server. Progress is signed Z towards B.
BASE = {1: ('C', -283.316, -1), 2: ('A', -528.641, 1)}
B = (-196.304, 64.621, -400.929)
FIELDS = 'sec slot life team x y z tz'.split()


def analyze(path):
    path = Path(path)
    tag = path.with_suffix('.map')
    if tag.read_text(encoding='utf-8-sig').strip() != 'XP0_Metro_ConquestLarge0':
        raise ValueError('Expected XP0_Metro_ConquestLarge0 recording')
    with path.open(encoding='utf-8-sig') as stream:
        header = stream.readline().strip().split(',')
        keys = FIELDS + [k for k in ('decision', 'end') if k in header]
        rows = np.loadtxt(stream, delimiter=',', usecols=[header.index(k) for k in keys], ndmin=2)
    if not len(rows) or not np.isfinite(rows[:, :7]).all() or not np.isin(rows[:, 3], [1, 2]).all():
        raise ValueError('Expected finite positions and teams 1 or 2')
    sec, slot, life, team, x, y, z, tz = rows[:, :8].T
    if np.any(np.diff(sec) < 0) or ('end' in keys and
            not np.array_equal(rows[:, keys.index('end')], np.r_[np.diff(sec) > 0, True])):
        raise ValueError('Incomplete or unordered recording')
    decision = rows[:, keys.index('decision')] if 'decision' in keys else None
    near = (np.hypot(x-B[0], z-B[2]) <= 30) & (abs(y-B[1]) <= 2.5)
    result = {}
    for side, (flag, origin, direction) in BASE.items():
        own = team == side
        eligible = np.zeros(len(sec), bool)
        low = np.zeros(len(sec), bool)
        arrivals, examples = [], []
        slots = np.unique(slot[own])
        for i in slots:
            k = np.flatnonzero(slot == i)
            visits = k[own[k] & near[k]]
            if len(visits):
                arrivals.append(sec[visits[0]])
            dt = np.diff(sec[k])
            gap = np.linalg.norm(np.diff(rows[k, 4:7], axis=0), axis=1)
            reset = ((dt <= 0) | (dt > .45) | (gap > 4) |
                     (np.diff(life[k]) != 0) | (np.diff(team[k]) != 0))
            for part in np.split(k, np.flatnonzero(reset)+1):
                if len(part) < 41 or not own[part[0]]:
                    continue
                mid = part[20:-20]
                span = sec[part[40:]] - sec[part[:-40]]
                eligible[mid] = ((sec[mid] >= 80) & (sec[mid]-sec[part[0]] >= 50)
                                 & (abs(span-10) <= .4))
                gain = direction * (z[part[40:]]-z[part[:-40]])
                low[mid] = gain < 5
                picks = np.flatnonzero(eligible[mid] & low[mid] & (direction*(z[mid]-origin)<45))
                if len(picks):
                    cuts = np.flatnonzero(np.diff(picks)>1)+1
                    longest = max(np.split(picks, cuts), key=len)
                    j = longest[len(longest)//2]
                    examples.append(dict(slot=int(i), t=float(sec[part[j]]),
                                         gain=round(float(gain[j]),1), windows=len(longest)))
        rear = eligible & (direction * (z-origin) < 45)
        stalled = rear & low
        known = stalled & np.isfinite(tz)
        result[flag] = dict(
            eligible=int(eligible.sum()), rear=int(rear.sum()), low=int(stalled.sum()),
            escort=None if decision is None else int((stalled & (decision == 10)).sum()),
            intercept=None if decision is None else int((stalled & (decision == 11)).sum()),
            far=int((known & (direction * (tz-origin) > 80)).sum()), known=int(known.sum()),
            slots=len(slots), visits=len(arrivals), by100=int(sum(t <= 100 for t in arrivals)),
            first=float(min(arrivals)) if arrivals else None,
            examples=sorted(examples, key=lambda e:-e['windows'])[:4])
    return result


def ratio(n, total):
    if n is None:
        return 'n/a'
    return f'{n}/{total} ({100*n/total:.1f}%)' if total else '0/0'


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('tracks', nargs='+', type=Path)
    args = parser.parse_args()
    print('Rear <45 m from home along Z, age >=50 s, time >=80 s. Low <5 m/10 s.')
    print('Order and target counts / low windows. B radius 30 m, height +/-2.5 m, all lives.')
    for path in args.tracks:
        try:
            report = analyze(path)
        except (OSError, ValueError) as exc:
            parser.error(f'{path}: {exc}')
        print(path)
        for flag, r in report.items():
            first = 'n/a' if r['first'] is None else f"{r['first']:.2f}s"
            print(flag, 'rear', ratio(r['rear'], r['eligible']), 'low', ratio(r['low'], r['rear']),
                  'escort', ratio(r['escort'], r['low']), 'far', ratio(r['far'], r['low']),
                  'intercept', ratio(r['intercept'], r['low']), 'unknown goal', r['low']-r['known'])
            print('  B slots', ratio(r['visits'], r['slots']), 'by 100s', r['by100'], 'first', first)


if __name__ == '__main__':
    main()
