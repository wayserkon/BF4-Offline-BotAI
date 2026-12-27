import unittest

import numpy as np

from compare_motion import area_visits, escort_changes


class EscortTests(unittest.TestCase):
    def test_continuous_pairs(self):
        columns = 'sec count slot life team x y z yaw hp mode enemy manual medic partner tx tz'.split()
        data = np.zeros((10, len(columns)))
        data[:, 0] = np.arange(10)*.25
        data[:, 10] = 3
        data[:, 13] = 1
        data[:, 14] = [1, 1, 2, 0, 3, 4, 5, 6, 7, 8]
        data[:, 15] = [0, 10, 21, 22, 23, 50, 70, 80, 90, 110]
        data[5, 11] = 1
        data[7, 12] = 1
        data[9, 3] = 1
        self.assertEqual(escort_changes(data, columns), ((1, 2), (1, 4)))
        data[:, 13] = 0
        self.assertEqual(escort_changes(data, columns), ((0, 0), (0, 0)))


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
