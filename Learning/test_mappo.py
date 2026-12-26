"""Small deterministic fixtures; never load the game."""
import unittest
from mappo import np,batch,joint,advantage,rewards,logits,softmax,policy_update
from rollouts import parse


def make():
    a=np.zeros((6,27))
    a[:,:4]=[[1,0,1,1],[3,1,0,1],[9,3,4,2],[25,0,1,1],[27,1,0,1],[49,0,2,1]]
    a[:,7:10]=[.5,.25,.25]
    a[:,10:26]=.5
    a[:,26]=90
    return a,np.zeros((6,9))


class TestPairs(unittest.TestCase):
    def test_join(self):
        a,r=make()
        b=batch(a,r)
        self.assertEqual(list(b.successor),[3,4,-1,-1,-1,-1])
        self.assertEqual(b.paired,3)
        self.assertEqual(b.state[0,18],0)
        self.assertEqual(b.state[1,18],1)
        self.assertAlmostEqual(b.weight[2],.5)
        both=joint([b,b])
        self.assertEqual(list(both.successor[5:8]),[-1,9,10])
        self.assertAlmostEqual(both.weight.sum(),1)
        r[0,8]=1
        self.assertEqual(batch(a,r).successor[0],-1)

    def test_credit(self):
        a,r=make()
        r[:,2]=5
        r[:,0]=1
        s=rewards(a,r)
        r[:,1]=1
        self.assertTrue(np.all(rewards(a,r)>s))
        r[:,8]=1
        self.assertTrue(np.all(rewards(a,r)<s))
        z=advantage(np.array([0,1.,2.]),np.array([2,-1,-1]),np.zeros(3),.5,.8)
        np.testing.assert_allclose(z,[.8,1,2])

    def test_filter(self):
        a,r=make()
        block=b'11:12:13 coopA '+b' '.join(str(v).encode() for v in [1,0,*a[0,2:]])+b'\n'
        block+=b'11:12:14 coopR 1 0 0 0 4 0 0 1 0 0 0\n'
        self.assertEqual(len(parse(block)[0]),1)
        for bad in [block+block,block.replace(b'coopA',b'coopV'),block.replace(b' 4 ',b' nan ')]:
            with self.assertRaises(ValueError):parse(bad)
        a[0,4]=1
        with self.assertRaises(ValueError):batch(a,r)

    def test_mask_and_policy_version(self):
        a,r=make()
        a[:,4:7]=1
        a[:,7:10]=[0,.5,.5]
        b=batch(a,r)
        self.assertTrue((softmax(logits(a,np.zeros((17,3))))[:,0]==0).all())
        with self.assertRaises(ValueError):policy_update(b,np.eye(17,3))


if __name__=='__main__':unittest.main()
