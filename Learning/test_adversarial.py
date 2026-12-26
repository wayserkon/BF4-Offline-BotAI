import unittest,json,tempfile
from pathlib import Path
from duel_report import report
from adversarial import discriminate,represent,update,np
from spatial import init,predict,K,N

class AdversarialTest(unittest.TestCase):
    def test_paired_report(self):
        pos=dict(n=3,distance=4,contact=.2,lost=.1,stalled=.1,flag=0)
        a=dict(policy='first',map='test',seconds=150,start='a',side=1,kills=10,opponent=4,
               player=pos,reference=pos)
        b=dict(a,start='b',side=2,kills=8,opponent=9)
        with tempfile.TemporaryDirectory() as tmp:
            d=Path(tmp)
            def pair(*games):
                (d/'result.json').write_text(json.dumps(dict(matches=games)))
                return report([d])
            self.assertEqual(pair(a,b)['kills'],[18,13])
            self.assertEqual(pair(a,b)['wins_by_kills'],1)
            for change in (dict(policy='other'),dict(start='a'),dict(map='other'),dict(side=1)):
                self.assertRaises(ValueError,pair,a,dict(b,**change))
            self.assertRaises(ValueError,pair,a)
    def test_transition_classifier(self):
        a=np.zeros((200,8),'f');b=a.copy();b[:,0]=12
        model,p,q=discriminate(a,b,9)
        self.assertGreater(q.mean(),p.mean()+.3)
        b[:,7]=1
        np.testing.assert_array_equal(represent(b),represent(np.column_stack((b[:,:7],-b[:,7]))))
        _,p1,q1=discriminate(a,b,10,model)
        self.assertGreater(q1.mean()-p1.mean(),q.mean()-p.mean())
    def test_policy_improves_sampled_reward(self):
        w=init()
        x=np.random.default_rng(85).uniform(-1,1,(512,K,N)).astype('f')
        info=np.zeros((512,5),'f')
        a=x[:,:,1].argmax(1)
        info[:,1]=a
        idx=np.arange(len(x))
        new,stats=update(w,x,info,np.ones(len(x),'f'))
        self.assertGreater(predict(x,new)[0][idx,a].mean(),predict(x,w)[0][idx,a].mean())
        self.assertLessEqual(stats['kl'],.014)
        self.assertGreater(stats['changed'],0)
if __name__=='__main__':unittest.main()
