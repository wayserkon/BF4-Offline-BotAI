"""Compare continuous Metro infantry tracks and logged lane decisions.

Input directories contain trace.csv, trace.map, log.begin (byte offset) and
live.log (snapshot of the full server log). Use --current-log only while
recording. Counts include warm-up. A pressure interval starts at the first
siege wave for that team and ends at the matching end or recording boundary.
Use --pressure-seconds to compare the opening of the first interval only,
ending earlier if pressure lifts or the recording stops. Logs have
one-second resolution. Lane counts are repeated decisions, pitch counts are
sampled aim and trigger states. For ammo, count actions, world scans, arrival
at an item and observed inventory gains separately across the entire log.
The first forward crossing per team/slot/life is counted once per cohort.
The same continuous track must then reach the second cut and the B volume.
The 'same' subset is on the original wing at both cuts. It need not stay
there in between. Coordinates indicate lateral displacement, not corridor IDs.

--approach also measures 19% to 38% during pressure. Each count there is
in lives. A lock, health loss or quiet travel pause may overlap within an
unfinished life. None proves why the track ended or whether a wall blocked it.
"""
import argparse
from bisect import bisect_left
from collections import Counter, defaultdict
import csv
import json
import math
from pathlib import Path
import re
import statistics


# Local flag origins, X/Z ground plane. Match approach.h and path_search.h.
HOME = {1: ('C', -184.620, -283.316), 2: ('A', -197.793, -528.641)}
B = (-196.304, 64.621, -400.929)
ANCHOR = re.compile(r'^(?:gaze: (\d+) |(?:policy: opening cache ready|pitch: track|'
                    r'advice: (?:draw|review)|timing: draw|arms: request) .*?\bframe=(\d+)\b)')
META = re.compile(r'(\w+)=([^ ]+)')
SIDES = ('negative', 'center', 'positive')


def trace(path):
    if path.with_suffix('.map').read_text(encoding='utf-8-sig').strip() != 'XP0_Metro_ConquestLarge0':
        raise ValueError('Expected a Metro Conquest Large trace')
    times, tracks = {}, defaultdict(list)
    with path.open(encoding='utf-8-sig', newline='') as src:
        rows = csv.reader(src)
        header = next(rows)
        cols = [header.index(k) for k in 'sec frame team slot life x y z end'.split()]
        prev, complete = -1, True
        for row in rows:
            sec, frame, team, slot, life, x, y, z, end = (row[i] for i in cols)
            sec, frame, team = float(sec), int(frame), int(team)
            xyz = tuple(map(float, (x, y, z)))
            if (frame < prev or (frame != prev) != complete or team not in HOME or
                    not all(map(math.isfinite, (sec, *xyz))) or
                    (frame in times and sec != times[frame]) or
                    (prev >= 0 and frame != prev and sec <= times[prev])):
                raise ValueError('Unordered or incomplete trace')
            times[frame] = sec
            prev, complete = frame, end == '1'
            tracks[int(slot)].append((sec, team, int(life), xyz))
    if not complete or len(times) < 2:
        raise ValueError('Missing or partial final trace frame')
    return times, tracks


def segment(folder, current):
    file = folder / 'live.log'
    if not file.exists() and current:
        file = current
    pos = int((folder / 'log.begin').read_text(encoding='utf-8-sig'))
    if pos < 0:
        raise ValueError('Negative log offset')
    with file.open('rb') as src:
        src.seek(pos)
        data = src.read()
    if not data:
        old = file.with_name('BotMod_25205.old.log')
        if not old.exists():
            raise ValueError('Rotated log needs its original BotMod_25205.old.log')
        data = old.read_bytes()[pos:] + file.read_bytes()
    if data.count(b'core: loaded generation') != 1:
        raise ValueError('Expected one server generation in the log slice')
    day = last = 0
    for line in data.decode('utf-8', 'replace').splitlines():
        if not re.match(r'^\d\d:\d\d:\d\d ', line):
            continue
        wall = sum(int(v)*s for v, s in zip(line[:8].split(':'), (3600, 60, 1)))
        if wall < last - 43200:
            day += 86400
        last = wall
        yield day + wall, line[9:]


def alignment(times, lines):
    # Match actual engine frames, rather than assuming 60 frames per second
    # or that trace time starts at server boot. Wall times are truncated.
    frames, offsets = list(times), {}
    for wall, text in lines:
        anchor = ANCHOR.match(text)
        if not anchor:
            continue
        frame = int(anchor[1] or anchor[2])
        if not frames[0] <= frame <= frames[-1]:
            continue
        k = bisect_left(frames, frame)
        if frames[k] == frame:
            sec = times[frame]
        else:
            a, b = frames[k-1:k+1]
            sec = times[a] + (times[b]-times[a])*(frame-a)/(b-a)
        offsets[frame] = wall + .5 - sec
    if len(offsets) < 5:
        raise ValueError('Missing frame/time anchors')
    offset = statistics.median(offsets.values())
    if sum(abs(v-offset) > 1 for v in offsets.values()) > .01*len(offsets):
        raise ValueError('Inconsistent wall clock and trace')
    return offset, len(offsets)


def events(lines, offset, duration, limit=None):
    windows = {1: [], 2: []}
    active, lanes, slots = {}, {}, {}
    pitch, supplies = Counter(), Counter()

    def finish(team, end):
        start = active.pop(team)
        windows[team].append((start, end if limit is None else min(end, start+limit)))

    for wall, text in lines:
        t = max(0., min(duration, wall+.5-offset))
        if text.startswith(('siege: wave ', 'siege: end ')):
            args = dict(META.findall(text))
            team = int(args['team'])
            if text.startswith('siege: wave '):
                if limit is None or not windows[team]:
                    active.setdefault(team, t)
            elif team in active:
                finish(team, t)
        elif text.startswith('lanes: choice=') and ' assigned=' in text:
            args = dict(META.findall(text))
            assigned, wing = int(args['assigned']), int(args['wing'])
            team, slot = int(args['team']), int(args['b'])
            under_pressure = team in active and (limit is None or t <= active[team]+limit)
            for cohort in ('all', 'pressure') if under_pressure else ('all',):
                key = HOME[team][0] + '_' + cohort
                counts = lanes.setdefault(key, Counter())
                counts['logged'] += 1
                if assigned:
                    side = SIDES[assigned+1]
                    counts[side+'_assigned'] += 1
                    if wing == assigned:
                        counts[side+'_selected'] += 1
                        slots.setdefault((key, side), set()).add(slot)
                    elif wing:
                        counts['opposite'] += 1
        elif text.startswith('pitch: track '):
            args = dict(META.findall(text))
            pitch['samples'] += 1
            if args['fire'] == '1':
                pitch['trigger_samples'] += 1
                dy, read = float(args['dy']), float(args['actual'])
                for name, sign in [('up', 1), ('down', -1)]:
                    if read*sign > 0:
                        pitch[name] += 1
                        if dy*sign >= 1:
                            pitch[name+'_height_gap'] += 1
        elif text.startswith('packs: '):
            for weapon in ('U_Ammobag', 'U_PortableAmmopack'):
                if '/'+weapon+',' in text:
                    supplies[weapon] += 1
        elif text.startswith(('field: offer ', 'field: pickup ', 'field: gain ', 'supply: nearby ')):
            args = dict(META.findall(text))
            if args.get('kind') == '1':
                action = text.split(' ', 2)[1]
                supplies[action] += 1
                if action == 'gain' and args.get('entry') == '0':
                    supplies['primary_gain'] += 1
    for team in list(active):
        finish(team, duration)
    for (key, side), ids in slots.items():
        lanes[key][side+'_slots'] = len(ids)
    return windows, lanes, pitch, supplies


def crossings(tracks, team, periods, first=.38, second=.58, on_cut=None):
    _, x0, z0 = HOME[team]
    dx, dz = B[0]-x0, B[2]-z0
    length = math.hypot(dx, dz)
    width = min(26, .21*length)*.38
    seen, totals, unique = set(), defaultdict(Counter), defaultdict(set)

    def record(side, stage, slot):
        totals[side][stage] += 1
        unique[side, stage].add(slot)

    # Optional observer for metro_coverage. Report the actual band at this
    # cut, while the original totals below remain grouped by the first cut.
    def observe(stage, at, cut):
        fraction = (at-old)/(along-old)
        when = prev[2]+(sec-prev[2])*fraction
        height = prev[3][1]+(y-prev[3][1])*fraction
        lane = SIDES[2 if cut >= width else 0 if cut <= -width else 1]
        on_cut(stage, slot, life, when, lane, cut, height)

    for slot, rows in tracks.items():
        prev = None
        for sec, who, life, xyz in rows:
            index = next((k for k, (start, end) in enumerate(periods) if start <= sec <= end), None)
            if who != team or index is None:
                prev = None
                continue
            x, y, z = xyz
            along = ((x-x0)*dx+(z-z0)*dz)/(length*length)
            lateral = ((x-x0)*dz-(z-z0)*dx)/length
            if (prev is None or prev[0:2] != (life, index) or not 0 < sec-prev[2] <= .45 or
                    math.dist(prev[3], xyz) > 4):
                stage = 0
            else:
                old, edge = prev[4:]
                if stage == 0 and old < first <= along and (slot, life) not in seen:
                    seen.add((slot, life))
                    cut = edge+(lateral-edge)*(first-old)/(along-old)
                    sign = 1 if cut >= width else -1 if cut <= -width else 0
                    side = SIDES[sign+1]
                    record(side, 'first', slot)
                    if on_cut:
                        observe('first', first, cut)
                    stage = 1
                if stage == 1 and old < second <= along:
                    cut = edge+(lateral-edge)*(second-old)/(along-old)
                    same = cut*sign >= width if sign else abs(cut) < width
                    record(side, 'advance', slot)
                    if same:
                        record(side, 'same', slot)
                    if on_cut:
                        observe('second', second, cut)
                    stage = 2
                if stage == 2 and math.hypot(x-B[0], z-B[2]) <= 30 and abs(y-B[1]) <= 2.5:
                    record(side, 'B', slot)
                    if same:
                        record(side, 'same_B', slot)
                    stage = 3
            prev = life, index, sec, xyz, along, lateral
    return {side: {stage: [totals[side][stage], len(unique[side, stage])]
                   for stage in ('first', 'advance', 'same', 'B', 'same_B')} for side in SIDES}


def entrance(tracks, periods):
    """Time on the approach side of the observed Metro wall, including combat.

    Only charge an interval when both samples are inside the strip. Time at
    the wall alone cannot distinguish a blocked path from taking cover.
    """
    total = longest = 0.
    prolonged = set()
    for slot, rows in tracks.items():
        prev = None
        for sec, team, life, xyz in rows:
            x, y, z = xyz
            if team != 2 or not (-172 < x < -153 and 63 < y < 66 and -517 < z < -514.8):
                prev = None
                continue
            index = next((k for k, (start, end) in enumerate(periods) if start <= sec <= end), None)
            if index is None:
                prev = None
                continue
            if (prev is not None and prev[:2] == (life, index) and 0 < sec-prev[2] <= .45
                    and math.dist(prev[3], xyz) <= 4):
                total += sec-prev[2]
                dwell += sec-prev[2]
                longest = max(longest, dwell)
                if dwell >= 10:
                    prolonged.add((slot, life))
            else:
                dwell = 0.
            prev = life, index, sec, xyz
    return dict(soldier_seconds=round(total, 2), longest_seconds=round(longest, 2),
                lives_10s=len(prolonged))


def approach(tracks, samples, team, periods):
    """Identify the first approach per life. Never extend evidence past a gap."""
    entries = {}
    completed = set()

    def note(stage, slot, life, when, side, offset, height):
        if stage == 'first':
            entries[slot, life] = side, when
        else:
            completed.add((slot, life))

    totals = crossings(tracks, team, periods, first=.19, second=.38, on_cut=note)
    out = {side: dict(entered=x['first'][0], advanced=x['advance'][0],
                      same=x['same'][0], lock=0, loss=0, quiet_pause=0, at_end=0)
           for side, x in totals.items()}
    times = {slot: [s.sec for s in rows] for slot, rows in samples.items()}
    for (slot, life), (side, when) in entries.items():
        if (slot, life) in completed:
            continue
        rows = samples[slot]
        i = bisect_left(times[slot], when)
        prev = rows[i]
        end = next(b for a, b in periods if a <= prev.sec <= b)
        lock, loss, quiet = prev.enemy, False, False
        pause = 0.
        for j in range(i+1, len(rows)):
            row = rows[j]
            dt = row.sec-prev.sec
            if (row.team != team or row.life != life or row.sec > end or
                    not 0 < dt <= .45 or math.dist(row.pos, prev.pos) > 4):
                break
            lock |= row.enemy
            loss |= row.hp < prev.hp
            if (row.travel and prev.travel and not (prev.enemy or row.enemy)
                    and row.hp >= prev.hp and math.dist(row.pos, prev.pos) < .5*dt):
                pause += dt
                quiet |= pause >= 2
            else:
                pause = 0.
            prev = row
        counts = out[side]
        counts['lock'] += lock
        counts['loss'] += loss
        counts['quiet_pause'] += quiet
        counts['at_end'] += end-prev.sec <= .45
    return out


def analyze(folder, current=None, limit=None, include_approach=False):
    times, tracks = trace(folder/'trace.csv')
    lines = list(segment(folder, current))
    offset, anchors = alignment(times, lines)
    duration = max(times.values())
    windows, lanes, pitch, supplies = events(lines, offset, duration, limit)
    stages = {}
    wall = {'A_all': entrance(tracks, [(0, duration)])}
    if windows[2]:
        wall['A_pressure'] = entrance(tracks, windows[2])
    for team, (name, _, _) in HOME.items():
        stages[name+'_all'] = crossings(tracks, team, [(0, duration)])
        if windows[team]:
            stages[name+'_pressure'] = crossings(tracks, team, windows[team])
    extra = {}
    if include_approach:
        if __package__:
            from .metro_scan import tracks as read_samples
        else:
            from metro_scan import tracks as read_samples
        samples = read_samples(folder/'trace.csv')
        extra['approach_pressure'] = {HOME[t][0]: approach(tracks, samples, t, periods)
                                      for t, periods in windows.items() if periods}
    return dict(name=folder.name, seconds=duration, start_wall_seconds=round(offset, 3),
                anchors=anchors, pressure={HOME[t][0]: [[round(s, 2), round(e, 2)] for s, e in periods]
                                           for t, periods in windows.items()},
                lanes=lanes or None, pitch=pitch or None, packs=supplies, right_wall=wall,
                units=['lives', 'distinct slots'], crossings=stages, **extra)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('folders', type=Path, nargs='+')
    parser.add_argument('--current-log', type=Path)
    parser.add_argument('--pressure-seconds', type=float)
    parser.add_argument('--approach', action='store_true', help='Audit 19%% to 38%% under pressure')
    args = parser.parse_args()
    if args.pressure_seconds is not None and not 0 < args.pressure_seconds < math.inf:
        parser.error('--pressure-seconds must be finite and positive')
    for directory in args.folders:
        print(json.dumps(analyze(directory, args.current_log, args.pressure_seconds, args.approach)))
