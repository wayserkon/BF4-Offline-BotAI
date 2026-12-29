"""Audit Metro smoke use and continuous approaches (N06, C05).

python Learning/metro_screen.py trial7 trial8 --details

The log slice counts M18 commands and verified slot-6 decreases separately.
Zones are intended landings with estimated lifetimes, never observed smoke.
Use the actual trace frame, the logged interval [start, end), <5.7 m in XZ,
<2.3 m in Y and the same team. A teammate excludes the thrower's slot.
Run links also need an unambiguous zone start, a friendly run by this slot
and a subsequent in-zone sample during the same continuous approach.

Lanes use the first 19% crossing per life per cohort. Look back up to two
seconds before that cut, then stop at 38%, a gap, a new life or the window
end. Counts are lives, with overlapping subsets. Pressure is derived from
the same second-resolution siege logs as metro_flanks. An empty pressure
map means no observed pressure. Null means unavailable or incomplete
telemetry. Neither timing nor proximity demonstrates a causal effect.
"""
import argparse
from bisect import bisect_left
from collections import Counter, defaultdict
import json
import math
from pathlib import Path
from typing import NamedTuple

if __package__:
    from . import metro_flanks as mf
else:
    import metro_flanks as mf


class Zone(NamedTuple):
    slot: int
    team: int
    frame: int
    start: int
    end: int
    pos: tuple

    def contains(self, team, frame, p):
        x, y, z = self.pos
        return (self.team == team and max(self.frame, self.start) <= frame < self.end
                and abs(p[1]-y) < 2.3 and math.hypot(p[0]-x, p[2]-z) < 5.7)


def telemetry(lines):
    zones, spent = [], Counter()
    runs = defaultdict(list)
    commands = checked = friendly = 0
    complete_runs = True
    for _, line in lines:
        if line.startswith('field: release '):
            commands += dict(mf.META.findall(line)).get('grenade') == 'M18'
        elif line.startswith('field: counter '):
            a = dict(mf.META.findall(line))
            if a.get('kind') == '2':
                checked += 1
                if int(a['mask']) & 64:
                    spent[int(a['b'])] += 1
        elif line.startswith('screen: zone '):
            a = dict(mf.META.findall(line))
            z = Zone(*(int(a[k]) for k in ('b', 'team', 'frame', 'start', 'end')),
                     tuple(float(a[k]) for k in 'xyz'))
            if (z.team not in mf.HOME or z.frame < 0 or not 0 <= z.start < z.end
                    or not all(map(math.isfinite, z.pos))):
                raise ValueError('Invalid estimated zone')
            zones.append(z)
        elif line.startswith('screen: run '):
            a = dict(mf.META.findall(line))
            if a.get('friendly') == '1':
                friendly += 1
                if 'frame' not in a or 'cloud' not in a:
                    complete_runs = False
                    continue
                runs[int(a['team']), int(a['cloud']), int(a['b'])].append(int(a['frame']))
    complete = bool(zones) and Counter(z.slot for z in zones) == spent
    stats = dict(commands=commands, checked=checked, spent=sum(spent.values()),
                 logged_zones=len(zones) or None, friendly_runs=friendly,
                 zone_links=complete, run_links=complete and complete_runs)
    return stats, zones if complete else None, runs if stats['run_links'] else None


def cohort(tracks, frames, team, periods, zones, runs, details=False):
    attempts = {}

    def note(stage, slot, life, when, side, offset, height):
        if stage == 'first':
            attempts[slot, life] = dict(slot=slot, life=life, side=side, start=when, end=None)
        else:
            attempts[slot, life]['end'] = when

    counts = mf.crossings(tracks, team, periods, .19, .38, note)
    lanes = {side: dict(entered=v['first'][0], advanced=v['advance'][0], same=v['same'][0])
             for side, v in counts.items()}
    keys = ('own', 'ally', 'ally_before', 'ally_during', 'run_then_ally')
    for group in lanes.values():
        for k in keys:
            unknown = zones is None or (k == 'run_then_ally' and runs is None)
            group[k] = group[k+'_advanced'] = None if unknown else 0
    if zones is not None:
        starts = Counter((z.team, z.start) for z in zones)
        active = defaultdict(list)
        ordered = sorted(frames.values())
        for z in zones:
            if z.team == team:
                for f in ordered[bisect_left(ordered, max(z.start, z.frame)):bisect_left(ordered, z.end)]:
                    active[f].append(z)
        times = {slot: [r[0] for r in rows] for slot, rows in tracks.items()}
        for (slot, life), a in attempts.items():
            rows = tracks[slot]
            i = bisect_left(times[slot], a['start'])
            lo, hi = next((s, e) for s, e in periods if s <= rows[i][0] <= e)
            lo = max(lo, a['start']-2)
            hi = min(hi, a['end'] if a['end'] is not None else hi)
            while i and rows[i-1][0] >= lo and connected(rows[i-1], rows[i]):
                i -= 1
            first = frames[rows[i][0]]
            linked = set()
            hits = {}
            for j in range(i, len(rows)):
                sec, _, _, p = rows[j]
                if sec > hi or (j > i and not connected(rows[j-1], rows[j])):
                    break
                f = frames[sec]
                for z in active.get(f, ()):
                    if not z.contains(team, f, p):
                        continue
                    if details and z not in hits:
                        hits[z] = dict(thrower=z.slot, cloud=z.start, first_frame=f, pos=z.pos)
                    if z.slot == slot:
                        linked.add('own')
                        continue
                    linked.update(('ally', 'ally_before' if sec < a['start'] else 'ally_during'))
                    if runs is not None and starts[team, z.start] == 1:
                        for t in runs.get((team, z.start, slot), ()):
                            if max(first, z.start, z.frame) <= t <= f:
                                linked.add('run_then_ally')
                                if details:
                                    hits[z]['run_frame'] = t
                                break
            if details:
                a['hits'] = list(hits.values())
            for k in linked:
                lanes[a['side']][k] += 1
                lanes[a['side']][k+'_advanced'] += a['end'] is not None
    out = dict(lanes=lanes)
    if details:
        out['lives'] = sorted(attempts.values(), key=lambda a: a['start'])
    return out


def connected(a, b):
    return (a[1:3] == b[1:3] and 0 < b[0]-a[0] <= .45 and math.dist(a[3], b[3]) <= 4)


def analyze(folder, details=False, limit=None):
    if limit is not None and not 0 < limit < math.inf:
        raise ValueError('Expected a finite, positive pressure window')
    times, tracks = mf.trace(folder/'trace.csv')
    lines = list(mf.segment(folder, None))
    offset, anchors = mf.alignment(times, lines)
    end = max(times.values())
    periods = mf.events(lines, offset, end, limit)[0]
    stats, zones, runs = telemetry(lines)
    frames = {sec: f for f, sec in times.items()}
    result = dict(name=folder.name, anchors=anchors, log=stats, overall={}, pressure={})
    for team, (name, _, _) in mf.HOME.items():
        result['overall'][name] = cohort(tracks, frames, team, [(0, end)], zones, runs, details)
        if periods[team]:
            result['pressure'][name] = cohort(tracks, frames, team, periods[team], zones, runs, details)
            result['pressure'][name]['intervals'] = periods[team]
    return result


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('folders', type=Path, nargs='+')
    parser.add_argument('--details', action='store_true')
    parser.add_argument('--pressure-seconds', type=float,
                        help='Limit pressure counts to the first N seconds of the first siege')
    args = parser.parse_args()
    if args.pressure_seconds is not None and not 0 < args.pressure_seconds < math.inf:
        parser.error('--pressure-seconds must be finite and positive')
    for directory in args.folders:
        print(json.dumps(analyze(directory, args.details, args.pressure_seconds), allow_nan=False))
