"""Protect the focal reward from leakage, duplication and stale score samples."""
from horizon import np,delayed,events,extra,opportunities
from pathlib import Path
import tempfile
import unittest


class FocusTest(unittest.TestCase):
    def test_streak(self):
        def run(times,deaths):
            return list(events([(t,1,i,d) for i,(t,d) in enumerate(zip(times,deaths))]))
        self.assertEqual(run([10,1010,2010],[0,0,0])[-1][-1],2)
        self.assertEqual(run([10,1010,2010,3010],[0,0,1,1])[-1][-1],1)
        self.assertEqual(run([0,3100],[0,0]),[])
        hist=[(t*1000,1,int(t>=1)+int(t>=15)+int(t>=20)+int(t>=22),0) for t in range(23)]
        self.assertEqual(next(opportunities(hist))[2],3)
        hist[13]=(13000,1,1,1)
        self.assertEqual(next(opportunities(hist))[2],1)

    def test_overlap(self):
        with tempfile.TemporaryDirectory() as td:
            path=Path(td)/'scores'
            path.write_text(''.join(f'{t},{key},{side},{t//1000 if key==10 else 0},0\n'
                             for key,side in [(10,1),(11,1),(12,1),(13,2),(14,2)]
                             for t in (0,1000,2000)),encoding='ascii')
            # Same kill, two overlapping decisions. Include an opponent and
            # the designated shooter as negative controls.
            a=np.array([[1,0,1,1],[2,0,1,1],[1,2,3,2],[1,4,1,1]])
            rows=[(1,0,11,12),(2,0,11,12),(1,2,13,14),(1,4,10,12)]
            data=''.join(f'01:01:01 coopD {f} {i} 500 2200 {x} {y} 10 4 1 3 1 1 4 3 4\n'
                         for f,i,x,y in rows).encode()
            h,stats=delayed(data,a,path)
            self.assertEqual(stats[3],2)
            np.testing.assert_allclose(h[:,8],[.17,.17,0,0])
            self.assertEqual(h[:,9].sum(),0)

    def test_missing_and_lost(self):
        x=np.zeros((3,10))
        x[1,:8]=[1,1,1,1,1,4,4,3]
        x[2,:8]=[1,0,0,1,1,4,4,3]
        a,b,c=extra(x)
        self.assertEqual(a,0)
        self.assertGreater(b,0)
        self.assertLess(c,0)


if __name__=='__main__':unittest.main()
