"""Lane coverage by equal, non-overlapping time windows in Metro.

Run python Learning/metro_coverage.py base wide --window 30. Supply run
directories or their trace.csv. Use --start 30 to omit the opening. The
same full windows are used for every run. Sample gaps over 0.45 s invalidate
the affected windows in every run, never scoring a missing period as zero.

First and second are actual bands at 38% and 58% from A or C to B. Unlike
metro_flanks.advance, second does not credit the original band after a lane
change. Same is the subset still in the original band at the second cut.
The continuous life is followed across windows, counting each cut once in
the whole recording. Timestamps and heights interpolate adjacent samples.

Separate exploratory height probe at 90% (within 30 m horizontally of B):
count first-to-probe changes >=3 m, and levels relative to B's +/-2.5 m
band. A split window requires two different slots passing within 4 horizontal
metres and at least 3 vertical metres apart. They need not be there together.
"""
import argparse
from collections import Counter
import json
import math
import statistics
from pathlib import Path

if __package__:
    from .metro_flanks import B, HOME, SIDES, crossings, trace
else:
    from metro_flanks import B, HOME, SIDES, crossings, trace


LIMITS = [
    'L/C/R = negative/center/positive relative to each home-to-B axis, not corridor IDs.',
    'First 38%, second 58%. Interpolated crossing times in [start,end). Each life contributes at most once per cut.',
    'A mark means at least one forward passage during that window, not simultaneous use, ownership or reaching B.',
    'Second requires a continuous first-to-second track. Same does not require staying in that band between cuts.',
    'Exploratory 90% cut within 30 m of B: +/-2.5 m height band, rise/fall from first cut.',
    'Split = two slots within 4 m horizontally and >=3 m apart vertically in the same window. No confirmed stairs or tunnels.',
]


def lane_stats(bands):
    # Set membership, not sample or crossing counts, determines coverage.
    n = len(bands)
    counts = Counter(map(len, bands))
    lanes = {label: sum(side in active for active in bands)
             for label, side in zip(('left', 'center', 'right'), SIDES)}
    return dict(timeline=[''.join(letter if side in active else '-'
                                  for letter, side in zip('LCR', SIDES)) for active in bands],
                active_windows=lanes, active_pct={k: round(100*v/n, 2) for k, v in lanes.items()},
                windows_by_0_to_3_lanes=[counts[i] for i in range(4)],
                pct_by_0_to_3_lanes=[round(100*counts[i]/n, 2) for i in range(4)],
                two_or_more_pct=round(100*(counts[2]+counts[3])/n, 2))


def coverage(tracks, team, duration, starts, width):
    bands = {stage: [set() for _ in starts] for stage in ('first', 'second', 'same')}
    origins, profile = {}, Counter()
    points = [[] for _ in starts]
    schedule = {start: i for i, start in enumerate(starts)}
    _, x0, z0 = HOME[team]
    remaining = .1*math.hypot(B[0]-x0, B[2]-z0)

    def window(when):
        # Left-closed intervals. Suppress sub-microsecond floating point
        # round-off at the boundary, not the trace's own timing uncertainty.
        index = (round(when, 6)-starts[0])//width
        return schedule.get(starts[0]+int(index)*width)

    def note(stage, slot, life, when, side, offset, height):
        if stage == 'first':
            origins[slot, life] = side, height
        k = window(when)
        if k is None:
            return
        bands[stage][k].add(side)
        if stage == 'second' and origins[slot, life][0] == side:
            bands['same'][k].add(side)

    def near_b(stage, slot, life, when, side, offset, height):
        if stage != 'second' or math.hypot(offset, remaining) > 30:
            return
        k = window(when)
        if k is not None:
            y = origins[slot, life][1]
            profile['rise' if height-y >= 3 else 'fall' if y-height >= 3 else 'other'] += 1
            profile['below' if height < B[1]-2.5 else 'above' if height > B[1]+2.5 else 'level'] += 1
            points[k].append((slot, offset, height))

    # Never restart the life/time deduplication at a window boundary.
    crossings(tracks, team, [(0, duration)], on_cut=note)
    crossings(tracks, team, [(0, duration)], second=.90, on_cut=near_b)
    report = {stage: lane_stats(rows) for stage, rows in bands.items()}
    # At one cross-section the along-axis coordinate is fixed, so the
    # difference between offsets is the horizontal separation in metres.
    split = [start for start, rows in zip(starts, points)
             if any(a != b and abs(x-z) <= 4 and abs(y-h) >= 3
                    for i, (a, x, y) in enumerate(rows) for b, z, h in rows[:i])]
    report['height_near_B'] = dict(rise_3m=profile['rise'], fall_3m=profile['fall'],
                                   other=profile['other'], below=profile['below'],
                                   level=profile['level'], above=profile['above'], split_windows=split)
    return report


def opening_bends(tracks):
    """First C-side life only, from the first approach to the second bend.

    Keep failed entries in the denominator. Discard links across deaths,
    long sampling gaps or warps. An exit says nothing about taking B.
    """
    entered = 0
    elapsed = []
    for rows in tracks.values():
        if not rows or rows[0][1] != 1:
            continue
        first = rows[0][2]
        prev = start = None
        for sec, team, life, p in rows:
            if sec > 90 or life != first or team != 1:
                break
            if prev is not None:
                before, q = prev
                if sec-before > .45 or math.dist(p, q) > 4:
                    break
                if start is None and q[2] > -213 >= p[2]:
                    if p[0] >= -159 or not 57 < p[1] < 61:
                        break
                    entered += 1
                    start = sec
                if start is not None and q[2] > -230 >= p[2]:
                    elapsed.append(sec-start)
                    break
            prev = sec, p
    return dict(entered=entered, through=len(elapsed),
                median_seconds=statistics.median(elapsed) if elapsed else None)


def compare(paths, width=30, start=0):
    if start < 0 or width < 1:
        raise ValueError('Use a nonnegative start and a positive window')
    runs, gaps = [], []
    for path in paths:
        file = path/'trace.csv' if path.is_dir() else path
        times, rows = trace(file)
        t = list(times.values())
        gaps.extend((a, b) for a, b in zip(t, t[1:]) if b-a > .45)
        runs.append((file.parent.name, t[0], t[-1], rows))
    end = math.floor(min(run[2] for run in runs))
    available = max(run[1] for run in runs)
    starts, skipped = [], []
    for s in range(start, end-width+1, width):
        missing = s < available or any(a < s+width and b > s for a, b in gaps)
        (skipped if missing else starts).append(s)
    if not starts:
        raise ValueError('No complete shared windows')
    results = []
    for name, _, duration, rows in runs:
        result = dict(name=name, seconds=duration)
        if duration >= 90 and available <= 1:
            result['c_spawn_first_90s'] = opening_bends(rows)
        for team, (home, _, _) in HOME.items():
            result[home] = coverage(rows, team, duration, starts, width)
        results.append(result)
    return dict(window_seconds=width, starts=starts, skipped=skipped, runs=results, limits=LIMITS)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('runs', nargs='+', type=Path)
    parser.add_argument('--window', type=int, default=30)
    parser.add_argument('--start', type=int, default=0)
    args = parser.parse_args()
    print(json.dumps(compare(args.runs, args.window, args.start), indent=2))
