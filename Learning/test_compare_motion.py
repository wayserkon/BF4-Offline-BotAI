import unittest

import numpy as np

from compare_motion import area_visits


class AreaTests(unittest.TestCase):
    def setUp(self):
        self.track = np.zeros((15, 10))
        self.track[:, 0] = np.arange(len(self.track)) * .25
        self.track[:, 6] = 10
        self.area = (0, 10, 0, 4, 1)

    def visits(self):
        return list(area_visits(self.track, self.area))

    def test_other_floor(self):
        self.track[:, 6] = 13
        self.assertEqual(self.visits(), [])

    def test_return_then_exit(self):
        self.track[2:5, 6] = 12
        self.track[8:, 6] = 12
        self.assertEqual(self.visits(), [(0, 2, 'exit')])

    def test_respawn_and_gap(self):
        self.track[8:, 6] = 13
        self.track[8:, 3] = 1
        self.assertEqual(self.visits(), [(0, 1.75, 'incomplete')])
        self.track[:, 3] = 0
        self.track[8:, 0] += 1
        self.assertEqual(self.visits(), [(0, 1.75, 'incomplete')])

    def test_walk_out(self):
        self.track[:, 5] = np.arange(len(self.track))
        self.assertEqual(self.visits(), [(0, 1.5, 'exit')])


if __name__ == '__main__':
    unittest.main()
