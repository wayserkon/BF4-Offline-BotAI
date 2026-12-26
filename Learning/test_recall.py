import re
import tempfile
import unittest
from pathlib import Path
from recall import WINDOWS, np, scale, simulate, predict, timings

class RecallPolicyTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        text=(Path(__file__).resolve().parents[1]/'BotPolicy'/'recall_weights.h').read_text()
        w=np.array(re.findall(r'(-?\d\.\d+e[+-]\d+)f',text),'f')
        if len(w)!=265 or not np.isfinite(w).all():
            raise ValueError('Invalid frozen policy')
        cls.policy=(w[:216].reshape(9,24)*scale[:,None],w[216:240],w[240:264],w[264:])

    def test_responders_depend_on_the_situation(self):
        rows=[[0,1,0,14,30,0,1,.5,0],[0,1,5,14,30,0,1,.5,0],
              [1,3,0,14,30,0,1,.5,0],[1,3,0,1,30,0,1,.5,0],
              [1,3,0,0,30,0,1,.5,0],[0,1,0,14,30,0,1,.5,7]]
        quiet,busy,breach,short,none,crowd=predict(self.policy,np.array(rows,'f')/scale)
        self.assertEqual(busy,0)
        self.assertTrue(crowd<quiet<breach)
        self.assertLessEqual(short,1)
        self.assertEqual(none,0)

    def test_counterfactual_holdout(self):
        x,s=simulate(229,2000,WINDOWS)
        out=predict(self.policy,x)
        cap=np.rint(32*x[:,3])
        self.assertTrue(np.all((out>=0)&(out<=cap)))
        fixed=np.clip(np.where(x[:,0],3,2)-np.rint(x[:,2]*8),0,cap).astype(int)
        rows=np.arange(len(x))
        self.assertGreater(s[rows,out].mean(),s[rows,fixed].mean())

    def test_ignore_incomplete_log(self):
        with tempfile.TemporaryDirectory() as d:
            file=Path(d)/'orders.log'
            file.write_text('16:22:01 policy: point flag=1 team=2 state=taking\n')
            with self.assertRaises(ValueError):
                timings(file)

if __name__=='__main__':
    unittest.main()
