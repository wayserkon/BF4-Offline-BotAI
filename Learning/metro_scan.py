"""Compare ordinary Metro travel in completed live_sample.inc recordings.

Usage: python Learning/metro_scan.py base/trace.csv candidate/trace.csv [--hotspots 5]
All rates use elapsed soldier-seconds, never the nominal 4 Hz. Include mode 3
with a target at least 6 horizontal metres away. Skip manual orders, known
support/escort duties, cover, holding, pursuit, and the first second after
spawn, enemy lock or health loss. These are proxies, not proof of intent:
yaw is body heading, not gun aim. It cannot measure pitch or locate a target.

Horizontal speed bands are <0.5, 0.5–4.8, and >=4.8 m/s. At >=1.5 m/s
compare yaw to observed motion and to the local steering point (>=0.75 m
away). Back means >=120 degrees off. On fast approaches within 30 degrees
of steering, count 15–90 degrees off movement and 1 s sweeps (yaw offset
range >=20 degrees, travel heading within 15 degrees). Return and spin use
trailing 4 s windows ending <=2 m from start in 3D with >=6 m horizontal
path or >=300 degrees of net yaw respectively. Overlapping windows measure
time exhibiting the pattern, not independent events or confirmed failures.

--hotspots N adds the N busiest 5 m cells per team and metric. XYZ are
centres rounded to the nearest 5 m (Y is height). Each increment belongs to
its endpoint, including the first 2 s credited when a pause qualifies. Lives
are distinct (slot, life) pairs. longest_s is one uninterrupted run of credit
in this cell for one life. Its slot, life and time bounds locate it in the
trace. For spins, inspect the preceding 4 s too. Totals include omitted cells.
"""
import argparse
from collections import Counter, defaultdict, deque
import csv
import json
import math
from pathlib import Path
from typing import NamedTuple


class Sample(NamedTuple):
    batch: int
    sec: float
    team: int
    life: int
    pos: tuple
    yaw: float
    hp: float
    steering: tuple
    sprint: bool
    enemy: bool
    travel: bool


def tracks(path):
    if path.with_suffix('.map').read_text(encoding='utf-8-sig').strip() != 'XP0_Metro_ConquestLarge0':
        raise ValueError('Expected a Metro Conquest Large trace')
    result = defaultdict(list)
    last, batch, complete = (-1, -1.), 0, True
    with path.open(encoding='utf-8-sig', newline='') as stream:
        rows = csv.DictReader(stream)
        for row in rows:
            now = int(row['frame']), float(row['sec'])
            slot, team, life = (int(row[k]) for k in ('slot', 'team', 'life'))
            if complete:
                if now[0] <= last[0] or now[1] <= last[1]:
                    raise ValueError('Non-increasing sample time')
                batch += 1
                last = now
            if (now != last or row['end'] not in ('0', '1') or
                    (result[slot] and result[slot][-1].batch == batch)):
                raise ValueError('Duplicate or incomplete trace frame')
            complete = row['end'] == '1'
            x, y, z, yaw, hp, tx, tz, sx, sz = (
                float(row[k]) for k in 'x y z yaw hp tx tz sx sz'.split())
            if team not in (1, 2) or not all(map(math.isfinite, (now[1], x, y, z, yaw, hp))):
                raise ValueError('Invalid infantry sample')
            travel = (row['mode'] == '3' and math.isfinite(math.hypot(tx-x, tz-z))
                      and math.hypot(tx-x, tz-z) >= 6
                      and int(row['decision']) not in (1, 2, 3, 5, 10)
                      and all(row[k] == '0' for k in ('manual', 'hold', 'cover', 'give', 'place', 'pursuit')))
            result[slot].append(Sample(batch, now[1], team, life, (x, y, z), yaw, hp,
                                       (sx-x, sz-z), row['sprint'] == '1', row['enemy'] != '0', travel))
    if not complete or batch < 2:
        raise ValueError('Missing or partial final trace frame')
    return result


def turn(a, b):
    # OFF_SOLDIER_YAW uses atan2(dx, dz); the seam is not a full revolution.
    return math.degrees(math.remainder(a-b, math.tau))


class _Cell:
    def __init__(self):
        self.seconds = self.longest = 0.
        self.lives = set()
        self.last = None

    def add(self, slot, row, seconds):
        key = slot, row.life
        self.seconds += seconds
        self.lives.add(key)
        if self.last != (key, row.batch-1):
            self.streak = 0.
        self.last = key, row.batch
        self.streak += seconds
        if self.streak > self.longest:
            self.longest = self.streak
            self.example = dict(slot=slot, life=row.life, start_s=round(row.sec-self.streak, 3),
                                end_s=round(row.sec, 3))


class _Hotspots:
    def __init__(self):
        self.groups = defaultdict(lambda: defaultdict(_Cell))

    def add(self, metric, slot, row, seconds):
        xyz = tuple(round(v/5)*5 for v in row.pos)
        self.groups[row.team, metric][xyz].add(slot, row, seconds)

    def report(self, team, metric, limit):
        cells = self.groups[team, metric]
        ranked = sorted(cells, key=lambda xyz: (-round(cells[xyz].seconds, 6), xyz))
        lives = set()
        for c in cells.values():
            lives.update(c.lives)
        top = []
        for xyz in ranked[:limit]:
            c = cells[xyz]
            top.append(dict(xyz=list(xyz), soldier_seconds=round(c.seconds, 3), lives=len(c.lives),
                            longest_s=round(c.longest, 3), **c.example))
        return dict(soldier_seconds=round(sum(c.seconds for c in cells.values()), 3),
                    lives=len(lives), cell_count=len(cells), cells=top)


def measure(samples, totals, *, slot=None, spots=None):
    prev = None
    window, run = deque(), deque()
    pause = quiet = 0.
    for row in samples:
        dt = row.sec-prev.sec if prev else 0.
        broken = (not prev or row.batch != prev.batch+1 or row.life != prev.life or
                  row.team != prev.team or not 0 < dt <= .50 or math.dist(row.pos, prev.pos) > 10*dt)
        if broken or row.enemy or row.hp < prev.hp:
            quiet = row.sec+1
        if broken or prev.sec < quiet or not (row.travel and prev.travel):
            window.clear()
            run.clear()
            pause = 0.
            prev = row
            continue
        c = totals[row.team]
        c['travel'] += dt
        dx, dz = row.pos[0]-prev.pos[0], row.pos[2]-prev.pos[2]
        distance = math.hypot(dx, dz)
        speed = distance/dt
        c['run' if speed >= 4.8 else 'slow' if speed >= .5 else 'still'] += dt
        if prev.sprint:
            c['sprint_input'] += dt
        # Include the first two seconds exactly once when a pause qualifies.
        if speed < .5:
            if pause+dt >= 2:
                credit = dt if pause >= 2 else pause+dt
                c['pause_2s'] += credit
                if spots is not None:
                    spots.add('pause_2s', slot, row, credit)
            pause += dt
        else:
            pause = 0.
        straight = False
        if speed >= 1.5:
            c['moving'] += dt
            heading = math.atan2(dx, dz)
            error = abs(turn(row.yaw, heading))
            if error >= 120:
                c['back'] += dt
            length = math.hypot(*row.steering)
            if math.isfinite(length) and length >= .75:
                goal = math.atan2(*row.steering)
                c['steered'] += dt
                if abs(turn(row.yaw, goal)) >= 120:
                    c['back_to_steer'] += dt
                if speed >= 4.8 and abs(turn(heading, goal)) <= 30:
                    straight = True
                    c['straight_run'] += dt
                    if 15 <= error <= 90:
                        c['off_axis'] += dt
        if straight:
            run.append((prev.sec, heading, turn(row.yaw, heading)))
            while len(run) > 1 and row.sec-run[1][0] >= 1:
                run.popleft()
            if row.sec-run[0][0] >= 1 and all(abs(turn(h, heading)) <= 15 for _, h, _ in run):
                c['steady'] += dt
                offsets = [angle for _, _, angle in run]
                if max(map(abs, offsets)) <= 90 and max(offsets)-min(offsets) >= 20:
                    c['sweep'] += dt
        else:
            run.clear()

        # Each eligible endpoint contributes dt once, not a count of independent
        # events. Require low 3D net progress even when horizontal paths overlap.
        window.append((prev, distance, turn(row.yaw, prev.yaw)))
        while len(window) > 1 and row.sec-window[1][0].sec >= 4:
            window.popleft()
        if row.sec-window[0][0].sec >= 4:
            c['window'] += dt
            if math.dist(row.pos, window[0][0].pos) <= 2:
                if sum(step[1] for step in window) >= 6:
                    c['return'] += dt
                if abs(sum(step[2] for step in window)) >= 300:
                    c['spin'] += dt
                    if spots is not None:
                        spots.add('spin', slot, row, dt)
        prev = row


def summary(c):
    def pct(key, base='travel'):
        return round(100*c[key]/c[base], 3) if c[base] else None

    return dict(travel_s=round(c['travel'], 2), sprint_input_pct=pct('sprint_input'),
                run_pct=pct('run'), slow_pct=pct('slow'), still_pct=pct('still'),
                pause_2s_pct=pct('pause_2s'), moving_s=round(c['moving'], 2),
                back_pct=pct('back', 'moving'), steered_s=round(c['steered'], 2),
                back_to_steer_pct=pct('back_to_steer', 'steered'),
                straight_run_s=round(c['straight_run'], 2), off_axis_pct=pct('off_axis', 'straight_run'),
                steady_s=round(c['steady'], 2), sweep_pct=pct('sweep', 'steady'),
                window_s=round(c['window'], 2), return_pct=pct('return', 'window'), spin_pct=pct('spin', 'window'))


def scan(path, hotspots=0):
    if type(hotspots) is not int or hotspots < 0:
        raise ValueError('hotspots must be a nonnegative integer')
    totals = {1: Counter(), 2: Counter()}
    spots = _Hotspots() if hotspots else None
    for slot, samples in tracks(path).items():
        measure(samples, totals, slot=slot, spots=spots)
    result = dict(run=path.parent.name, both=summary(totals[1]+totals[2]),
                  team1=summary(totals[1]), team2=summary(totals[2]))
    if spots is not None:
        result['hotspots'] = {
            f'team{team}': {k: spots.report(team, k, hotspots) for k in ('spin', 'pause_2s')}
            for team in totals}
    return result


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('traces', type=Path, nargs='+')
    parser.add_argument('--hotspots', type=int, default=0, metavar='N',
                        help='Show N cells per team for spin and long pauses (default off)')
    args = parser.parse_args()
    if args.hotspots < 0:
        parser.error('--hotspots must be nonnegative')
    print(json.dumps([scan(p, args.hotspots) for p in args.traces], indent=2))
