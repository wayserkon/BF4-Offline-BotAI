"""Synthetic trace checks. No game process or user files needed."""
import contextlib
import io
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

import numpy as np

if __package__:
    from . import train_relay as relay
else:
    import train_relay as relay


def trace():
    """Slot 0 reappears at t=1. The other rows carry both flags."""
    result = []
    for k in range(43):
        stamp = [k/4, 15*k]
        if k == 0 or k >= 4:
            result.append([*stamp, 0, 1+(k >= 4), 1, 0, 0, 0, 100, 0, 0,
                           np.nan, np.nan, np.nan, np.nan, np.nan, 0])
        result.append([*stamp, 1, 1, 1, 4, 0, 0, 100, 1, 0, 0, 1, -3, 0, 0, 0])
        result.append([*stamp, 2, 1, 2, 2, 0, 0, 100, 1, 0, 1, 2, 25, 0, 0, 1])
    return np.array(result)


class RelayTests(unittest.TestCase):
    def test_one_transition_only_no_first_wave_or_enemy_features(self):
        rows = trace()
        actual = relay.extract(rows)
        np.testing.assert_allclose(actual, [[1, 1/8, 1/16, 1/4, 25/160, 0, 1/8, .5, 1]])
        rows[rows[:, 4] == 2, 5:8] = 200
        rows[rows[:, 0] > 1, 12] = 1
        np.testing.assert_array_equal(relay.extract(rows), actual)

    def test_goals_use_3d_and_radii_are_open(self):
        mates = np.array([[0, 0, 2], [16, 0, 0], [40, 0, 0], [0, 32, 0]])
        flags = np.array([[1, 0, 0, 1], [0, 3, 4, 0], [2, 0, 8, 0]])
        x = relay.features(np.zeros(3), mates, np.ones(len(mates)), flags, 1)
        np.testing.assert_allclose(x, [1, 1/8, 3/16, 1/4, 5/160, .4, 3/8, 1/3])
        self.assertIsNone(relay.features(np.zeros(3), mates, np.ones(4), flags[:1], 1))

    def test_censor_missing_frames_tails_and_invalid_starts(self):
        rows = trace()
        for broken in (rows[rows[:, 0] != 2], rows[rows[:, 0] < 10], rows[rows[:, 0] > 0]):
            self.assertEqual(len(relay.extract(broken)), 0)
        for column, value in ((10, 1), (4, 2), (3, 3), (8, 0)):
            r = rows.copy()
            r[(r[:, 2] == 0) & (r[:, 0] >= 1), column] = value
            self.assertEqual(len(relay.extract(r)), 0)
        rows[rows[:, 0] == 2, -1] = 0
        self.assertEqual(len(relay.extract(rows)), 0)

    def test_other_life_changed_side_or_absence_is_not_continuity(self):
        rows = trace()
        later = (rows[:, 0] >= 10) & (rows[:, 2] == 0)
        self.assertEqual(relay.extract(rows[~later])[0, -1], 0)
        for column, value in ((3, 3), (4, 2)):
            changed = rows.copy()
            changed[later, column] = value
            self.assertEqual(relay.extract(changed)[0, -1], 0)

    def test_reject_copied_round_and_constant_predictions(self):
        with tempfile.TemporaryDirectory() as tmp:
            a, b = Path(tmp)/"a.csv", Path(tmp)/"b.csv"
            a.write_bytes(b"same")
            b.write_bytes(b"same")
            with self.assertRaisesRegex(ValueError, "duplicate"):
                relay.train([a], [b])
            b.write_bytes(b"other")
            equal = np.array([[1, 0, 1], [1, 0, 0]], float)
            with patch.object(relay, "samples", return_value=equal), contextlib.redirect_stdout(io.StringIO()):
                with self.assertRaisesRegex(ValueError, "Brier gate"):
                    relay.train([a], [b])


if __name__ == "__main__":
    unittest.main()
