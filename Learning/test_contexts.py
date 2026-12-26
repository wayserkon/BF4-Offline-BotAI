"""Regression tests for bot-only training inputs and movement constraints."""
import tempfile
import unittest
from contexts import Path, np, load, read, blocked_moves


class TrialTests(unittest.TestCase):
    def setUp(self):
        tmp=tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.folder=Path(tmp.name)
        self.summary=self.folder/'summary.csv'
        self.summary.write_text("map\n"+''.join(f'MP_{i}\n' for i in range(1,7)))
        for i in range(1,7):
            rows=np.zeros((41,8),dtype='<f4')
            rows[:,0]=i/10
            rows[1:,7]=-1.4
            rows.tofile(self.folder/f'{i}-MP_{i}.inputs')

    def test_split_only_duels(self):
        training,holdout=load(self.folder)
        for maps,order in [(training,[1,3,5]),(holdout,[2,4,6])]:
            self.assertEqual(len(maps),3)
            for x,i in zip(maps,order):
                self.assertEqual(x.shape,(40,8))
                self.assertTrue((x[:,0]==i/10).all())

    def test_no_map_in_both_splits(self):
        self.summary.write_text(self.summary.read_text().replace('MP_6','mp_1'))
        with self.assertRaises(ValueError):
            load(self.folder)

    def test_corruption(self):
        path=self.folder/'1-MP_1.inputs'
        good=read(path)
        with path.open('ab') as f:
            f.write(b'x')
        with self.assertRaises(ValueError):
            read(path)
        for value in (np.nan,np.inf,-2.1,-.9,1.1):
            good[0,7]=value
            good.tofile(path)
            with self.assertRaises(ValueError):
                read(path)

    def test_host_constraints(self):
        rows=np.zeros((7,8),dtype='<f4')
        rows[:,:2]=.1,.38
        rows[2,6]=1
        rows[4,0]=.09
        rows[5,1]=.37
        a=np.array([1,3,1,2,2,2,0])
        self.assertEqual(blocked_moves(rows,a).tolist(),[True,True,False,False,True,True,False])


if __name__=='__main__':
    unittest.main()
