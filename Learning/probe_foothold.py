"""Read-only Metro breakthrough audit. One JSON object per completed trial.

Use trace.csv/.map, log.begin and live.log (plus the previous log if rotated).
Only successful policy deployments may be associated with new infantry tracks.
Vehicle exits, revives and gaps can all start a new trace life. A nearby
friendly flag or beacon is never counted as a source of deployment.

Depth is measured from the team's home flag towards B in the X/Z plane.
Advanced = past the 58% cut. Deep = at least 10 m beyond B. For sustained
depth require three continuous seconds on foot in that region. This measures
geometry, not the actual enemy frontline. Flag owner 0 is inconclusive.
"""
import argparse
from bisect import bisect_left
from collections import Counter, defaultdict
import csv
import json
import math
from pathlib import Path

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


def sustained(rows, index):
    start, team, life, p = rows[index]
    prev = start
    for i in range(index+1, len(rows)):
        sec, side, current, q = rows[i]
        if ((team, life) != (side, current) or sec-prev > .45 or
                math.dist(p, q) > 4 or not depth(team, q)[1]):
            break
        if sec-start >= 3:
            return True
        prev, p = sec, q
    return False


def audit(lines, offset, duration, feet, flags, names):
    windows = events(lines, offset, duration)[0]
    keys = ('deploy_requests deploy_ok mate_ok deploy_new_life mate_near_new_life '
            'raid_draws raid_goals raid_requests raid_candidate_ok raid_candidate_near_new_life '
            'guerrilla_candidate radio_near_candidate guerrilla_arrival joined_raid '
            'advanced_new_life deep_new_life deep_near_mate deep_continuous_3s '
            'beacon_attempts raid_beacon_attempts beacon_inventory_decreased beacon_debits '
            'beacon_entity_links raid_beacon_entity_links linked_placer_located linked_placer_deep '
            'near_held_nonhome_flag held_nonhome_3s held_enemy_flag_3s').split()
    rounds = {t: Counter(dict.fromkeys(keys, 0)) for t in HOME}
    pressed = {t: counts.copy() for t, counts in rounds.items()}
    holds = {k: list(ownership(history)) for k, (_, history) in flags.items()}

    def count(side, sec, key):
        rounds[side][key] += 1
        if any(s <= sec <= e for s, e in windows[side]):
            pressed[side][key] += 1

    def observe(a, sec):
        team, slot, mate = (int(a[k]) for k in ('team', 'bot', 'mate'))
        request = pending if (pending and 0 <= sec-pending[0] <= 1 and
                              (slot, team) == pending[1:3]) else None
        rear = landing if (landing and 0 <= sec-landing[0] <= 1 and
                           (slot, team, mate) == landing[1:4]) else None
        if request or rear:
            sec = request[3] if request else rear[4]
        count(team, sec, 'deploy_requests')
        if a['ok'] != '1':
            return
        count(team, sec, 'deploy_ok')
        if mate >= 0:
            count(team, sec, 'mate_ok')
        raid = request and mate >= 0 and mate == request[4] == request[5]
        if raid:
            count(team, sec, 'raid_candidate_ok')
        if rear:
            count(team, sec, 'rear_report_ok')
        start = feet.arrival(slot, team, sec, bool(request or rear))
        if not start:
            return
        when, rows, i = start
        point = rows[i][3]
        peer = feet.at.get((mate, team, when))
        close = mate >= 0 and mate != slot and peer and nearby(point, peer, 6)
        advanced, deep = depth(team, point)
        count(team, sec, 'deploy_new_life')
        if rear:
            count(team, sec, 'rear_report_new_life')
        if close:
            count(team, sec, 'mate_near_new_life')
            if raid:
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
                pending = (sec, int(a['bot']), team, exact, int(a['mate']), int(a['candidate']))
            count(team, sec, 'raid_requests')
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
