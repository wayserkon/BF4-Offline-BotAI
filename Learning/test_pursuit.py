import unittest
import numpy as np
from train_pursuit import records,fit,prior,checkpoints,adjust
from field_audit import pursuit_counts


class Pursuit(unittest.TestCase):
    def test_telemetry(self):
        row='pursuit: sample 60 3 1 0 0 0.5 -0.3 1 1 0 0 0 .2 .9 1 .2 .5 0 -.3 1 0 0'
        self.assertEqual(records(row).shape,(1,22))
        for corrupt in [' 1 0',' .1 0',' nan 0']:
            self.assertFalse(len(records(row[:-4]+corrupt)))
        self.assertFalse(len(records(row.replace('1 0 0 0.5','1 0 12 0.5'))))

    def test_action_return(self):
        w=prior()
        self.assertTrue(w[1]>0 and w[3]<0 and w[4]<0 and w[8]>0)
        rows=np.zeros((400,22))
        rows[:,3]=np.arange(400)%2
        rows[:,5]=.5
        rows[:,7]=1
        rows[:,8]=np.arange(400)<200
        rows[:,9]=1-rows[:,8]
        rows[:,6]=(rows[:,3]-.5)*(rows[:,8]-rows[:,9])
        v=fit(rows,w)
        self.assertTrue(v[16]>.1 and v[17]<-.1 and v[28]>0)

    def test_continuation(self):
        text='pursuit: sample 60 3 1 1 80 0.5 -0.3 1 1 0 0 0 .2 .9 1 .2 .5 0 -.3 1 0 0\n'
        check='pursuit: check b=3 kind=1 cancel=0.3 stop=1 at=60 state 0 .7 .5 .3 .5 0 0 0 .5 1\n'
        data=checkpoints(check+check+text)
        self.assertEqual(data.shape,(1,14))
        self.assertEqual(data[0,0],0)
        self.assertEqual(len(checkpoints(check)),0)
        outcome=pursuit_counts(check+check+text)
        self.assertEqual(outcome['pursuit_checks'],1)
        self.assertEqual(outcome['pursuit_cancelled'],1)
        self.assertEqual(outcome['radar_steered'],1)
        self.assertEqual(outcome['wounded_choices'],0)
        data=np.repeat(data,60,axis=0)
        data[30:,0]=1
        data[30:,2]=.5
        w=adjust(np.zeros(11),data)
        self.assertTrue(w[0]>0 and w[3]<=0 and w[1]>0)
