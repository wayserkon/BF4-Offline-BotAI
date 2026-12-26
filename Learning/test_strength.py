import unittest
import numpy as np
import train_strength as m


class Readiness(unittest.TestCase):
    def game(self, offset):
        data = []
        for j in range(120):
            level = j % 2
            d = (j + offset) % 12 / 12
            x = [0.] * m.DIM
            x[20], x[-1] = d, level
            data.append(f"12:26:10 force: {level} {1-d} " + " ".join(map(str, x)))
        return m.samples(data)

    def test_clean(self):
        self.assertEqual(m.samples(["force: 0 1.0", "force: 1 nan "+"1 "*40]).shape, (0, 42))
        with self.assertRaises(ValueError):
            m.samples(["loader started ("]*2)

    def test_fit(self):
        a, b, unseen = [self.game(i) for i in range(3)]
        w = m.evaluate([a,b,unseen])
        np.testing.assert_allclose(m.fit(np.vstack([a,b])), w)
        wrong = unseen[:, m.DIM-1] == 0
        unseen[wrong,-1] = 1-unseen[wrong,-1]
        with self.assertRaises(ValueError):
            m.evaluate([a,b,unseen])
        with self.assertRaises(ValueError):
            m.evaluate([a,b])
