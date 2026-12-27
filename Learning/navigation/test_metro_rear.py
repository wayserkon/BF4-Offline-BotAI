"""Synthetic 4 Hz Metro snapshots, no server required."""
import json
from pathlib import Path
import tempfile
import unittest

if __package__:
    from .metro_rear import analyze
else:
    from metro_rear import analyze


class MetroRearTests(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.path = Path(folder.name)/'trace.csv'
        self.tag = self.path.with_suffix('.map')
        self.tag.write_text('XP0_Metro_ConquestLarge0', encoding='utf8')

    def write(self, rows):
        self.path.write_text('sec,slot,life,team,x,y,z,tz,decision,end\n'+''.join(rows),
                             encoding='utf8')
        return analyze(self.path)

    def test_overlapping_orders_and_directions(self):
        def rows():
            for i in range(345):
                yield f'{i/4},0,1,1,-180,60,-220,-400,10,0\n'
                yield f'{i/4},1,1,2,-195,64,-530,-530,11,1\n'
        result = self.write(rows())
        c, a = result['C'], result['A']
        # At 86s the last full 10s window is centered at 81s.
        self.assertEqual((c['low'], c['escort'], c['far']), (5, 5, 5))
        self.assertEqual((a['low'], a['intercept'], a['far']), (5, 5, 0))
        self.assertEqual(c['examples'], [dict(slot=0, t=75.5, gain=0, windows=5)])
        self.assertIsNone(a['first'])

    def test_progress_spawn_and_gap(self):
        def rows():
            for i in range(345):
                yield f'{i/4},0,1,1,-180,60,{-200-i/8},-400,9,0\n'
                if i != 260:
                    yield f'{i/4},1,1,1,-180,60,-230,-400,9,0\n'
                yield f'{i/4},2,{1+int(i>=180)},1,-180,60,-220,-400,9,1\n'
        c = self.write(rows())['C']
        # Exactly 5 m along -Z per 10s counts as progress. The other
        # two lives have under 50s of continuous observations after reset.
        self.assertEqual((c['eligible'], c['rear'], c['low']), (5, 5, 0))

    def test_first_visit_distinct_slots_and_floor(self):
        a = self.write(['1,7,1,2,-196,59,-401,-400,9,1\n',
                        '2,7,1,2,-196,64,-401,-400,9,1\n',
                        '90,7,2,2,-195,64,-400,-400,9,1\n',
                        '101,9,1,2,-197,64,-400,-400,9,1\n'])['A']
        self.assertEqual((a['first'], a['slots'], a['visits'], a['by100']), (2, 2, 2, 1))
        self.assertEqual(json.loads(json.dumps(a, allow_nan=False)), a)

    def test_incomplete_or_wrong_map(self):
        with self.assertRaisesRegex(ValueError, 'Incomplete'):
            self.write(['1,7,1,2,-196,64,-401,-400,9,0\n'])
        self.tag.write_text('MP_Prison_ConquestLarge0', encoding='utf8')
        with self.assertRaisesRegex(ValueError, 'Metro'):
            analyze(self.path)
