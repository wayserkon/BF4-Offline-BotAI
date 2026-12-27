import unittest
import numpy as np
from train_burst_outcome import pairs, design
from train_field_returns import network, predict, validate
from field_audit import audit, parameters, gap_counts
from pathlib import Path


class Feedback(unittest.TestCase):
    def test_gap_observations_are_per_attempt(self):
        counts=gap_counts('routes: landing b=5 supported=1\n'
                          'routes: gap b=1 deep=1 preview=1\n'
                          'routes: gap b=2 deep=1 preview=0\n'
                          'routes: gap b=1 deep=0 preview=0\n'
                          'routes: landing b=1 supported=1\n'
                          'routes: landing b=2 supported=0\n'
                          'routes: landing b=2 supported=1\n')
        self.assertEqual(counts,dict(gap_attempts=3,observed=2,supported=1,previews=1,
                                     deep_attempts=2,deep_observed=1,deep_supported=0))

    def test_abort_and_incomplete_jump(self):
        inputs=parameters(Path(__file__).resolve().parents[1]/'BotPolicy')
        rows=audit('corner: sample nan 1 0 0 0 0 0 0 0 0\n'
                   'corner: sample 0.5 1 0 0 0 0 0 0 0 0\n'
                   'routes: gap b=1\nroutes: gap b=2\n'
                   'routes: landing b=1 supported=1\n'
                   'routes: clearance b=2 side=-1.04\nroutes: clearance b=2 side=0.00\n'
                   'routes: enter b=2 cost=240\nroutes: enter b=2 cost=330\n'
                   'routes: passage b=2 from=330 lane=-1\n'
                   'formation: pair b=1 peer=2 join=1 priorSplit=1 from=14.0 to=17.0 move=8.0\n'
                   'planner: limit=1 exhausted=3\nplanner: limit=2 exhausted=5\n',inputs)
        self.assertEqual(rows['samples'],1)
        self.assertTrue(np.isfinite(rows['network_mse']))
        self.assertEqual(rows['gap_attempts'],2)
        self.assertEqual(rows['observed'],1)
        self.assertEqual((rows['clearance_moves'],rows['side_moves']),(2,1))
        self.assertEqual((rows['entrants'],rows['passed']),(1,1))
        self.assertEqual(rows['closer_at_move'],1)
        self.assertEqual(rows['closer_later'],0)
        self.assertEqual(rows['exhausted'],5)

    def test_pair_only_same_slot_burst_and_round(self):
        start = ('23:59:59 cadence: b=14 gun=AK12 role=0 mode=1 ms=160 range=12.0 '
                 'area=0.69 speed=3.0 ads=0 mods=0 perk=0 period=90.0')
        end = ('00:00:00 cadence: result b=14 mode=1 rounds=3 damage=0.0 loss=20.0 '
               'eligible=1 shared=0')
        for changed in [end.replace('14','13'), end.replace('mode=1','mode=2'),
                        end.replace('shared=0','shared=1'), end.replace('eligible=1','eligible=0'),
                        end.replace('00:00:00','00:00:04')]:
            self.assertFalse(list(pairs([start,changed])))
        self.assertFalse(list(pairs([start,'core: shutdown',end])))
        rows=np.array(list(pairs([start,end,end,start,end.replace('damage=0.0','damage=20.0')])))
        self.assertEqual(len(rows),2)
        self.assertEqual(rows[:,10].tolist(),[0,1])
        self.assertTrue(np.isfinite(design(rows)[1]).all())
        self.assertFalse(list(pairs([start.replace('ads=0','ads=9'),end])))
        inputs=np.repeat(rows[:1],4,axis=0)
        inputs[:,7]=np.arange(4)
        np.testing.assert_equal(design(inputs)[0][:,6:9],np.eye(4)[:,1:])

    def test_nonlinear_field_feedback(self):
        rng=np.random.default_rng(247)
        x=rng.uniform(-1,1,(2048,9))
        x[:,0]=1
        y=(x[:,1]*x[:,2]+1)/2
        rows=np.column_stack((y,x))
        self.assertFalse(validate(rows[:30]))
        fit=network(rows[:1536])
        yp=predict(fit,x[1536:])
        self.assertLess(np.mean((yp-y[1536:])**2),.02)
