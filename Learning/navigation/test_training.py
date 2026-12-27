"""Run with python Learning/navigation/test_training.py. No game files required."""
import argparse
import csv
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest

import numpy as np

if __package__:
    from .env import NavigationEnv, episode
    from .grid import Grid, HEADER
    from .train import (FIELDS, evaluate, external, features, fit, load_policy,
                        reinforce, routes, train, windows)
else:
    from env import NavigationEnv, episode
    from grid import Grid, HEADER
    from train import (FIELDS, evaluate, external, features, fit, load_policy,
                       reinforce, routes, train, windows)


def fixture():
    # Two approaches and an isolated upper floor over the start.
    xyz = np.array([[0,0,0], [1,0,0], [2,0,0], [0,0,1], [1,0,1], [2,0,1], [0,3,0]], float)
    links = np.full((len(xyz), 8), -1, np.int32)
    for a, b, d in [(0,1,0), (1,2,0), (0,3,2), (3,4,0), (4,5,0), (5,2,6)]:
        links[a, d] = b
        links[b, d^4] = a
    ids = np.array([0, 6, 12, 18, 24, 30, 1])
    cells = np.full((2, 3, 6), -1, np.int32)
    cells.flat[ids] = np.arange(len(ids))
    return Grid('fixture', 1, xyz, links, ids, np.zeros(len(ids)), (0, 0), cells)


class TrainingTests(unittest.TestCase):
    def test_cost_and_replay(self):
        grid = fixture()
        env = NavigationEnv(grid, np.array([0,1,0,0,0,0,0]))
        self.assertEqual(env.plan(0, 2, baseline=True), [0,1,2])
        self.assertEqual(env.plan(0, 2), [0,3,4,5,2])
        self.assertEqual(env.replay(env.plan(0, 2)), dict(metres=4., reward=16.))
        with self.assertRaises(ValueError):
            env.replay([0, 2])
        with self.assertRaises(ValueError):
            env.replay([0, 3, 0, 1, 2])
        with self.assertRaises(ValueError):
            NavigationEnv(grid, np.full(len(grid.ids), np.nan))

    def test_direction_mask_and_close(self):
        env = NavigationEnv(fixture())
        _, info = env.reset(0, 2, closed=[(0,1)])
        self.assertFalse(info['mask'][0])
        self.assertTrue(info['mask'][2])
        self.assertEqual(env.plan(1, 0), [1,0])
        self.assertEqual(env.plan(0, 2), [0,3,4,5,2])
        self.assertTrue(env.step(0)[-1]['blocked'])
        self.assertEqual(env.node, 0)
        env.reset(0, 2)
        self.assertEqual(env.plan(0, 2), [0,1,2])
        self.assertEqual(env.step(0)[0], 1)
        self.assertTrue(env.step(4)[-1]['revisit'])
        self.assertTrue(env.step(0)[0] == 1)
        self.assertTrue(env.step(0)[2])
        with self.assertRaises(RuntimeError):
            env.step(2)

    def test_unreachable_and_budget(self):
        env = NavigationEnv(fixture())
        self.assertEqual(env.plan(0, 6), [])
        self.assertEqual(env.plan(0, 2, max_expansions=1), [])
        self.assertEqual(env.plan(6, 6), [6])
        env.reset(6, 0, limit=1)
        self.assertTrue(env.step(0)[3])
        with self.assertRaises(ValueError):
            env.reset(-1, 0)
        summary, shown = routes(env.grid, env.risk, np.array([[0,2],[0,6]]),
                                np.random.default_rng(17), 2, 'holdout')
        self.assertEqual(summary['missed'], 1)
        self.assertEqual(shown[0]['learned'], [0,1,2])

    def test_training_roundtrip(self):
        grid = fixture()
        x = features(grid)
        y = np.array([0., 0., 0., 0., 0., 0., 1.])
        model = fit(x, y, 1)
        scores = model.risk(grid)
        np.testing.assert_allclose(scores, fit(x, y, 1).risk(grid))
        self.assertTrue(np.isfinite(scores).all())
        self.assertEqual(evaluate(y, np.ones(len(y)), y.mean())['auc'], .5)
        stats = evaluate(y, scores, y.mean())
        self.assertLess(stats['model_brier'], stats['baseline_brier'])
        with TemporaryDirectory() as folder:
            path = Path(folder)/'policy.npz'
            model.save(path)
            np.testing.assert_allclose(load_policy(path).risk(grid), scores)
            np.savez(path, version=-1)
            with self.assertRaises(ValueError):
                load_policy(path)

    def test_local_actor(self):
        grid = fixture()
        env = NavigationEnv(grid)
        risk = np.array([0.,1.,0.,0.,0.,0.,0.])
        policy = np.array([1.,0.,-4.,-6.,0.,0.])
        ok, rewards, _ = episode(env, risk, policy, 0, 2)
        self.assertTrue(ok)
        self.assertEqual(len(rewards), 4)
        self.assertNotIn(1, env.visited)
        self.assertFalse(episode(env, risk, policy, 0, 2, closed=[(0,1), (0,3)])[0])
        self.assertFalse(episode(env, risk, policy, 6, 0)[0])
        self.assertFalse(episode(env, risk, policy, 0, 2, limit=2)[0])
        inputs = (grid, risk, np.arange(7), risk, np.array([[0, 2], [2, 0]]), 42, 48)
        w = reinforce(*inputs)
        np.testing.assert_allclose(w, reinforce(*inputs))
        self.assertTrue(np.isfinite(w).all())
        self.assertGreater(np.linalg.norm(w[1:]), 0.)

    def test_filter_segments(self):
        with TemporaryDirectory() as folder:
            path = Path(folder)/'trace.csv'
            def write(field=None, value=0, drop=(), when=6):
                with path.open('w', encoding='utf8', newline='') as stream:
                    writer = csv.writer(stream)
                    keys = [k for k in FIELDS if k not in drop]
                    writer.writerow(keys)
                    for i in range(13):
                        row = dict(sec=i*.25, x=.5*i, count=60, life=1, team=1,
                                   mode=3, hp=100, tx=45)
                        if i == when:
                            row[field] = value
                        writer.writerow([row.get(k, 0) for k in keys])
            write()
            self.assertEqual(len(list(windows(path))), 1)
            for field, value in [('team', 2), ('life', 2), ('hp', 70), ('sec', 1.7),
                                 ('enemy', 1), ('manual', 1), ('give', 1), ('place', 1),
                                 ('mode', 0), ('hold', 1), ('cover', 1), ('x', 20)]:
                write(field, value)
                self.assertEqual(list(windows(path)), [], field)
            write('tx', np.nan, when=0)
            self.assertEqual(list(windows(path)), [])
            write()
            lines = path.read_text(encoding='utf8').splitlines()
            path.write_text('\n'.join([lines[0]+',end']+[s+',0' for s in lines[1:]]), encoding='utf8')
            with self.assertRaisesRegex(ValueError, 'Incomplete final frame'):
                list(windows(path))
            write(drop=('give', 'place'))
            with self.assertRaises(ValueError):
                list(windows(path))
            self.assertEqual(len(list(windows(path, allow_partial=True))), 1)
            write(drop=('mode',))
            with self.assertRaises(ValueError):
                list(windows(path, allow_partial=True))

    def test_split_protects_copies(self):
        with TemporaryDirectory() as folder:
            a, b = Path(folder)/'a.csv', Path(folder)/'b.csv'
            a.write_text('copy', encoding='utf8')
            b.write_bytes(a.read_bytes())
            with self.assertRaisesRegex(ValueError, 'Duplicate'):
                train(argparse.Namespace(train=[a], holdout=[b],
                                         transfer=None, transfer_trace=None))

    def test_full_run_and_frozen_scoring(self):
        with TemporaryDirectory() as tmp:
            root = Path(tmp)
            grid = root/'test.bin'
            flags = np.zeros(2*8*6, np.uint8)
            flags[::6] = 1
            grid.write_bytes(HEADER.pack(b'NAV5', b'fixture', 0, 0, 2, 8, 2, 6) +
                             bytes(4*len(flags)) + flags.tobytes() +
                             (flags*17).tobytes() + bytes(len(flags)))
            a, b = root/'a.csv', root/'b.csv'
            for match, path in enumerate((a, b)):
                with path.open('w', encoding='utf8', newline='') as stream:
                    writer = csv.writer(stream)
                    writer.writerow(FIELDS)
                    for i in range(13):
                        for slot in range(2):
                            row = dict(sec=i*.25+match, slot=slot, x=slot*i,
                                       life=1, team=1, mode=3, hp=100, tx=45)
                            writer.writerow([row.get(k, 0) for k in FIELDS])
            out = root/'model'
            args = argparse.Namespace(train=[a], holdout=[b], transfer=None,
                                      transfer_trace=None, preview_grid=[], seed=10,
                                      grid=grid, queries=1, actor_episodes=16, out=out)
            result = train(args)
            held = result['maps']['fixture']
            self.assertEqual(held['plans']['compared'], 1)
            self.assertEqual(held['slow'], 1)
            frozen = external(out, grid, b)
            self.assertEqual(frozen['model_brier'], held['model_brier'])
            self.assertEqual(frozen['actor'], held['actor'])
            b.with_suffix('.map').write_text('another_map', encoding='ascii')
            with self.assertRaisesRegex(ValueError, 'Recorded map'):
                external(out, grid, b)
            (out/'policy.npz').write_bytes(b'wrong')
            with self.assertRaisesRegex(ValueError, 'Model does not belong'):
                external(out, grid, b)


if __name__ == '__main__':
    unittest.main()
