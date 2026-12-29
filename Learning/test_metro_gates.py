import tempfile
from pathlib import Path
import unittest

if __package__:
    from .metro_gates import crossings, fit, export
else:
    from metro_gates import crossings, fit, export


class GateTests(unittest.TestCase):
    def test_passage_requires_continuous_life_and_far_side(self):
        rows = [(i*.25, 2, 1, (-197., 64.6, z)) for i,z in
                enumerate([-435, -434, -433, -431.5, -434.5, -433, -431.2])]
        state = {s: (-400., False) for s, *_ in rows}
        self.assertEqual(list(crossings(rows, state)), [-197])
        self.assertFalse(list(crossings(rows[:3], state)))
        self.assertFalse(list(crossings(rows[:2]+rows[3:4], state)))
        self.assertFalse(list(crossings(rows[:3]+[(.75, 2, 2, rows[3][3])], state)))
        for item in ((-500., False), (-400., True), (float('nan'), False)):
            self.assertFalse(list(crossings(rows[:4], {**state, .5: item})))

    def test_fit_requires_independent_rounds_and_compact_clusters(self):
        self.assertFalse(fit([[-197.]*50]))
        self.assertFalse(fit([[-198., -197.5, -197., -196.5]]*6))
        gates = fit([[-197., -197.1, -196.9, -190., -190.1, -190.1]]*4)
        self.assertEqual([g['x'] for g in gates], [-197., -190.1])
        with tempfile.TemporaryDirectory() as tmp:
            out = Path(tmp)/'gates.h'
            export(gates, out)
            self.assertIn('-197.000f, -190.100f', out.read_text())
            with self.assertRaises(ValueError):
                export([], out)
