"""Compare repeated approaches to a 3-D waypoint on complete local CSVs.

Example: crossings.py trace.csv --entry -222.3 62.1 -580.1
         --waypoint -222.8 63.051 -579.6 --normal 0 1 --field vault --json

A visit needs consecutive near-entry samples behind a gate through the
waypoint. Count a forward crossing only inside that gate. Advance requires
two consecutive samples at least --advance metres beyond the plane before
the next visit or timeout. Durations are observed sample spans. Route and
steering matches are measured during approach, not after the crossing.
"""
import argparse
from dataclasses import asdict, dataclass
import json
from pathlib import Path
import sys

import numpy as np

sys.path.append(str(Path(__file__).resolve().parents[1]))
from compare_motion import segments


CORE = 'sec count slot life team x y z yaw hp'.split()


@dataclass(frozen=True)
class Gate:
    entry: tuple
    waypoint: tuple
    normal: tuple | None = None
    radius: float = .45
    height: float = .18
    tolerance: float = .5
    half_width: float = 2
    half_height: float = 1.6
    horizon: float = 4
    advance: float = 2

    def direction(self):
        start, end = np.asarray(self.entry), np.asarray(self.waypoint)
        if start.shape != (3,) or end.shape != (3,) or not np.isfinite([start, end]).all():
            raise ValueError('Use finite XYZ coordinates')
        delta = (end-start)[[0, 2]]
        n = delta if self.normal is None else np.asarray(self.normal)
        if n.shape != (2,) or not np.isfinite(n).all() or delta @ n <= 0:
            raise ValueError('Normal must point from the entry towards the waypoint')
        limits = [self.radius, self.height, self.tolerance, self.half_width,
                  self.half_height, self.horizon, self.advance]
        if not np.isfinite(limits).all() or min(limits) <= 0:
            raise ValueError('Distances and horizon must be positive and finite')
        return n / np.linalg.norm(n)


def runs(mask):
    """Inclusive endpoints of consecutive true samples."""
    return np.flatnonzero(np.diff(np.r_[False, mask, False])).reshape(-1, 2) - [0, 1]


def target_stats(rows, columns, keys, target, tolerance):
    if not all(k in columns for k in keys):
        return None
    points = rows[:, [columns[k] for k in keys]]
    valid = np.isfinite(points).all(axis=1)
    near = valid & (np.linalg.norm(points-target, axis=1) <= tolerance)
    longest = max((rows[j, 0]-rows[i, 0] for i, j in runs(near)), default=0.)
    return dict(matches=int(near.sum()), known=int(valid.sum()), longest=round(float(longest), 3))


def field_stats(rows, columns, name):
    if name not in columns:
        return None
    v = rows[:, columns[name]]
    valid = np.isfinite(v)
    changes = valid[:-1] & valid[1:] & (v[:-1] != v[1:])
    v = v[valid]
    return dict(known=len(v), nonzero=int(np.count_nonzero(v)), changes=int(changes.sum()),
                min=float(v.min()) if len(v) else None, max=float(v.max()) if len(v) else None)


def visits(track, columns, gate, fields=()):
    n = gate.direction()
    start, end = np.asarray(gate.entry), np.asarray(gate.waypoint)
    pos, t = track[:, 5:8], track[:, 0]
    offset = pos[:, [0, 2]]-end[[0, 2]]
    forward = offset @ n
    side = offset @ np.array([-n[1], n[0]])
    distance = np.linalg.norm((pos-start)[:, [0, 2]], axis=1)
    near = (distance <= gate.radius) & (abs(pos[:, 1]-start[1]) <= gate.height) & (forward < 0)
    stops = [(i, j) for i, j in runs(near) if j > i]
    for k, (i, j) in enumerate(stops):
        until = t[j]+gate.horizon
        retry = stops[k+1][0] if k+1 < len(stops) else len(t)
        stop = min(retry, np.searchsorted(t, until, side='right'))
        dwell, after = track[i:j+1], track[j+1:stop]
        crossed = advanced = None
        entered = False
        for b in range(j+1, stop):
            a = b-1
            if forward[b] < 0:
                entered = False
            if forward[a] < 0 <= forward[b]:
                # Check lateral and vertical offsets at the interpolated crossing,
                # so a detour through another door or floor does not get credit.
                u = -forward[a]/(forward[b]-forward[a])
                lateral = side[a]+u*(side[b]-side[a])
                y = pos[a, 1]+u*(pos[b, 1]-pos[a, 1])
                if abs(lateral) <= gate.half_width and abs(y-end[1]) <= gate.half_height:
                    entered = True
                    if crossed is None:
                        crossed = round(float(t[a]+u*(t[b]-t[a])), 3)
            if entered and min(forward[a], forward[b]) >= gate.advance:
                advanced = round(float(t[b]), 3)
                break
        if advanced is not None:
            outcome = 'advanced'
        elif retry < len(t) and t[retry] <= until:
            outcome = 'retry'
        elif t[-1] < until:
            outcome = 'incomplete'
        else:
            outcome = 'crossed_only' if crossed is not None else 'missed'
        item = dict(slot=int(track[i, 2]), life=int(track[i, 3]), team=int(track[i, 4]),
                    first=float(t[i]), last=float(t[j]), dwell=round(float(t[j]-t[i]), 3),
                    frames=len(dwell), crossed=crossed, advanced=advanced, outcome=outcome,
                    peak_y=round(float(pos[i:stop, 1].max()), 3),
                    furthest_m=round(float(forward[j:stop].max()), 3))
        for name, keys in (('route', ['wx', 'wy', 'wz']), ('steer', ['sx', 'sz']),
                           ('plan', ['planx', 'planz']), ('bend', ['bendx', 'bendz'])):
            target = end if len(keys) == 3 else end[[0, 2]]
            item[name] = target_stats(dwell, columns, keys, target, gate.tolerance)
        if fields:
            item['fields'] = {key: dict(dwell=field_stats(dwell, columns, key),
                                        after=field_stats(after, columns, key)) for key in fields}
        yield item


def analyze(path, gate, fields=()):
    gate.direction()
    path = Path(path)
    with path.open(encoding='utf-8-sig') as stream:
        names = stream.readline().strip().split(',')
        cols = {k: i for i, k in enumerate(names)}
        if names[:10] != CORE or len(cols) != len(names):
            raise ValueError('Expected an anonymous motion CSV with unique columns')
        rows = np.loadtxt(stream, delimiter=',', ndmin=2)
    if not len(rows) or rows.shape[1] != len(names) or not np.isfinite(rows[:, :10]).all():
        raise ValueError('Missing or invalid motion data')
    if (np.diff(rows[:, 0]) < 0).any():
        raise ValueError('Non-monotonic sample times')
    if 'end' in cols:
        expected = np.r_[np.diff(rows[:, 0]) != 0, True]
        if not np.array_equal(rows[:, cols['end']], expected):
            raise ValueError('Broken or incomplete recording frame')
    events = [item for track in segments(rows) for item in visits(track, cols, gate, fields)]
    events.sort(key=lambda e: e['first'])
    return dict(run=path.parent.name if path.name == 'trace.csv' else path.stem,
                missing_fields=[k for k in fields if k not in cols],
                visits=len(events), crossed=sum(e['crossed'] is not None for e in events),
                advanced=sum(e['advanced'] is not None for e in events),
                incomplete=sum(e['outcome'] == 'incomplete' for e in events), events=events)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('tracks', nargs='+', type=Path)
    for key in ('entry', 'waypoint'):
        parser.add_argument('--'+key, nargs=3, type=float, required=True, metavar=('X','Y','Z'))
    parser.add_argument('--normal', nargs=2, type=float, metavar=('X','Z'),
                        help='Forward XZ direction, defaults to waypoint minus entry')
    for name, desc in [('radius', 'entry radius'), ('height', 'entry vertical half-band'),
                       ('tolerance', 'waypoint match radius'), ('half_width', 'gate lateral reach'),
                       ('half_height', 'gate vertical reach'), ('horizon', 'seconds after last close sample'),
                       ('advance', 'required metres past the gate')]:
        parser.add_argument('--'+name.replace('_','-'), type=float, default=getattr(Gate, name),
                            help=desc+' (default %(default)s)')
    parser.add_argument('--field', action='append', default=[], help='Extra numeric CSV column, repeatable')
    parser.add_argument('--json', action='store_true')
    args = vars(parser.parse_args())
    paths, fields, raw = args.pop('tracks'), args.pop('field'), args.pop('json')
    gate = Gate(**args)
    try:
        runs_data = [analyze(p, gate, fields) for p in paths]
    except (OSError, ValueError) as error:
        parser.error(str(error))
    if raw:
        print(json.dumps(dict(gate=asdict(gate), runs=runs_data), allow_nan=False))
        return
    for run in runs_data:
        print(run['run'], 'visits', run['visits'], 'crossed', run['crossed'],
              'advanced', run['advanced'], 'incomplete', run['incomplete'])
        if run['missing_fields']:
            print('Missing fields:', ', '.join(run['missing_fields']))
        print('slot first last dwell frames route steer plan bend cross advance result')
        for event in run['events']:
            matches = [event[key]['matches'] if event[key] else '-' for key in ('route','steer','plan','bend')]
            print(event['slot'], event['first'], event['last'], event['dwell'], event['frames'],
                  *matches, event['crossed'], event['advanced'], event['outcome'])
            if fields:
                print('  ', json.dumps(event['fields'], allow_nan=False))


if __name__ == '__main__':
    main()
