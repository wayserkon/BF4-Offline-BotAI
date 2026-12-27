import unittest
import numpy as np
from train_burst_outcome import pairs, design
from train_field_returns import network, predict, validate
from field_audit import audit, parameters, gap_counts, activity
from field15 import analyze
from pathlib import Path


class Feedback(unittest.TestCase):
    def test_weapon_and_gadget_observations(self):
        counts=analyze(b'''23:59:59 arms: request b=2 slot=1 frame=700
00:00:00 arms: ready b=2 want=1 held=1 ok=1 frames=20
arms: debit b=2 slot=1 spent=5
arms: request b=2 slot=0 frame=880
arms: ready b=2 want=0 held=1 ok=0 frames=60
arms: pick b=2 action=3
deployable: attempt b=2 kind=MP-APS
deployable: review b=2 kind=MP-APS debit=1 veto=2
deployable: review b=3 kind=M15 debit=0 veto=1
countergear: link kind=TUGS
deployable: primary b=2 frames=136
beacon: review b=1 used=1
advice: draw b=2 pick=0
timing: draw b=2 pick=0
chat: arms: debit b=2 slot=1 spent=3''')
        self.assertEqual(counts,{'pistol_request':1,'pistol_ready':1,'pistol_debit':1,
            'primary_request':1,'primary_failed':1,'knife_choice':1,'gear_MP-APS_attempt':1,
            'gear_MP-APS_debit':1,'gear_TUGS_entity':1,'gear_restore':1,'gear_beacon_debit':1,
            'advice_draw':1,'timing_draw':1})

    def test_immobile_checks_count_slots_and_candidates_separately(self):
        d=activity('wallpass: immobile b=8 found=1 aim=0 wait=156 at=-4.0,0.0,4.0\n'
                   'wallpass: immobile b=8 found=0 aim=0 wait=234 at=-4.0,0.0,4.0\n')
        self.assertEqual((d['immobile_checks'],d['immobile_bots'],d['immobile_options']),(2,1,1))
        self.assertEqual(d['longest_immobile_frames'],234)
        self.assertEqual(activity('')['longest_immobile_frames'],0)

    def test_wall_revisits_are_local_and_same_floor(self):
        d=activity('23:59:58 wallpass: start b=1 at=-1.0,3.0,6.0 steps=4\n'
                   '00:00:01 wallpass: end b=1 reached=1 step=4/4\n'
                   '00:00:03 wallpass: start b=1 at=1.0,3.0,6.0 steps=2\n'
                   '00:00:07 wallpass: start b=1 at=1.0,6.0,6.0 steps=2\n'
                   '00:00:10 wallpass: start b=1 at=9.0,6.0,6.0 steps=2\n'
                   '00:00:12 wallpass: search b=1 found=0 cells=15\n')
        self.assertEqual((d['wall_starts'],d['wall_repeats_12s'],d['wall_reached']),(4,1,1))
        self.assertEqual((d['wall_searches'],d['wall_solutions'],d['wall_aborted']),(1,0,0))
        d=activity('12:12:00 wallpass: start b=2 at=1.0,3.0,6.0 steps=13\n'
                   '12:12:09 wallpass: end b=2 reached=1 step=13/13\n'
                   '12:12:14 wallpass: start b=2 at=2.0,3.0,6.0 steps=12\n')
        self.assertEqual((d['wall_repeats_12s'],d['wall_returns_12s']),(0,1))

    def test_lateral_observations(self):
        d=activity('egress: axes 0 0 -1 0 -.55 0\negress: axes 0 0 .75 0 -.45 .12\n'
                   'egress: axes 0 0 .2 .1 .7 .6\negress: axes 0 0 .1 -.8 .04 .02\n'
                   'egress: axes nan 0 1 0 -.33 0\negress: axes broken\n')
        self.assertEqual((d['side_aligned'],d['side_opposed'],d['side_unclear']),(1,1,1))

    def test_repeat_replans(self):
        d=activity('23:59:55 motion: replan b=3\n23:59:56 motion: replan b=7\n'
                   '00:00:07 motion: replan b=3\n00:00:20 motion: replan b=3\n')
        self.assertEqual((d['orbit_replans'],d['repeated_replans_12s']),(4,1))

    def test_approaches(self):
        d=activity('lanes: choice=2 b=2 empty=1 risk=1.75\nlanes: choice=2 b=8 empty=0 risk=0.00\n'
                   'lanes: choice=1 b=1 empty=1 risk=2\nlanes: choice=3 b=7 empty=0 risk=2\n'
                   'opening: active=1 after_throw=0\nopening: active=0 after_throw=1\n')
        self.assertEqual((d['lane_keep'],d['lane_divert'],d['lane_empty'],d['lane_push'],d['openings']),(1,2,1,1,1))

    def test_placement_and_escape_outcomes(self):
        d=activity('beacon: attempt b=1\nbeacon: attempt b=2\n'
                   'beacon: review b=1 before=1 left=-1 used=0\n'
                   'beacon: review b=2 before=1 left=0 used=1\n'
                   'egress: start b=3\negress: start b=5\n'
                   'egress: end b=5 reached=0 advance=8.5 dy=3.1\n'
                   'egress: end b=3 reached=1 advance=7.0 dy=-3.0\n'
                   'field: cache b=1\npacks: a medkit at (3, 2)\n')
        self.assertEqual((d['beacon_attempts'],d['beacon_observed'],d['beacon_consumed']),(2,1,1))
        self.assertEqual((d['exit_arrivals'],d['exit_climbs'],d['exit_net_8m']),(1,1,1))
        self.assertEqual((d['cache_attempts'],d['medical_seen'],d['local_matches']),(1,1,0))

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
