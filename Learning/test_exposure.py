"""Check the shipped float weights independently from the optimizer."""
import re
import unittest
from train_exposure import ROOT, episodes, np


class Exposure(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        header=(ROOT/'exposure_weights.h').read_text(encoding='ascii')
        cls.w=[np.fromstring(s.replace('f',''),dtype='f',sep=',').reshape(shape)
               for s,shape in zip(re.findall(r'=\{([^}]+)\}',header),
                                  [(12,24),(24,),(24,10),(10,)])]

    def values(self,x):
        a,b,c,d=self.w
        return np.tanh(x@a+b)@c+d

    def test_separate_holdout(self):
        x,y=episodes(81231,8192)
        scores=self.values(x)
        for sl in (slice(0,4),slice(4,6),slice(6,10)):
            best=scores[:,sl].argmax(1)
            counts=np.bincount(best,minlength=y[:,sl].shape[1])
            self.assertGreater(counts.min(),30)
            self.assertGreater(y[:,sl][np.arange(len(y)),best].mean(),
                               y[:,sl].mean(0).max())

    def test_cues_change_preferences(self):
        x,_=episodes(830,2048)
        x[:,1]=.04
        quiet=self.values(x)
        x[:,1]=1
        hot=self.values(x)
        self.assertGreater((hot[:,3]-hot[:,2]).mean(),(quiet[:,3]-quiet[:,2]).mean())
        x[:,9]=0
        fresh=self.values(x)
        x[:,9]=1
        stale=self.values(x)
        self.assertLess((stale[:,0]-stale[:,1]).mean(),(fresh[:,0]-fresh[:,1]).mean())
        x[:,3:5]=0
        exposed=self.values(x)
        x[:,3:5]=1
        protected=self.values(x)
        self.assertGreater(protected[:,2].mean(),exposed[:,2].mean())
        x[:,11]=0
        passive=self.values(x)
        x[:,11]=1
        advance=self.values(x)
        self.assertGreater((advance[:,9]-advance[:,6]).mean(),(passive[:,9]-passive[:,6]).mean())
