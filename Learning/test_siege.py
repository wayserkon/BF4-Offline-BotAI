import tempfile
import unittest
from pathlib import Path

import numpy as np

if __package__:
    from .train_siege import samples, fit, predict, fronts
else:
    from train_siege import samples, fit, predict, fronts


class SiegeData(unittest.TestCase):
    def test_original_target_and_same_life(self):
        # Each flag snapshot appears on one row of the frame, independently
        # of the identity of the bot carrying that row in the trace.
        rows = ["sec,slot,life,team,x,y,z,hp,enemy,manual,medic,frame,flag,owner,fx,fy,fz"]
        for f in (60, 1860, 2220):
            for i in range(4):
                x = 15 if f == 2220 else 0
                life = 2 if i == 1 and x else 1
                flags = ["1,1,-40,0,0", "3,2,60,0,0", "4,2,0,0,90", "nan,nan,nan,nan,nan"]
                if x:
                    flags[1] = "3,1,60,0,0"
                rows.append(f"{f/60},{i},{life},1,{x},0,0,80,0,{int(i==3)},0,{f},{flags[i]}")
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / "trace.csv"
            path.write_text("\n".join(rows), encoding="utf8")
            advance, raid = samples(path)
        np.testing.assert_array_equal(advance[:, -1], [1, 0, 1])
        np.testing.assert_array_equal(raid[:, -1], [1, 0, 0, 0, 1, 0])
        self.assertEqual(raid.shape, (6, 13))
        self.assertTrue(np.isfinite(raid).all())

    def test_team_pressure_keeps_identity_and_origin(self):
        rows = ["frame,slot,life,team,x,y,z,hp,enemy,flag,owner,fx,fy,fz"]
        for f in (60, 780, 960, 1500):
            for i in range(4):
                life = 2 if i == 0 and f == 1500 else 1
                pos = 0 if f == 780 else 5 if f != 1500 else 20
                flags = ["1,1,-20,0,0", f"2,{1 if f == 1500 else 2},80,0,0",
                         "nan,nan,nan,nan,nan", "nan,nan,nan,nan,nan"]
                rows.append(f"{f},{i},{life},1,{pos},0,0,90,{i%2},{flags[i]}")
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder)/"trace.csv"
            path.write_text("\n".join(rows), encoding="utf8")
            team = fronts(path)
        np.testing.assert_allclose(team, [[1, 1, .5, 0, 75/160, .9, .5, .5, .25]])

    def test_model_orders_observable_successes(self):
        data = np.repeat([[1., 0., 0.], [1., 1., 1.]], 10, axis=0)
        y = predict(data[:, :-1], fit(data))
        self.assertLess(y[0], .5)
        self.assertGreater(y[-1], .5)
