import tempfile
import unittest
from pathlib import Path
import numpy as np
from route_field import solve
from train_navigation import records,fit,evaluate


class Navigation(unittest.TestCase):
    def test_directed_stairs(self):
        edges={3:[(1,6,7,True),(2,9,11,True)],1:[(0,6,2,False)],2:[(0,4,1,False)]}
        cost,step=solve(edges,[3],4)
        self.assertEqual((cost[0],step[0]),(12,2))
        cost,step=solve(edges,[3],4,{2})
        self.assertEqual((cost[0],step[0]),(13,1))
        self.assertEqual(cost[1],65535)
        self.assertEqual(solve(edges,[0],4)[0][3],65535)

    def test_data(self):
        with tempfile.TemporaryDirectory() as t:
            file=Path(t)/'samples'
            file.write_text('test formation: sample 0 1 1 1 0 0 1 0 0 0 0\n'
                            'test corner: sample .2 1 0 0 0 0 0 0 0 0\n'
                            'test corner: sample nan 1 0 0 0 0 0 0 0 0\n')
            a,b,c=records([file])
            self.assertEqual(list(map(len,(a,b,c))),[1,0,1])
            self.assertFalse(evaluate(a))
            inv,w=fit(b)
            np.testing.assert_allclose(inv,.5*np.eye(9))
            self.assertEqual(np.linalg.norm(w),0)
            self.assertGreater(fit(c)[1][0],0)
