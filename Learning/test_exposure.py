"""Check the shipped float weights independently from the optimizer."""
import re
import unittest
from train_exposure import ROOT, episodes, np
from train_hit_zone import duels


class Exposure(unittest.TestCase):
    def test_hit_zone(self):
        header=(ROOT/'hit_zone_weights.h').read_text(encoding='ascii')
        a,b,c,d=[np.fromstring(s.replace('f',''),dtype='f',sep=',').reshape(shape)
                 for s,shape in zip(re.findall(r'=\{([^}]+)\}',header),
                                    [(12,24),(24,),(24,6),(6,)])]
        x,y=duels(78234,8192)
        scores=np.tanh(x@a+b)@c+d
        for sl in (slice(0,2),slice(2,6)):
            best=scores[:,sl].argmax(1)
            self.assertGreater(np.bincount(best,minlength=y[:,sl].shape[1]).min(),30)
            self.assertGreater(y[:,sl][np.arange(len(y)),best].mean(),y[:,sl].mean(0).max())
        x[:,8]=0
        fresh=np.tanh(x@a+b)@c+d
        x[:,8]=1
        held=np.tanh(x@a+b)@c+d
        self.assertGreater((held[:,4]-held[:,5]).mean(),(fresh[:,4]-fresh[:,5]).mean())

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
