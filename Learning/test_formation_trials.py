import io
from contextlib import redirect_stdout
from pathlib import Path
import tempfile
import unittest

from train_formation_trials import check, datasets, np, render, samples, train_pair, unseen


def line(arm, hp, reward='.5'):
    return f'formation: sample {arm} {reward} 1 {hp} .2 .1 0 1 .8 -.8 0'


def snapshot(path, hp, rotated=False):
    path.mkdir()
    prefix = ('10:00:00 ' + line(0, .7) + '\n').encode() * 3
    body = ('11:01:01 core: loaded generation 1\n11:01:01 ' + line(1, hp) + '\n').encode()
    (path/'log.begin').write_text(str(len(prefix)), encoding='ascii')
    if rotated:
        (path/'BotMod_25205.old.log').write_bytes(prefix + body[:29])
        body = body[29:]
    else:
        body = prefix + body
    (path/'live.log').write_bytes(body)


class FormationTrials(unittest.TestCase):
    def test_snapshot_offsets_rotation_and_duplicates(self):
        with tempfile.TemporaryDirectory() as tmp:
            p = Path(tmp)
            history = p/'history.log'
            history.write_text('10:00:00 ' + line(0, .6) + '\n', encoding='ascii')
            snapshot(p/'first', .9)
            snapshot(p/'last', .8, rotated=True)
            train, tests = datasets(history, [p/'first'], [p/'last'])
            self.assertEqual(train[:, 3].tolist(), [.6, .9])
            self.assertEqual(tests[0][:, 3].tolist(), [.8])
            with self.assertRaisesRegex(ValueError, 'twice'):
                datasets(history, [p/'first'], [p/'first'])
            snapshot(p/'copy', .9)
            with self.assertRaisesRegex(ValueError, 'Duplicate'):
                datasets(history, [p/'first'], [p/'copy'])

    def test_malformed_data_fails_closed(self):
        for item in ('chat: ' + line(1, .1), line(1, .1, 'nan'), line(2, .1),
                     line(1, 'inf'), line(1, .1, '1.2'), line(1, .1) + ' 0'):
            with self.assertRaises(ValueError):
                samples([item])
        with self.assertRaisesRegex(ValueError, 'Insufficient'):
            train_pair(samples([line(1, .1)]), [samples([line(0, .2)])])

    def test_unseen_ignores_arm_and_reward(self):
        history = samples([line(0, .1)])
        a = samples([line(1, .1, '.9'), line(1, .2), line(1, .2)])
        b = samples([line(0, .2), line(1, .3)])
        fresh = unseen(history, [a, b])
        self.assertEqual([match[:, 3].tolist() for match in fresh], [[.2], [.3]])

    def test_relative_gate_uses_stronger_baseline(self):
        check('join', np.array([.11, .1, .097]))
        for scores in ([.1, .11, .099], [.11, .1, .099], [.1, .11, np.nan]):
            with self.assertRaises(ValueError):
                check('join', np.array(scores))

    def test_frozen_corner_and_idempotent_export(self):
        rng = np.random.default_rng(19)
        def batch(n):
            arm = np.repeat([0, 1], n)
            x = rng.uniform(-1, 1, (n * 2, 9))
            x[:, 0] = 1
            return np.column_stack((arm, .5 + .4 * np.tanh(4 * x[:, 1]), x))
        with redirect_stdout(io.StringIO()):
            models = train_pair(batch(1300), [batch(220)])
        corner = ''.join(f'static const float bpf_corner_{c}[1]={{1.f}};\r\n' for c in 'abcd')
        header = '#define BPF_PAIRED 0\r\n' + corner
        result = render(header, models)
        self.assertTrue(result.startswith('#define BPF_PAIRED 1\r\n' + corner))
        self.assertEqual(result.count('bpf_split_'), 4)
        self.assertEqual(result.count('bpf_join_'), 4)
        self.assertEqual(result, render(result, models))
        with self.assertRaises(ValueError):
            render(header, {'join': models['join']})
        with self.assertRaises(ValueError):
            render('#define BPF_PAIRED 0\n', models)


if __name__ == '__main__':
    unittest.main()
