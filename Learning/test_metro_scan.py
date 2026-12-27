import csv
import math
from pathlib import Path
import tempfile
import unittest

if __package__:
    from .metro_scan import scan
else:
    from metro_scan import scan


def route(speed=6, yaw=0, count=25):
    return [dict(sec=i/4, frame=15*i, slot=2, life=1, team=2, x=0, y=1, z=speed*i/4,
                 yaw=yaw, hp=100, tx=0, tz=100, sx=0, sz=speed*i/4+3, mode=3, decision=9,
                 enemy=0, manual=0, cover=0, hold=0, pursuit=0, give=0, place=0, sprint=1,
                 end=1) for i in range(count)]


class TravelTest(unittest.TestCase):
    def read(self, rows):
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder)/'trace.csv'
            path.with_suffix('.map').write_text('XP0_Metro_ConquestLarge0')
            with path.open('w', newline='') as stream:
                writer = csv.DictWriter(stream, fieldnames=rows[0].keys())
                writer.writeheader()
                writer.writerows(rows)
            return scan(path)['both']

    def test_sprint_input_not_motion(self):
        waits = self.read(route(0))
        self.assertEqual(waits['sprint_input_pct'], 100)
        self.assertEqual(waits['pause_2s_pct'], 100)
        self.assertIsNone(waits['back_pct'])
        self.assertEqual(self.read(route(3))['slow_pct'], 100)
        self.assertEqual(self.read(route())['run_pct'], 100)

    def test_straight_run_and_turn_seam(self):
        rows = route()
        for i, row in enumerate(rows):
            row['yaw'] = -.01 if i % 2 == 0 else -math.tau+.01
        self.assertEqual(self.read(rows)['back_pct'], 0)
        self.assertEqual(self.read(route(yaw=math.pi/6))['off_axis_pct'], 100)
        backwards = self.read(route(yaw=math.pi))
        self.assertEqual(backwards['back_pct'], 100)
        self.assertEqual(backwards['back_to_steer_pct'], 100)
        self.assertEqual(backwards['spin_pct'], 0)

    def test_sweep_distinct_from_holding_an_offset(self):
        rows = route(yaw=.35)
        self.assertEqual(self.read(rows)['sweep_pct'], 0)
        for i, row in enumerate(rows):
            row['yaw'] = .35*math.sin(i*math.pi/2)
        self.assertEqual(self.read(rows)['sweep_pct'], 100)

    def test_loop_and_stairs(self):
        rows = route(0)
        for i, row in enumerate(rows):
            angle = i*math.tau/16
            row.update(x=math.sin(angle), z=math.cos(angle), yaw=angle % math.tau)
        result = self.read(rows)
        self.assertEqual(result['spin_pct'], 100)
        self.assertEqual(result['return_pct'], 100)
        for i, row in enumerate(rows):
            row['y'] = i/4
        self.assertEqual(self.read(rows)['return_pct'], 0)

    def test_exclude_combat_orders_damage_and_arrival(self):
        for key in ('enemy', 'manual', 'hold', 'cover', 'give', 'place', 'pursuit'):
            self.assertEqual(self.read([dict(r, **{key: 1}) for r in route()])['travel_s'], 0)
        rows = route()
        rows[8]['enemy'] = 1
        rows[16]['hp'] = 80
        self.assertEqual(self.read(rows)['travel_s'], 2.5)
        self.assertEqual(self.read([dict(r, tz=r['z']+2) for r in route()])['travel_s'], 0)

    def test_life_gap_team_teleport_and_partial_frame(self):
        for change in (dict(team=1), dict(life=2), dict(x=30)):
            rows = route()
            for row in rows[12:]:
                row.update(change)
            self.assertEqual(self.read(rows)['window_s'], 0)
        self.assertEqual(self.read(route()[:10]+route()[13:])['window_s'], 0)
        rows = route()
        rows[-1]['end'] = 0
        with self.assertRaises(ValueError):
            self.read(rows)


if __name__ == '__main__':
    unittest.main()
