import math
from pathlib import Path
import tempfile
import unittest

if __package__:
    from .metro_screen import Zone, analyze, cohort, mf, telemetry
else:
    from metro_screen import Zone, analyze, cohort, mf, telemetry


def point(k, side=14):
    _, x, z = mf.HOME[2]
    dx, dz = mf.B[0]-x, mf.B[2]-z
    scale = side/math.hypot(dx, dz)
    return x+(.10+k*.01)*dx+scale*dz, mf.B[1], z+(.10+k*.01)*dz-scale*dx


def walk():
    return [(k/4, 2, 3, point(k)) for k in range(41)]


def screen(slot=1, start=180, end=320, k=15):
    return Zone(slot, 2, 100, start, end, point(k))


def lanes(rows, zones, runs=None, periods=((0, 10),)):
    frames = {t: 100+int(40*t) for t, *_ in rows}
    out = cohort({2: rows}, frames, 2, periods, zones, runs, True)
    return out['lanes']['positive']


class MetroScreen(unittest.TestCase):
    def test_pressure_slice_and_original_frames(self):
        with tempfile.TemporaryDirectory() as tmp:
            folder = Path(tmp)
            (folder/'trace.map').write_text('XP0_Metro_ConquestLarge0')
            csv = ['sec,frame,team,slot,life,x,y,z,end']
            for t, team, life, (x, y, z) in walk():
                csv.append(f'{t},{100+int(40*t)},{team},2,{life},{x},{y},{z},1')
            (folder/'trace.csv').write_text('\n'.join(csv))
            (folder/'log.begin').write_text('0')
            x, y, z = point(15)
            log = ['00:00:00 core: loaded generation',
                   '00:00:00 siege: wave team=2',
                   f'00:00:00 screen: zone b=1 team=2 frame=100 start=180 end=320 x={x} y={y} z={z}',
                   '00:00:00 field: counter b=1 kind=2 mask=64']
            for sec in range(10):
                log.append(f'00:00:0{sec} gaze: {100+40*sec} sample')
                if sec == 2:
                    log.append('00:00:02 screen: run b=2 team=2 friendly=1 frame=201 cloud=180')
                if sec == 6:
                    log.append('00:00:06 siege: end team=2')
            (folder/'live.log').write_text('\n'.join(log))
            result = analyze(folder, True)
            short = analyze(folder, True, limit=1)
            self.assertEqual(short['overall'], result['overall'])
            self.assertEqual(short['pressure']['A']['lives'], [])
            self.assertEqual(short['pressure']['A']['intervals'][0][1], 1)
            with self.assertRaises(ValueError):
                analyze(folder, limit=math.nan)
        self.assertNotIn('C', result['pressure'])
        self.assertEqual(result['overall']['A']['lanes']['positive']['run_then_ally_advanced'], 1)
        self.assertEqual(result['pressure']['A']['lanes']['positive']['run_then_ally_advanced'], 0)
        hit = result['pressure']['A']['lives'][0]['hits'][0]
        self.assertEqual((hit['thrower'], hit['cloud'], hit['run_frame']), (1, 180, 201))

    def test_old_logs_separate_commands_checks_and_spend(self):
        lines = ['field: release b=1 grenade=M18 command=1',
                 'field: release b=2 grenade=M18 command=1',
                 'field: release b=3 grenade=M18 command=1',
                 'field: release b=1 grenade=M34 command=1',
                 'field: counter b=2 kind=2 mask=0',
                 'field: counter b=1 kind=2 mask=64',
                 'field: counter b=2 kind=3 mask=64',
                 'screen: run b=2 team=2 friendly=1 inside=1']
        stats, zones, runs = telemetry(enumerate(lines))
        self.assertEqual([stats[k] for k in ('commands', 'checked', 'spent')], [3, 2, 1])
        self.assertIsNone(lanes(walk(), zones, runs)['ally'])
        lines.append('screen: zone b=2 team=2 frame=100 start=180 end=320 x=2 y=3 z=4')
        self.assertIsNone(telemetry(enumerate(lines))[1])
        lines[-1] = lines[-1].replace('b=2', 'b=1')
        _, zones, runs = telemetry(enumerate(lines))
        self.assertEqual(zones, [Zone(1, 2, 100, 180, 320, (2., 3., 4.))])
        self.assertIsNone(lanes(walk(), zones, runs)['run_then_ally'])

    def test_estimate_bounds_and_team(self):
        zone = Zone(1, 2, 105, 115, 130, (0, 0, 0))
        self.assertTrue(zone.contains(2, 115, (0, 2, 5.5)))
        self.assertTrue(zone.contains(2, 129, (0, 0, 0)))
        self.assertFalse(zone._replace(frame=120).contains(2, 118, (0, 0, 0)))
        for team, f, p in [(1, 120, (0, 0, 0)), (2, 114, (0, 0, 0)), (2, 130, (0, 0, 0)),
                           (2, 120, (0, 2.3, 0)), (2, 120, (5.7, 0, 0))]:
            self.assertFalse(zone.contains(team, f, p))

    def test_unique_life_and_run_before_teammate_zone(self):
        lines = ['screen: run b=2 team=2 friendly=1 frame=201 cloud=180',
                 'screen: run b=2 team=2 friendly=0 frame=201 cloud=180']
        _, _, runs = telemetry(enumerate(lines+[
            'screen: zone b=1 team=2 frame=100 start=180 end=320 x=1 y=2 z=3',
            'field: counter b=1 kind=2 mask=64']))
        self.assertEqual(runs, {(2, 180, 2): [201]})
        report = lanes(walk(), [screen(), screen(2, 200), screen(5, 110, 180, 4)], runs)
        for key in ('entered', 'advanced', 'same', 'own', 'ally', 'ally_before',
                    'ally_during', 'run_then_ally', 'run_then_ally_advanced'):
            self.assertEqual(report[key], 1, key)
        self.assertEqual(lanes(walk(), [screen(2)], runs)['ally'], 0)
        self.assertEqual(lanes(walk(), [screen(), screen(6)], runs)['run_then_ally'], 0)
        self.assertEqual(lanes(walk(), [screen()], {(2, 180, 2): [310]})['run_then_ally'], 0)

    def test_no_post_crossing_or_discontinuous_hits(self):
        path = walk()
        self.assertEqual(lanes(path, [screen(1, 390, 450, 32)])['ally'], 0)
        self.assertEqual(lanes(path, [screen(1, 100, 110, 0)])['ally'], 0)
        for rows, periods in [(path[:10]+path[12:], [(0, 10)]),
                              (path[:10]+[(t, team, 4, p) for t, team, _, p in path[10:]], [(0, 10)]),
                              (path, [(0, 2.25), (2.5, 10)]),
                              (path[:10]+[(2.5, 2, 3, point(10, 35))]+path[11:], [(0, 10)])]:
            report = lanes(rows, [screen()], {}, periods)
            self.assertEqual((report['entered'], report['advanced'], report['ally']), (1, 0, 0))


if __name__ == '__main__':
    unittest.main()
