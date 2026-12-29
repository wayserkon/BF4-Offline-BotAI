import tempfile
import unittest
from pathlib import Path

import numpy as np

if __package__:
    from .screen_risk import Walker, features, fit, forecast, outcome, split
else:
    from screen_risk import Walker, features, fit, forecast, outcome, split


class ScreenRisk(unittest.TestCase):
    def setUp(self):
        self.me = Walker(0, 1, 4, (0, 0, 0), 0, 85, False, True, 60)

    def test_only_current_friendly_observations(self):
        a = self.me
        near = a._replace(pos=(0, 0, 10))
        far = a._replace(pos=(0, 0, 20), hp=75, enemy=True)
        rear = a._replace(pos=(0, 0, -5), enemy=True)
        elsewhere = [a, near._replace(team=2), near._replace(pos=(0, 3, 10)),
                     far._replace(pos=(0, 0, 31))]
        self.assertIsNone(features(a, elsewhere))
        self.assertEqual(features(a, elsewhere+[near, far, rear]),
                         [1, .6, .85, 1, .4, .4, .5, .5, .5])

    def test_followup_requires_continuity(self):
        rows = [self.me._replace(sec=k*.25) for k in range(15)]
        self.assertEqual(outcome(rows, 0), 0)
        self.assertIsNone(outcome(rows[:-1], 0))
        last = rows[-1]._replace(enemy=True)
        self.assertEqual(outcome(rows[:-1]+[last], 0), 1)
        self.assertEqual(outcome(rows[:-1]+[last._replace(enemy=False, hp=81)], 0), 1)
        for changed in (last._replace(team=2), last._replace(life=5),
                        last._replace(sec=4), last._replace(pos=(5, 0, 0))):
            self.assertIsNone(outcome(rows[:-1]+[changed], 0))
        self.assertEqual(outcome(rows[:-1]+[last._replace(sec=3.55)], 0), 0)

    def test_holdout_disallows_copies(self):
        with tempfile.TemporaryDirectory() as root:
            a, b = Path(root)/'a', Path(root)/'b'
            for folder in (a, b):
                folder.mkdir()
                (folder/'trace.csv').write_bytes(b'same match')
            with self.assertRaises(ValueError):
                split([a], [a])
            with self.assertRaises(ValueError):
                split([a], [b])
            (b/'trace.csv').write_bytes(b'new match')
            self.assertEqual(split([a], [b]), ([a.resolve()], [b.resolve()]))

    def test_fit_uses_no_test_inputs(self):
        x = np.array([[1., 0, 0], [1., 1, 1]]*20)
        w = fit(x)
        self.assertTrue(np.isfinite(w).all())
        p = forecast(np.array([[1, 0], [1, .5], [1, 1]]), w)
        self.assertTrue(p[0] < .25 < p[1] < .75 < p[2])
        with self.assertRaises(ValueError):
            fit(x[::2])
