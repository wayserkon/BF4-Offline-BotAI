"""Check the compiled policy inputs on independent simulated encounters."""
import re
import unittest
import numpy as np
from train_exposure import ROOT
from train_formation import squads
from train_gap import sample


def weights(header, shapes):
    text = (ROOT/header).read_text(encoding='ascii')
    values = re.findall(r'=\{([^}]+)\}', text)
    if len(values) != len(shapes):
        raise ValueError(header)
    return [np.fromstring(s.replace('f', ''), dtype='f', sep=',').reshape(shape)
            for s, shape in zip(values, shapes)]


class NavigationPolicy(unittest.TestCase):
    def test_squad_choices(self):
        a,b,c,d = weights('formation_weights.h', [(12,24), (24,), (24,2), (2,)])
        x,y = squads(11348,8192)
        scores = np.tanh(x@a+b)@c+d
        best = scores.argmax(1)
        self.assertGreater(np.bincount(best,minlength=2).min(),500)
        self.assertGreater(y[np.arange(len(y)),best].mean(),y.mean(0).max())
        # Runtime samples both alternatives and caps the strength of the prior.
        p = .12+.76/(1+np.exp(-4*np.clip(scores[:,1]-scores[:,0],-.43,.43)))
        self.assertGreater(((p-.5)*(y[:,1]-y[:,0])).mean(),0)

    def test_gap_margin(self):
        w, = weights('gap_weights.h', [(8,)])
        x,success = sample(4583,8192)
        prediction = 1/(1+np.exp(-x@w))
        selected = prediction>.87
        self.assertGreater(selected.sum(),300)
        self.assertGreater(success[selected].mean(),.86)
        self.assertLess(success[~selected].mean(),success[selected].mean())

    def test_passage_parameters(self):
        w, = weights('passage_weights.h', [(12,3)])
        self.assertTrue(np.isfinite(w).all())
        self.assertEqual(np.linalg.matrix_rank(w),3)
