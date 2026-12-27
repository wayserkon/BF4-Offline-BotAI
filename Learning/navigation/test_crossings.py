"""Synthetic entries and directed crossings. No assets or game required."""
import json
from pathlib import Path
import tempfile
import unittest

if __package__:
    from .crossings import Gate, analyze
else:
    from crossings import Gate, analyze


HEADER = ('sec,count,slot,life,team,x,y,z,yaw,hp,wx,wy,wz,sx,sz,'
          'planx,planz,bendx,bendz,vault,decision,end\n')


def row(t, z=0, x=0, y=1, life=1, team=1, route=2, vault=0, end=1):
    return (f'{t},1,0,{life},{team},{x},{y},{z},0,100,0,{route},1,0,1,'
            f'0,1,nan,nan,{vault},10,{end}\n')


class CrossingTests(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.csv = Path(folder.name)/'trace.csv'
        self.gate = Gate((0, 1, 0), (0, 2, 1), horizon=1.25)

    def measure(self, rows, gate=None):
        self.csv.write_text(HEADER+rows, encoding='ascii')
        out = analyze(self.csv, gate or self.gate, fields=('vault', 'decision', 'jump'))
        json.dumps(out, allow_nan=False)
        return out

    def test_crossing_and_steering_are_distinct(self):
        out = self.measure(row(0) + row(.25, route=1, vault=1) + row(.5, 2, y=2, vault=1)
                           + row(.75, 3.1) + row(1, 3.4))
        self.assertEqual((out['visits'], out['crossed'], out['advanced']), (1, 1, 1))
        event = out['events'][0]
        self.assertEqual((event['dwell'], event['crossed'], event['advanced']), (.25, .375, 1))
        self.assertEqual(event['route']['matches'], 1)
        self.assertEqual(event['steer']['matches'], 2)
        self.assertEqual(event['plan']['longest'], .25)
        self.assertEqual(event['bend']['known'], 0)
        self.assertEqual(event['fields']['vault']['dwell']['changes'], 1)
        self.assertEqual(event['fields']['vault']['after']['nonzero'], 1)
        self.assertIsNone(event['fields']['jump']['dwell'])
        self.assertEqual(out['missing_fields'], ['jump'])

    def test_reentry_starts_new_visit(self):
        out = self.measure(row(0)+row(.25)+row(.5, -.6)+row(.75)+row(1)
                           +row(1.25, 1.5)+row(1.5, 3)+row(1.75, 4))
        self.assertEqual([e['outcome'] for e in out['events']], ['retry','advanced'])
        self.assertEqual(out['crossed'], 1)

    def test_spike_is_not_sustained(self):
        out = self.measure(row(0)+row(.25)+row(.5, 1.5)+row(.75, 3.5)+row(1, 2)+row(1.25, 1)+row(1.5, .8))
        self.assertEqual(out['events'][0]['outcome'], 'crossed_only')

    def test_wrong_floor_or_adjacent_gate(self):
        self.assertEqual(self.measure(row(0,y=4)+row(.25,y=4))['visits'], 0)
        for x, y in [(0,4), (3,1)]:
            out = self.measure(row(0)+row(.25)+row(.5, 0, x, y)+row(.75, 2, x, y)
                               +row(1, 3, x, y)+row(1.25, 4, x, y)+row(1.5, 5, x, y))
            self.assertEqual(out['crossed'], 0)
            self.assertEqual(out['events'][0]['outcome'], 'missed')

    def test_return_and_detour_do_not_advance(self):
        out = self.measure(row(0)+row(.25)+row(.5, 1.5)+row(.75, .5, 3)+row(1, 1.5, 3)
                           +row(1.25, 3.1, 3)+row(1.5, 4.1, 3))
        self.assertEqual(out['events'][0]['outcome'], 'crossed_only')

    def test_interrupted_tracks(self):
        for end in [row(.5, 2, team=2), row(.5, 2, life=2), row(.75, 2), row(.5, 7)]:
            out = self.measure(row(0)+row(.25)+end)
            self.assertEqual((out['incomplete'], out['crossed']), (1, 0))
        self.assertEqual(self.measure(row(0)+row(.25, 2))['visits'], 0)

    def test_invalid_input(self):
        with self.assertRaises(ValueError):
            self.measure(row(0)+row(.25,end=0))
        with self.assertRaises(ValueError):
            self.measure(row(0)+row(.25), Gate((0,1,0), (0,2,1), (0,-1)))
        with self.assertRaises(ValueError):
            self.measure(row(0)+row(.25), Gate((0,1,0), (0,2,1), radius=0))


if __name__ == '__main__':
    unittest.main()
