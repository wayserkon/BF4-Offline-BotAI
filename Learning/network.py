"""Offline contextual imitation. No game files, telemetry or online training."""
import os
os.environ["OPENBLAS_NUM_THREADS"] = os.environ["MKL_NUM_THREADS"] = "1"
from pathlib import Path
import numpy as np

rng = np.random.default_rng(4901)

def softmax(z):
    p = np.exp(z-z.max(1, keepdims=True))
    return p / p.sum(1, keepdims=True)

class Net:
    def __init__(self):
        self.w = [rng.normal(0,.4,(8,16)),np.full(16,.1),rng.normal(0,.2,(16,4)),np.zeros(4)]
        self.m = [np.zeros_like(w) for w in self.w]
        self.v = [np.zeros_like(w) for w in self.w]
        self.t = 0

    def forward(self, x):
        a,b,c,d = self.w
        self.x = x
        self.h = np.maximum(x@a+b,0)
        return self.h@c+d

    def update(self, dz, rate):
        self.t += 1
        dz = dz/len(dz)
        dh = (dz@self.w[2].T)*(self.h>0)
        gradients = [self.x.T@dh,dh.sum(0),self.h.T@dz,dz.sum(0)]
        for w,m,v,g in zip(self.w,self.m,self.v,gradients):
            m *= .9
            m += .1*g
            v *= .999
            v += .001*g*g
            w -= rate*m/(1-.9**self.t)/(np.sqrt(v/(1-.999**self.t))+1e-8)
