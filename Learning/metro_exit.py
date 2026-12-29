"""Time A-side exits in Metro Conquest Large. One JSON object per run.

python Learning/metro_exit.py behind2 candidate [--start 120] [--details]

Count the first observation per slot, infantry life and gate with a movement
target beyond that gate. A life may visit more than one gate. --start filters
entries, not the start of observation. No inference of a death or a collision.
Only the first sample beyond the gate decides the exit. Keep unfinished,
interrupted and alternate exits in the denominator. Timings use sampled
positions, not interpolated crossings. A long wait is >=10 observed seconds
before crossing or losing the track, including combat and detours.

38%, 58% and B require a continuous track in the same life after the exit,
but do not require staying on the same side. B means within 30 m horizontally
and 2.5 m vertically, not capture or an available deployment. The geometry
below is specific to these recorded openings, not an exhaustive map of exits.
The edge metrics measure time inside narrow strips separately from attempts,
including combat. Require both ends of a time interval inside the strip.
"""
import argparse
import csv
import json
import math
from pathlib import Path
import statistics
from typing import NamedTuple

if __package__:
    from .metro_flanks import B, HOME, trace
else:
    from metro_flanks import B, HOME, trace


class Gate(NamedTuple):
    x: tuple
    y: tuple
    z: tuple
    exit_z: float
    exit_x: tuple
    exit_y: tuple


GATES = {
    'stairs': Gate((-193.5, -190), (62.8, 65.5), (-544.5, -542), -537, (-208, -187), (63, 66.5)),
    'stairs_west': Gate((-206.2, -203.5), (62.8, 65.5), (-544.5, -542), -537, (-208, -187), (63, 66.5)),
    'rear_lip': Gate((-232, -228), (61.5, 62.5), (-585, -580), -573, (-243, -209), (59, 62)),
    'west': Gate((-263, -237), (61, 66.5), (-537, -520), -513, (-263, -237), (63, 66.5)),
    'east': Gate((-159, -128), (61, 66.5), (-537, -520), -513, (-159, -128), (63, 66.5)),
}


def within(value, span):
    return span[0] <= value <= span[1]


EDGES = {
    'west_edge': ((-246, -240), (64.2, 64.9), (-520.4, -520.1)),
    'west_inner': ((-240, -223), (63.9, 64.95), (-504.22, -503.92)),
    'center_edge': ((-203, -197.5), (64.15, 65.25), (-521.05, -520.75)),
}


def edge_dwell(tracks, start, edge):
    xs, ys, zs = EDGES[edge]
    total = longest = 0.
    prolonged = set()
    for slot, rows in tracks.items():
        prev = None
        for sec, team, life, (x, y, z) in rows:
            if (sec < start or team != 2 or not
                    (within(x, xs) and within(y, ys) and within(z, zs))):
                prev = None
                continue
            if (prev and prev[0] == life and 0 < sec-prev[1] <= .45 and
                    math.dist(prev[2], (x, y, z)) <= 4):
                total += sec-prev[1]
                dwell += sec-prev[1]
                longest = max(longest, dwell)
                if dwell >= 2:
                    prolonged.add((slot, life))
            else:
                dwell = 0.
            prev = life, sec, (x, y, z)
    return dict(soldier_seconds=round(total, 3), longest_seconds=round(longest, 3),
                lives_2s=len(prolonged))


def attempts(tracks, targets, gate, end, start=0):
    _, ax, az = HOME[2]
    dx, dz = B[0]-ax, B[2]-az
    for slot, rows in tracks.items():
        seen = set()
        for index, (sec, team, life, p) in enumerate(rows):
            if team != 2 or life in seen:
                continue
            if not (within(p[0], gate.x) and within(p[1], gate.y) and within(p[2], gate.z)):
                continue
            tz = targets[slot, sec]
            if not math.isfinite(tz) or tz <= gate.exit_z:
                continue
            seen.add(life)
            if sec < start:
                continue
            last, prev = sec, p
            status, passed = 'interrupted', None
            first = second = arrived = False
            for k in range(index+1, len(rows)):
                now, side, current, q = rows[k]
                if side != team or life != current or not 0 < now-last <= .45 or math.dist(q, prev) > 4:
                    break
                last, prev = now, q
                x, y, z = q
                if passed is None:
                    if z <= gate.exit_z:
                        continue
                    if not (within(x, gate.exit_x) and within(y, gate.exit_y)):
                        status = 'other_exit'
                        break
                    status, passed = 'through', now
                along = ((x-ax)*dx+(z-az)*dz)/(dx*dx+dz*dz)
                first |= along >= .38
                second |= along >= .58
                if second and math.hypot(x-B[0], z-B[2]) <= 30 and abs(y-B[1]) <= 2.5:
                    arrived = True
                    break
            else:
                if passed is None and end-last <= .45:
                    status = 'trace_end'
            wait = (passed if passed is not None else last)-sec
            yield dict(slot=slot, life=life, entry=sec, status=status, observed_s=round(wait, 3),
                       first=first, second=second, B=arrived)


def summarize(rows, details=False):
    elapsed = [r['observed_s'] for r in rows if r['status'] == 'through']
    result = dict(entered=len(rows), through=len(elapsed),
                  median_seconds=statistics.median(elapsed) if elapsed else None,
                  through_10s_or_more=sum(t >= 10 for t in elapsed),
                  observed_10s_or_more=sum(r['observed_s'] >= 10 for r in rows))
    for status in ('other_exit', 'interrupted', 'trace_end'):
        result[status] = sum(r['status'] == status for r in rows)
    for stage in ('first', 'second', 'B'):
        result[stage] = sum(r[stage] for r in rows)
    if details:
        result['attempts'] = sorted(rows, key=lambda r: r['entry'])
    return result


def analyze(path, start=0, details=False):
    if not math.isfinite(start) or start < 0:
        raise ValueError('Expected nonnegative start time')
    file = path/'trace.csv' if path.is_dir() else path
    times, tracks = trace(file)
    end = max(times.values())
    if start > end:
        raise ValueError('Start exceeds recording length')
    # Reuse the same map and complete-frame validation as metro_flanks.
    with file.open(encoding='utf-8-sig', newline='') as src:
        reader = csv.reader(src)
        header = next(reader)
        i, t, z = [header.index(c) for c in ('slot', 'sec', 'tz')]
        targets = {(int(row[i]), float(row[t])): float(row[z]) for row in reader}
    result = dict(name=file.parent.name, seconds=end, start=start)
    for edge in EDGES:
        result[edge] = edge_dwell(tracks, start, edge)
    for name, gate in GATES.items():
        result[name] = summarize(list(attempts(tracks, targets, gate, end, start)), details)
    return result


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('runs', type=Path, nargs='+')
    parser.add_argument('--start', type=float, default=0)
    parser.add_argument('--details', action='store_true')
    args = parser.parse_args()
    for run in args.runs:
        print(json.dumps(analyze(run, args.start, args.details)))
