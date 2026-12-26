import contextlib
import io
import unittest
import numpy as np
from train_command import samples, fit, evaluate


class ProgressTests(unittest.TestCase):
    def test_censor_and_deduplicate(self):
        order=" strategy: side=1 squad=2 flag=1 owned=1 enemy=2 foot=3 seen=1 vehicles=0 spotted=0"
        rows=samples(["23:59:50"+order,"23:59:51"+order,
                      "00:00:01 policy: point flag=1 team=2 state=owned",
                      "00:00:03 policy: point flag=1 team=1 state=taking",
                      "00:00:10"+order, "00:00:16 end"])
        self.assertEqual(rows.shape,(1,9))
        self.assertAlmostEqual(rows[0,-1],.55)
        self.assertAlmostEqual(rows[0,5],.25)
        self.assertEqual(rows[0,6],0)

    def test_no_holdout_leak(self):
        x=np.zeros((55,9))
        x[:,0]=1
        x[::2,1]=x[::2,-1]=1
        y=x.copy()
        y[:,1]=1-x[:,1]
        with contextlib.redirect_stdout(io.StringIO()):
            w=evaluate([x,x,x,x],holdout=2)
            np.testing.assert_allclose(w,fit(np.vstack([x,x])))
            with self.assertRaises(ValueError):
                evaluate([x,x,x,y],holdout=2)
            with self.assertRaises(ValueError):
                evaluate([x,x,x],holdout=0)

    def test_reject_combined_rounds(self):
        with self.assertRaises(ValueError):
            samples(["00:00:00 loader started (", "00:05:00 loader started ("])
