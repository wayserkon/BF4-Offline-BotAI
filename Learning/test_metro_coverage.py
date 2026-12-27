import math
from pathlib import Path
import tempfile
import unittest

if __package__:
    from .metro_coverage import coverage, compare, opening_bends
    from .metro_flanks import HOME, B, crossings
else:
    from metro_coverage import coverage, compare, opening_bends
    from metro_flanks import HOME, B, crossings


class OpeningTests(unittest.TestCase):
    def test_exit_needs_continuous_first_life(self):
        steps = [(i*.25, 1, 1, (-168, 59, -212-i)) for i in range(20)]
        warped = steps[:3]+[(.75, 1, 1, (-168, 59, -231))]
        died = steps[:9]+[(t, 1, 2, p) for t, _, _, p in steps[9:]]
        report = opening_bends({0: steps, 1: warped, 2: died, 3: steps[:7]+steps[9:]})
        self.assertEqual(report, dict(entered=4, through=1, median_seconds=4.25))


def walk(side, team=2, life=1, start=0, change=0, floor=0, climb=0, steps=40):
    """First cut at start+2s. Second cut at start+7s."""
    _, x0, z0 = HOME[team]
    dx, dz = B[0]-x0, B[2]-z0
    rows = []
    for i in range(steps):
        t = min(1, max(0, (i-8)/20))
        along = .30+i*.01
        across = (side+t*change)/math.hypot(dx, dz)
        pos = (x0+along*dx+across*dz, B[1]+floor+t*climb, z0+along*dz-across*dx)
        rows.append((start+i/4, team, life, pos))
    return rows


class MetroCoverage(unittest.TestCase):
    def test_zero_through_three_lanes_and_reversed_axis(self):
        for team in (1, 2):
            tracks = {0: walk(14, team, start=10),
                      1: walk(14, team, start=20), 2: walk(-14, team, start=20),
                      3: walk(-14, team, start=30), 4: walk(0, team, start=30),
                      5: walk(14, team, start=30), 6: walk(14, team, start=30)}
            result = coverage(tracks, team, 40, [0, 10, 20, 30], 10)
            self.assertEqual(result['first']['timeline'], ['---', '--R', 'L-R', 'LCR'])
            self.assertEqual(result['same']['windows_by_0_to_3_lanes'], [1, 1, 1, 1])
            self.assertEqual(result['same']['pct_by_0_to_3_lanes'], [25, 25, 25, 25])
            self.assertEqual(result['same']['two_or_more_pct'], 50)
            self.assertEqual(result['same']['active_pct'], dict(left=50, center=25, right=75))

    def test_one_life_one_crossing_even_across_windows(self):
        forward = walk(14)
        reverse = [(10+i/4, team, life, pos)
                   for i, (_, team, life, pos) in enumerate(reversed(forward))]
        rows = forward+reverse+walk(14, start=20)+walk(14, life=2, start=30)
        result = coverage({1: rows}, 2, 40, [0, 10, 20, 30], 10)
        self.assertEqual(result['second']['timeline'], ['--R', '---', '---', '--R'])

    def test_second_cut_can_change_lane_and_window(self):
        rows = {1: walk(14, start=3, change=-28)}
        old = crossings(rows, 2, [(0, 15)])
        result = coverage(rows, 2, 15, [0, 5, 10], 5)
        self.assertEqual(old['positive']['advance'], [1, 1])
        self.assertEqual(result['first']['timeline'], ['---', '--R', '---'])
        self.assertEqual(result['second']['timeline'], ['---', '---', 'L--'])
        self.assertEqual(result['same']['active_windows']['left'], 0)
        self.assertEqual(result['same']['active_windows']['right'], 0)
        self.assertEqual(crossings(rows, 2, [(0, 15)]), old)

    def test_interpolate_before_assigning_the_window(self):
        # The first cut lies halfway between samples at 4.75 and 5.05.
        rows = walk(-14, start=2.9)
        del rows[8]
        # Keep a sub-0.45s sample gap and the exact crossing at t=4.9.
        rows[7] = (4.75, *rows[7][1:])
        rows[8] = (5.05, *rows[8][1:])
        report = coverage({1: rows}, 2, 15, [0, 5, 10], 5)
        self.assertEqual(report['first']['timeline'], ['L--', '---', '---'])

    def test_altitudes_require_nearby_offsets(self):
        result = coverage({1: walk(14, climb=-4, steps=64), 2: walk(16, steps=64),
                           3: walk(14, start=20, steps=64), 4: walk(-14, start=20, climb=4, steps=64),
                           5: walk(40, steps=64)}, 2, 40, [0, 20], 20)
        self.assertEqual(result['height_near_B'], dict(rise_3m=1, fall_3m=1, other=2,
                                                       below=1, level=2, above=1, split_windows=[0]))

    def test_gap_death_and_teleport_break_the_chain(self):
        rows = walk(14)
        for broken in (rows[:14]+rows[16:], rows[:14]+walk(14, life=2)[14:],
                       rows[:14]+walk(14, floor=8)[14:]):
            result = coverage({1: broken}, 2, 10, [0], 10)
            self.assertEqual(result['first']['timeline'], ['--R'])
            self.assertEqual(result['second']['timeline'], ['---'])

    def test_shared_complete_windows_only(self):
        with tempfile.TemporaryDirectory() as tmp:
            paths = []
            for i, length in enumerate((15, 12)):
                folder = Path(tmp)/str(i)
                folder.mkdir()
                (folder/'trace.map').write_text('XP0_Metro_ConquestLarge0')
                (folder/'trace.csv').write_text('sec,frame,team,slot,life,x,y,z,end\n'+''.join(
                    f'{k/4},{15*k},2,0,1,0,0,0,1\n'
                    for k in range(length*4+1) if i or k not in (5, 6)))
                paths.append(folder)
            result = compare(paths, width=5)
            self.assertEqual(result['starts'], [5])
            self.assertEqual(result['skipped'], [0])
            with self.assertRaises(ValueError):
                compare(paths, width=5, start=10)


if __name__ == '__main__':
    unittest.main()
