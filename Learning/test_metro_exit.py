import math
from pathlib import Path
import tempfile
import unittest

if __package__:
    from .metro_exit import GATES, attempts, analyze, summarize, edge_dwell
else:
    from metro_exit import GATES, attempts, analyze, summarize, edge_dwell


def walk(points, life=1, start=0, team=2):
    return [(start+k*.25, team, life, p) for k, p in enumerate(points)]


def stairs(n=5):
    return walk([(-192, 64, -543), (-195, 64, -543), (-198, 64, -542),
                 (-198, 64, -539), (-198, 64, -536)][:n])


def report(rows, name='stairs', start=0, tz=-401, end=None):
    targets = {(3, sec): tz for sec, *_ in rows}
    if end is None:
        end = rows[-1][0]
    return summarize(list(attempts({3: rows}, targets, GATES[name], end, start)), True)


class ExitTests(unittest.TestCase):
    def test_elapsed_only_to_gate_and_continuous_B(self):
        run = [(-198, 64, z) for z in range(-533, -422, 3)]
        rows = stairs()+walk(run, start=1.25)
        r = report(rows)
        self.assertEqual((r['entered'], r['through'], r['median_seconds']), (1, 1, 1))
        self.assertEqual((r['first'], r['second'], r['B']), (1, 1, 1))
        self.assertEqual(r['observed_10s_or_more'], 0)
        # A new life near B may not complete the old life.
        old = report(rows[:-6]+walk(run[-6:], life=2, start=rows[-6][0]))
        self.assertEqual((old['through'], old['second'], old['B']), (1, 1, 0))
        lower = [(-198, max(60, 64-k), z) for k, (_, _, z) in enumerate(run)]
        self.assertEqual(report(stairs()+walk(lower, start=1.25))['B'], 0)

    def test_first_entry_only_even_if_the_first_crossing_was_interrupted(self):
        rows = stairs(2)+walk([(-192, 64, -543)]*40, start=.5)
        rows += [(t+10.5, team, life, p) for t, team, life, p in stairs()]
        r = report(rows)
        self.assertEqual((r['entered'], r['through_10s_or_more']), (1, 1))
        self.assertEqual(report(rows, start=.5)['entered'], 0)
        r = report(rows[:2]+rows[42:])
        self.assertEqual((r['entered'], r['interrupted'], r['through']), (1, 1, 0))
        self.assertIsNone(r['median_seconds'])

    def test_discontinuities_and_end_of_recording(self):
        for ending in (walk([(-198, 64, -535)], start=1, life=2),
                       walk([(-198, 64, -535)], start=1, team=1),
                       walk([(-198, 64, -535)], start=1.25),
                       walk([(-198, 64, -532)], start=1)):
            r = report(stairs(4)+ending)
            self.assertEqual((r['through'], r['interrupted'], r['trace_end']), (0, 1, 0))
        r = report(stairs(4))
        self.assertEqual((r['through'], r['trace_end']), (0, 1))
        self.assertEqual(report(stairs(4), end=12)['interrupted'], 1)

    def test_wrong_floor_direction_or_exit(self):
        for tz in (-550, -537, math.nan):
            self.assertEqual(report(stairs(), tz=tz)['entered'], 0)
        self.assertEqual(report(walk([(-191, 59, -543)]))['entered'], 0)
        self.assertEqual(report(walk([(-191, 64, -543)], team=1))['entered'], 0)
        r = report(stairs(4)+walk([(-198, 62, -536)], start=1))
        self.assertEqual((r['through'], r['other_exit']), (0, 1))

    def test_distinct_side_routes_and_rear_drop(self):
        rows = walk([(-205, 63, -543), (-202, 64, -543), (-200, 64, -541),
                     (-200, 64, -538), (-200, 64, -536)])
        self.assertEqual(report(rows, 'stairs_west')['through'], 1)
        self.assertEqual(report(rows, 'stairs')['entered'], 0)
        for gate, x in [('west', -245), ('east', -147)]:
            rows = walk([(x, 64, z) for z in range(-530, -510, 2)])
            self.assertEqual(report(rows, gate)['through'], 1)
            self.assertEqual(report(rows, 'stairs')['entered'], 0)
        rows = walk([(-230, 62.1, -581), (-230, 63, -579), (-230, 60, -577),
                     (-230, 60, -574), (-230, 60, -572)])
        self.assertEqual(report(rows, 'rear_lip')['through'], 1)

    def test_west_edge_counts_only_adjacent_observations(self):
        rows = walk([(-242, 64.43, -520.23)]*11)
        rows.extend(walk([(-244, 64.43, -520.23)]*3, start=2.75, life=2))
        rows.extend(walk([(-244, 64.43, -520.23)]*3, start=6, life=2))
        self.assertEqual(edge_dwell({1: rows}, .5, 'west_edge'),
                         dict(soldier_seconds=3, longest_seconds=2, lives_2s=1))

    def test_separate_upper_barriers(self):
        rows = {1: walk([(-230, 64.31, -504.07)]*13),
                2: walk([(-199, 65.03, -520.9)]*5),
                3: walk([(-199, 60.1, -520.9)]*9),
                4: walk([(-230, 64.31, -504.07)]*9, team=1)}
        self.assertEqual(edge_dwell(rows, 0, 'west_inner')['soldier_seconds'], 3)
        self.assertEqual(edge_dwell(rows, 0, 'center_edge')['soldier_seconds'], 1)

    def test_reject_partial_frame_or_different_map(self):
        with tempfile.TemporaryDirectory() as tmp:
            folder = Path(tmp)
            data = 'sec,frame,team,slot,life,x,y,z,tz,end\n'+''.join(
                f'{t},{n},2,3,1,{x},{y},{z},-400,1\n'
                for n, (t, _, _, (x, y, z)) in enumerate(stairs()))
            file = folder/'trace.csv'
            file.write_text(data)
            file.with_suffix('.map').write_text('XP0_Metro_ConquestLarge0')
            self.assertEqual(analyze(folder)['stairs']['through'], 1)
            file.write_text(data[:-2]+'0\n')
            with self.assertRaises(ValueError):
                analyze(file)
            file.write_text(data)
            file.with_suffix('.map').write_text('XP0_Metro_RushLarge0')
            with self.assertRaises(ValueError):
                analyze(folder)


if __name__ == '__main__':
    unittest.main()
