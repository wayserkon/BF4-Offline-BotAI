"""Compare anonymous 4 Hz infantry tracks. A loop is not a collision sensor."""
import sys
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


if __name__ == '__main__':
    for path in sys.argv[1:]:
        exposure, events = report(np.loadtxt(path, delimiter=',', skiprows=1, ndmin=2))
        print(Path(path).stem, round(exposure))
        for key in ('idle', 'loop', 'turn'):
            values = events[key]
            print(key, len({v[1] for v in values}), round(sum(v[0] for v in values), 1), max(values, default=None))
