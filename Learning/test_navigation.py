import tempfile
import unittest
from pathlib import Path
import numpy as np
from route_field import solve, stalls, corridor
from train_navigation import records,fit,evaluate,corner_mse


class Navigation(unittest.TestCase):
    def test_corner_validation_uses_only_third_predictor(self):
        header='.weights={0,0,0,0,0,0,0,0,0}\n'*2+'.weights={.5,0,0,0,0,0,0,0,0}'
        samples=np.array([[.5,1,0,0,0,0,0,0,0,0],[1,1,0,0,0,0,0,0,0,0]])
        self.assertAlmostEqual(corner_mse(header,samples),.125)
        for broken in ('',header.replace('.5','nan'),header.replace('.5,','')):
            with self.assertRaises(ValueError):
                corner_mse(broken,samples)
        with self.assertRaises(ValueError):
            corner_mse(header,samples[:0])

    def test_observed_blockage(self):
        repeated='path: bot 3 stuck at (2.1, -2.1)\n'
        self.assertEqual(stalls(repeated*20),[])
        self.assertEqual(stalls(repeated+repeated.replace('bot 3','bot 5')),[(2,-2,.5)])

    def test_alternate_passage(self):
        back={3:[(1,6,7,False),(2,9,11,False)],1:[(0,6,2,False)],2:[(0,4,1,False)]}
        x=np.arange(4)
        base=corridor(back,[3],4,x,x,np.array([True,False,False,False]))
        self.assertEqual(base[0][0][0],12)
        with self.assertRaises(ValueError):
            corridor({},[3],4,x,x,np.array([True,False,False,False]))

    def test_feedback_keeps_original_route_and_disconnected_nodes(self):
        # Two entrances, an isolated node, and multiple approaches whose
        # shortest path starts with the same crowded entrance.
        back={14:[(12,5,1,False),(13,9,7,False)],
              12:[(i,5,2,False) for i in range(12)],
              13:[(i,5,3,False) for i in range(12)]}
        x=np.array([0.]*12+[10.,-10.,0.,40.])
        fields=corridor(back,[14],16,x,np.zeros(16),np.arange(16)<12,[(10,0,1)])
        self.assertEqual(len(fields),2)
        safer,original=fields
        self.assertTrue(np.all(safer[1][:12]==3))
        self.assertTrue(np.all(original[1][:12]==2))
        for cost,step in fields:
            self.assertEqual((cost[15],step[15]),(65535,0))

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
