"""Read-only Metro breakthrough audit. One JSON object per completed trial.

Use trace.csv/.map, log.begin and live.log (plus the previous log if rotated).
Only successful policy deployments may be associated with new infantry tracks.
Vehicle exits, revives and gaps can all start a new trace life. A nearby
friendly flag or beacon is never counted as a source of deployment.

Depth is measured from the team's home flag towards B in the X/Z plane.
Advanced = past the 58% cut. Deep = at least 10 m beyond B. For sustained
depth require three continuous seconds on foot in that region. This measures
geometry, not the actual enemy frontline. Flag owner 0 is inconclusive.

pressure_tracks records continuous visits past 58% during pressure, including
troops already there. Enemy proximity uses the upstream 25 m X/Z exclusion.
Absence of a nearby traced enemy does not establish spawn eligibility.
Squad overlaps use frame-stamped requests and recent lane observations only.
Each raid_request records one sampled candidate, possibly one of several.
infantry_gaps_s compares a failed attempt or first observed new body to the
preceding infantry track's last sample. These gaps are not death timers.
For a selected raid candidate, gap_to_failure_s measures the rejected request,
gap_to_body_s the new infantry sample. Only emit gaps with a prior team match.
"""
import argparse
from bisect import bisect_left
from collections import Counter, defaultdict
import csv
import json
import math
from pathlib import Path
from statistics import median

if __package__:
    from .metro_flanks import B, HOME, META, alignment, events, segment, trace
else:
    from metro_flanks import B, HOME, META, alignment, events, segment, trace


def depth(team, p):
    _, x, z = HOME[team]
    dx, dz = B[0]-x, B[2]-z
    length = math.hypot(dx, dz)
    forward = ((p[0]-x)*dx + (p[2]-z)*dz) / length
    return forward >= .58*length, forward >= length+10


def nearby(p, q, radius):
    return abs(p[1]-q[1]) <= 2.5 and math.hypot(p[0]-q[0], p[2]-q[2]) <= radius


def flag_samples(path):
    # A trace row may contain an unrelated flag. Never use the row's slot or team.
    flags, ids = {}, {}
    anchors = {'B': (B[0], B[2]), **{name: (x, z) for name, x, z in HOME.values()}}
    with path.open(encoding='utf-8-sig', newline='') as src:
        rows = csv.reader(src)
        header = next(rows)
        cols = [header.index(k) for k in ('sec', 'flag', 'owner', 'fx', 'fy', 'fz')]
        for row in rows:
            sec, flag, owner, x, y, z = (row[i] for i in cols)
            if flag in ('nan', '', '-1'):
                continue
            p = (float(x), float(y), float(z))
            names = [k for k, pos in anchors.items() if math.dist((p[0], p[2]), pos) <= 4]
            if len(names) != 1 or not math.isfinite(p[1]) or owner not in ('0', '1', '2'):
                raise ValueError('Unexpected Metro flag geometry or owner')
            name = names[0]
            if ids.setdefault(name, int(flag)) != int(flag):
                raise ValueError('Flag identity changed in this trace')
            location, history = flags.setdefault(name, (p, []))
            if math.dist(location, p) > .5 or (history and float(sec) <= history[-1][0]):
                raise ValueError('Conflicting flag observations')
            history.append((float(sec), int(owner)))
    if set(flags) != set(anchors) or len(set(ids.values())) != len(anchors):
        raise ValueError('Incomplete Metro flag history')
    return flags, {value: key for key, value in ids.items()}


def ownership(history):
    """Yield continuous ownership intervals and the last known full owner."""
    start = end = side = previous = 0
    for sec, team in history:
        gap = sec-end > .45
        if gap or team != side:
            if side:
                yield start, end, side, previous
                previous = side
            if gap:
                previous = 0
            side, start = team, sec
        end = sec
    if side:
        yield start, end, side, previous


class Footprints:
    def __init__(self, times, tracks):
        self.times, self.frames = times, list(times)
        self.tracks = tracks
        self.starts, self.at = defaultdict(list), {}
        for slot, rows in tracks.items():
            last = None
            for i, (sec, team, life, xyz) in enumerate(rows):
                self.at[slot, team, sec] = xyz
                if (team, life) != last and sec > 0:
                    self.starts[slot, team].append((sec, rows, i))
                last = team, life
        self.used = set()

    def stamp(self, frame):
        if frame in self.times:
            return self.times[frame]
        i = bisect_left(self.frames, frame)
        if 0 < i < len(self.frames):
            a, b = self.frames[i-1:i+1]
            if self.times[b]-self.times[a] <= .45:
                return self.times[a]+(self.times[b]-self.times[a])*(frame-a)/(b-a)

    def at_drop(self, slot, team, frame):
        sec = self.stamp(frame)
        if sec is None:
            return None
        i = bisect_left(self.frames, frame)
        f = min(self.frames[max(0, i-1):i+1], key=lambda k: abs(self.times[k]-sec))
        if abs(self.times[f]-sec) <= .2:
            return self.at.get((slot, team, self.times[f]))

    def arrival(self, bot, team, when, precise):
        # Log timestamps are truncated to seconds, the trace samples every 250 ms.
        low, high = (-.02, .35) if precise else (-.55, .85)
        rows = [r for r in self.starts[bot, team] if low <= r[0]-when <= high]
        if len(rows) != 1 or (bot, rows[0][0]) in self.used:
            return None
        self.used.add((bot, rows[0][0]))
        return rows[0]

    def gap_at_failure(self, slot, team, sec, precise):
        # Skip ambiguous failures when a living soldier is visible inside
        # the time uncertainty interval. Truncated log seconds cover +/- .5 s.
        uncertainty = .02 if precise else .5
        previous = next((row for row in reversed(self.tracks.get(slot, ()))
                         if row[0] <= sec+uncertainty), None)
        if previous and previous[1] == team and previous[0] < sec-uncertainty:
            return sec-previous[0]


def summary(seconds):
    if not seconds:
        return dict(samples=0)
    return dict(samples=len(seconds), min=round(min(seconds), 3),
                median=round(median(seconds), 3), max=round(max(seconds), 3))


def sustained(rows, index, require_deep=True):
    start, team, life, p = rows[index]
    prev = start
    for i in range(index+1, len(rows)):
        sec, side, current, q = rows[i]
        if ((team, life) != (side, current) or sec-prev > .45 or
                math.dist(p, q) > 4 or (require_deep and not depth(team, q)[1])):
            break
        if sec-start >= 3:
            return True
        prev, p = sec, q
    return False


def pressure_tracks(feet, windows, lines, offset, dispatches):
    """Keep pressure periods, lives and gaps separate. Count dispatch attempts,
    including retries, not the number of dead soldiers or successful spawns.
    """
    positions, lanes = defaultdict(list), defaultdict(list)
    for (_, team, sec), point in feet.at.items():
        positions[team, sec].append(point)
    for wall, line in lines:
        if line.startswith('lanes: choice='):
            a = dict(META.findall(line))
            if 'squad' in a:
                lanes[int(a['team']), int(a['b'])].append((wall+.5-offset, int(a['squad'])))
    visits = {team: [] for team in HOME}
    for slot, rows in feet.tracks.items():
        prev, last_life = None, None
        for sec, team, life, p in rows:
            if (team, life) != last_life:
                born, last_life = sec, (team, life)
            period = next((i for i, (a, b) in enumerate(windows[team]) if a <= sec <= b), None)
            if period is None or not depth(team, p)[0]:
                prev = None
                continue
            key = team, life, period
            if (prev is None or prev[0] != key or sec-prev[1] > .45 or math.dist(prev[2], p) > 4):
                # Lane messages have +/- .5 s uncertainty. Do not infer membership
                # from the slot number, an earlier life or an ambiguous reassignment.
                squads = {sq for stamp, sq in lanes[team, slot]
                          if max(born+.5, sec-6) <= stamp <= sec+.5}
                squad = next(iter(squads)) if len(squads) == 1 else None
                visit = dict(slot=slot, life=life, start=sec, lane_squad=squad or None,
                             samples=0, enemy_within_25m=0, enemy_unknown=0,
                             min_nearest_m=None, max_nearest_m=None, longest_clear_s=0.)
                visits[team].append(visit)
                clear = None
            prev = key, sec, p
            visit['last'] = sec
            visit['samples'] += 1
            enemies = positions.get((3-team, sec))
            if not enemies:
                visit['enemy_unknown'] += 1
                clear = None
                continue
            dist = min(math.hypot(p[0]-q[0], p[2]-q[2]) for q in enemies)
            if dist < 25:
                visit['enemy_within_25m'] += 1
                clear = None
            else:
                if clear is None:
                    clear = sec
                visit['longest_clear_s'] = max(visit['longest_clear_s'], round(sec-clear, 3))
            for name, fn in [('min_nearest_m', min), ('max_nearest_m', max)]:
                old = visit[name]
                visit[name] = round(dist, 2) if old is None else fn(old, round(dist, 2))
    for team, tracks in visits.items():
        tracks.sort(key=lambda v: v['start'])
        for v in tracks:
            v['squad_dispatches'] = None
            if v['lane_squad'] and dispatches[team]:
                v['squad_dispatches'] = sum(v['start'] <= t <= v['last'] and slot != v['slot']
                                             and sq == v['lane_squad'] for t, slot, sq in dispatches[team])
    return visits


def audit(lines, offset, duration, feet, flags, names):
    windows = events(lines, offset, duration)[0]
    keys = ('deploy_requests deploy_stamped deploy_ok mate_ok deploy_new_life mate_near_new_life '
            'raid_draws raid_goals raid_requests raid_candidate_ok raid_candidate_near_new_life '
            'raid_not_selected raid_selected raid_failed raid_fallback raid_near_continuous_3s '
            'guerrilla_candidate radio_near_candidate guerrilla_arrival joined_raid '
            'advanced_new_life deep_new_life deep_near_mate deep_continuous_3s '
            'beacon_attempts raid_beacon_attempts beacon_inventory_decreased beacon_debits '
            'beacon_entity_links raid_beacon_entity_links linked_placer_located linked_placer_deep '
            'near_held_nonhome_flag held_nonhome_3s held_enemy_flag_3s').split()
    rounds = {t: Counter(dict.fromkeys(keys, 0)) for t in HOME}
    pressed = {t: counts.copy() for t, counts in rounds.items()}
    holds = {k: list(ownership(history)) for k, (_, history) in flags.items()}
    dispatches, choices, gaps = defaultdict(list), defaultdict(list), defaultdict(list)

    def count(side, sec, key):
        rounds[side][key] += 1
        if any(s <= sec <= e for s, e in windows[side]):
            pressed[side][key] += 1

    def observe(a, sec):
        team, slot, mate = (int(a[k]) for k in ('team', 'bot', 'mate'))
        frame = int(a['frame']) if 'frame' in a else None
        exact = feet.stamp(frame) if frame is not None else None
        squad = int(a['squad']) if 'squad' in a else None
        request = pending if (pending and 0 <= sec-pending[0] <= 1 and
                              (slot, team) == pending[1:3] and
                              (frame is None or frame == pending[3]['frame']) and
                              (squad is None or squad == pending[3]['squad'])) else None
        rear = landing if (landing and 0 <= sec-landing[0] <= 1 and
                           (slot, team, mate) == landing[1:4] and
                           (frame is None or exact == landing[4])) else None
        if frame is not None:
            if exact is None or abs(sec-exact) > 1:
                count(team, sec, 'deploy_unaligned')
                return
            sec = exact
            if squad and squad > 0:
                dispatches[team].append((sec, slot, squad))
                count(team, sec, 'deploy_stamped')
        elif request or rear:
            sec = request[3]['sec'] if request else rear[4]
        count(team, sec, 'deploy_requests')
        raid = None
        if request:
            r = request[3]
            if r['mate'] != r['candidate']:
                r['result'] = 'not_selected'
                count(team, sec, 'raid_not_selected')
            elif a['ok'] != '1':
                r['result'] = 'failed'
                count(team, sec, 'raid_failed')
            elif mate < 0:
                r['result'] = 'fallback'
                count(team, sec, 'raid_fallback')
            elif mate == r['candidate'] and slot != mate:
                raid = r
                raid['result'] = 'ok'
                count(team, sec, 'raid_candidate_ok')
            else:
                r['result'] = 'mismatch'
        precise = bool(request or rear or exact is not None)
        if a['ok'] != '1':
            gap = feet.gap_at_failure(slot, team, sec, precise)
            if gap is not None:
                gaps[team, 'failed_attempt'].append(gap)
                if request and request[3]['result'] == 'failed':
                    request[3]['gap_to_failure_s'] = round(gap, 3)
            return
        count(team, sec, 'deploy_ok')
        if mate >= 0:
            count(team, sec, 'mate_ok')
        if rear:
            count(team, sec, 'rear_report_ok')
        start = feet.arrival(slot, team, sec, precise)
        if not start:
            return
        when, rows, i = start
        if i and rows[i-1][1] == team:
            gap = when-rows[i-1][0]
            gaps[team, 'new_life'].append(gap)
            if raid:
                raid['gap_to_body_s'] = round(gap, 3)
        point = rows[i][3]
        peer = feet.at.get((mate, team, when))
        close = mate >= 0 and mate != slot and peer and nearby(point, peer, 6)
        advanced, deep = depth(team, point)
        count(team, sec, 'deploy_new_life')
        if raid:
            raid['result'] = 'new_life'
            raid['advanced'] = advanced
        if rear:
            count(team, sec, 'rear_report_new_life')
        if close:
            count(team, sec, 'mate_near_new_life')
            if raid:
                raid['result'] = 'near'
                raid['distance_m'] = round(math.dist(point, peer), 2)
                raid['continuous_3s'] = sustained(rows, i, require_deep=False)
                if raid['continuous_3s']:
                    count(team, sec, 'raid_near_continuous_3s')
                count(team, sec, 'raid_candidate_near_new_life')
        if advanced:
            count(team, sec, 'advanced_new_life')
        if deep:
            count(team, sec, 'deep_new_life')
            if close:
                count(team, sec, 'deep_near_mate')
            if sustained(rows, i):
                count(team, sec, 'deep_continuous_3s')
        for name, intervals in holds.items():
            if (name != HOME[team][0] and nearby(point, flags[name][0], 30) and
                    any(owner == team and begin+3 <= when <= end for begin, end, owner, _ in intervals)):
                count(team, sec, 'near_held_nonhome_flag')
                if rear and mate < 0 and not request and name == names.get(rear[5]):
                    count(team, sec, 'default_near_held_nonhome_flag')
                break

    pending = landing = None
    attempts, debits, linked = {}, {}, set()
    plans = {}
    for wall, line in lines:
        if not line.startswith(('policy: raid_request ', 'policy: deploy ', 'beacon: attempt ',
                                'beacon: review ', 'countergear: debit ', 'countergear: link ',
                                'siege: raid_draw ', 'policy: rear_arrival ', 'guerrilla: ')):
            continue
        a = dict(META.findall(line))
        sec = wall+.5-offset
        if line.startswith(('guerrilla: candidate ', 'guerrilla: arrival ')):
            team = int(a['team'])
            stamp = feet.stamp(int(a['frame']))
            if stamp is None or abs(sec-stamp) > 1:
                count(team, sec, 'guerrilla_unaligned')
                continue
            if line.startswith('guerrilla: candidate '):
                count(team, stamp, 'guerrilla_candidate')
                if a['radio'] == '1':
                    count(team, stamp, 'radio_near_candidate')
            else:
                count(team, stamp, 'guerrilla_arrival')
                if a['join'] == '1':
                    count(team, stamp, 'joined_raid')
            continue
        if line.startswith('guerrilla: ') and line.split()[1] not in ('plan', 'anchor', 'capture', 'end'):
            continue
        # Early beacon logs cannot attribute attempts to either team.
        if line.startswith('beacon: ') and 'team' not in a:
            continue
        team = int(a['team'])
        if line.startswith('guerrilla: '):
            stage = line.split()[1]
            frame = int(a['frame'])
            stamp = feet.stamp(frame)
            key = team, int(a['squad'])
            name = names.get(int(a['goal']))
            if stamp is None or not name or abs(sec-stamp) > 1:
                count(team, sec, 'guerrilla_unaligned')
                continue
            count(team, stamp, 'guerrilla_'+stage)
            if stage == 'plan':
                plans[key] = name
            elif stage == 'end':
                if plans.get(key) == name:
                    del plans[key]
            elif plans.get(key) == name and stage == 'anchor':
                pos = feet.at_drop(int(a['b']), team, frame)
                if pos and depth(team, pos)[1]:
                    count(team, stamp, 'guerrilla_anchor_deep')
            elif plans.get(key) == name and stage == 'capture':
                # The objective belongs to the team. The log cannot credit
                # that squad alone, even if its current plan names this flag.
                for begin, end, owner, previous in holds[name]:
                    if owner == team and begin-.35 <= stamp <= end+.35 and end-begin >= 3:
                        count(team, stamp, 'guerrilla_capture_held_3s')
                        if previous == 3-team and name != HOME[team][0]:
                            count(team, stamp, 'guerrilla_capture_enemy_held_3s')
                        break
        elif line.startswith('policy: raid_request '):
            exact = feet.stamp(int(a['frame']))
            pending = None
            if exact is not None and abs(sec-exact) <= 1:
                r = {key: int(a[key]) for key in ('bot', 'frame', 'mate', 'squad', 'candidate')}
                r.update(sec=exact, result='unmatched')
                if r['mate'] == r['candidate']:
                    count(team, exact, 'raid_selected')
                choices[team].append(r)
                pending = sec, r['bot'], team, r
            count(team, exact if pending else sec, 'raid_requests')
        elif line.startswith('policy: rear_arrival '):
            exact = feet.stamp(int(a['frame']))
            landing = None
            if exact is not None and abs(sec-exact) <= 1:
                landing = (sec, int(a['bot']), team, int(a['mate']), exact, int(a['default_near']))
        elif line.startswith('policy: deploy '):
            observe(a, sec)
            pending = landing = None
        elif line.startswith('siege: raid_draw '):
            count(team, sec, 'raid_draws')
            if int(a['goal']) >= 0:
                count(team, sec, 'raid_goals')
        elif line.startswith('beacon: attempt '):
            attempts[team, int(a['b'])] = sec, a['raid'] == '1'
            count(team, sec, 'beacon_attempts')
            if a['raid'] == '1':
                count(team, sec, 'raid_beacon_attempts')
        elif line.startswith('beacon: review '):
            if a['used'] == '1' and 0 <= int(a['left']) < int(a['before']):
                count(team, sec, 'beacon_inventory_decreased')
        elif a['kind'] == 'beacon':
            slot, frame = int(a['owner']), int(a['drop'])
            key = team, slot, frame
            if line.startswith('countergear: debit '):
                if key in debits or not 0 <= int(a['left']) < int(a['before']):
                    continue
                attempt = attempts.pop((team, slot), None)
                raid = bool(attempt and 0 <= sec-attempt[0] <= 3 and attempt[1])
                stamp = feet.stamp(frame)
                debits[key] = (stamp if stamp is not None else sec, raid)
                count(team, debits[key][0], 'beacon_debits')
            elif key in debits and key not in linked:
                linked.add(key)
                when, raid = debits[key]
                count(team, when, 'beacon_entity_links')
                if raid:
                    count(team, when, 'raid_beacon_entity_links')
                # The trace point is the soldier's location, not the entity origin.
                pos = feet.at_drop(slot, team, frame)
                if pos:
                    count(team, when, 'linked_placer_located')
                    if depth(team, pos)[1]:
                        count(team, when, 'linked_placer_deep')

    tracks = pressure_tracks(feet, windows, lines, offset, dispatches)
    result = {}
    for t, (name, _, _) in HOME.items():
        changes = []
        for point, periods in holds.items():
            for begin, end, owner, previous in periods:
                if owner != t or end-begin < 3:
                    continue
                kind = 'takeover' if previous == 3-t else 'restored' if previous == t else 'claim'
                changes.append(dict(flag=point, kind=kind, start=begin, last=end))
                if point != name and kind != 'restored':
                    count(t, begin, 'held_nonhome_3s')
                    if kind == 'takeover':
                        count(t, begin, 'held_enemy_flag_3s')
        result[name] = dict(team=t, pressure=[[round(s, 2), round(e, 2)] for s, e in windows[t]],
                            pressure_tracks=tracks[t], raid_choices=choices[t],
                            infantry_gaps_s={k: summary(gaps[t, k]) for k in ('failed_attempt', 'new_life')},
                            holds=sorted(changes, key=lambda a: a['start']),
                            whole=rounds[t], under_pressure=pressed[t])
    return result


def analyze(folder):
    path = folder/'trace.csv'
    times, tracks = trace(path)
    lines = list(segment(folder, None))
    offset, anchors = alignment(times, lines)
    duration = max(times.values())
    return dict(name=folder.name, seconds=duration, anchors=anchors,
                sides=audit(lines, offset, duration, Footprints(times, tracks), *flag_samples(path)),
                unobservable=['beacon_registration', 'beacon_spawn', 'vehicle_spawn',
                              'flag_spawn_eligibility', 'flag_spawn', 'enemy_reassignment'])


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('folders', type=Path, nargs='+')
    for directory in parser.parse_args().folders:
        print(json.dumps(analyze(directory), sort_keys=True, allow_nan=False))
