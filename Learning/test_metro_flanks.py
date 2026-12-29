import math
from pathlib import Path
import tempfile
import unittest

if __package__:
    from .metro_flanks import B, HOME, alignment, approach, crossings, entrance, events, segment, trace
    from .metro_scan import Sample
else:
    from metro_flanks import B, HOME, alignment, approach, crossings, entrance, events, segment, trace
    from metro_scan import Sample


def walk(team=2, side=14, life=1, start=0, height=0):
    _, x, z = HOME[team]
    dx, dz = B[0]-x, B[2]-z
    lateral = side / math.hypot(dx, dz)
    return [(start+.25*k, team, life, (x+(.30+k*.01)*dx+lateral*dz, B[1]+height,
                                      z+(.30+k*.01)*dz-lateral*dx)) for k in range(55)]


class MetroFlanks(unittest.TestCase):
    def test_approach_separates_contact_pauses_and_completed_crossings(self):
        _, x, z = HOME[2]
        def sample(k, fraction, enemy=False):
            pos = (x+fraction*(B[0]-x), B[1], z+fraction*(B[2]-z))
            return Sample(k, k/4, 2, 1, pos, 0, 60 if enemy else 100, (0, 1), True, enemy, True)
        rows = {1: [sample(i, .18+i*.01, i==4) for i in range(24)],
                2: [sample(i, .18 if i==0 else .20, i==3) for i in range(16)],
                3: [sample(0, .18), sample(1, .20), sample(4, .20, True)],
                4: [sample(0, .18), sample(1, .20), sample(2, .20, True)._replace(life=2)]}
        data = {slot: [(s.sec, s.team, s.life, s.pos) for s in path] for slot, path in rows.items()}
        result = approach(data, rows, 2, [(0, 6)])['center']
        self.assertEqual(result, dict(entered=4, advanced=1, same=1, lock=1, loss=1,
                                      quiet_pause=1, at_end=0))
        result = approach(data, rows, 2, [(0, .5), (.75, 6)])['center']
        self.assertEqual(result, dict(entered=4, advanced=0, same=0, lock=0, loss=0,
                                      quiet_pause=0, at_end=4))

    def test_wall_clock_excludes_respawn_and_wrong_layer(self):
        rows = [(k/4, 2, 1 if k < 41 else 2, (-168, 64 if k < 50 else 59, -515))
                for k in range(100)]
        self.assertEqual(entrance({3: rows}, [(0, 30)]),
                         dict(soldier_seconds=12., longest_seconds=10., lives_10s=1))

    def test_reversed_axis_and_repeated_lives(self):
        rows = walk(1, -14) + walk(1, -14, 2, 14)
        result = crossings({4: rows}, 1, [(0, 40)])
        self.assertEqual(result['negative']['same_B'], [2, 1])
        self.assertEqual(result['positive']['first'], [0, 0])
        self.assertEqual(crossings({4: walk()}, 2, [(0, 15)])['positive']['B'], [1, 1])

    def test_never_join_lives_gaps_or_teleports(self):
        rows = walk()
        for track in (rows[:19]+walk(life=2)[19:], rows[:19]+rows[21:],
                      rows[:19]+walk(side=2)[19:], rows[:19]+walk(team=1)[19:]):
            result = crossings({1: track}, 2, [(0, 15)])['positive']
            self.assertEqual(result['first'], [1, 1])
            self.assertEqual(result['advance'], [0, 0])
        self.assertEqual(crossings({1: walk(height=3)}, 2, [(0, 15)])['positive']['B'], [0, 0])

    def test_pressure_requires_all_stages_inside_one_interval(self):
        rows = {1: walk()}
        self.assertEqual(crossings(rows, 2, [(3, 15)])['positive']['first'], [0, 0])
        self.assertEqual(crossings(rows, 2, [(0, 5), (5, 15)])['positive']['advance'], [0, 0])

    def test_ammo_counts_distinguish_inputs_entities_and_gains(self):
        lines = [(1, 'field: offer b=1 recipient=-1 kind=1'),
                 (1, 'field: offer b=1 recipient=-1 kind=2'),
                 (3, 'packs: example /U_PortableAmmopack, team 2'),
                 (3, 'supply: nearby kind=1 team=2 age=105 distance=2.5'),
                 (4, 'field: pickup b=2 kind=1'),
                 (5, 'field: gain b=2 kind=1 entry=0'),
                 (6, 'field: gain b=3 kind=1 entry=2'),
                 (7, 'field: gain b=4 kind=2 entry=0')]
        self.assertEqual(events(lines, .5, 10)[3], dict(offer=1, U_PortableAmmopack=1,
                         nearby=1, pickup=1, gain=2, primary_gain=1))

    def test_repeated_wave_does_not_restart_cap(self):
        lane = 'lanes: choice=2 b=1 team=2 assigned=1 wing=1'
        lines = [(1, 'siege: wave team=2'), (2, lane), (3, 'siege: wave team=2'),
                 (4, lane), (6, 'siege: end team=2'), (7, 'pitch: track fire=1 actual=-.2 dy=-4'),
                 (8, 'packs: ammo /U_Ammobag, team 2'), (9, 'siege: wave team=2'), (10, lane)]
        periods, lanes, pitch, supplies = events(lines, .5, 10, 2)
        self.assertEqual(periods[2], [(1, 3)])
        self.assertEqual(lanes['A_pressure']['positive_selected'], 1)
        self.assertEqual(lanes['A_all']['positive_selected'], 3)
        self.assertEqual(lanes['A_all']['positive_slots'], 1)
        self.assertEqual(events(lines, .5, 10)[0][2], [(1, 6), (9, 10)])
        self.assertEqual(pitch['down_height_gap'], 1)
        self.assertEqual(supplies['U_Ammobag'], 1)

    def test_offset_midnight_irregular_frames_and_incomplete_trace(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            header = b'outside this run\n'
            (root/'log.begin').write_text(str(len(header)))
            (root/'live.log').write_bytes(header + b'23:59:58 core: loaded generation\n'
                                          b'23:59:58 gaze: 1 x\n23:59:59 gaze: 6 x\n'
                                          b'00:00:00 gaze: 11 x\n00:00:01 gaze: 15 x\n'
                                          b'00:00:02 gaze: 19 x\n')
            self.assertEqual(alignment({1: 0, 11: 2, 19: 4}, segment(root, None)), (86398.5, 5))
            (root/'trace.map').write_text('XP0_Metro_ConquestLarge0')
            (root/'trace.csv').write_text('sec,frame,team,slot,life,x,y,z,end\n'
                                          '0,1,1,1,1,0,0,0,1\n1,2,1,1,1,0,0,0,0\n')
            with self.assertRaises(ValueError):
                trace(root/'trace.csv')


if __name__ == '__main__':
    unittest.main()
