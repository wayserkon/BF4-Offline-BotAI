import unittest
from contact_report import report


class ContactReportTests(unittest.TestCase):
    def test_reset_and_masks(self):
        c = report([
            "policy: contact enemies=1 choice=0 share=0",
            "loader started (BF4)",
            "policy: contact enemies=2 choice=2 share=1 allowed=7",
            "policy: trade action=2",
        ])
        self.assertEqual((c['sampled'], c['share'], c['multiple']), (1, 1, 1))
        self.assertEqual((c['cover'], c['withdraw'], c['fire']), (1, 1, 0))
        self.assertEqual((c['legal_approach'], c['legal_evade']), (1, 0))

    def test_body_return_is_separate_from_release(self):
        c = report([
            "policy: rescue_dispatch medic=5 target=-1 distance=2",
            "policy: defib_release medic=5 bot=-1",
            "policy: after_defib bot=-1 deployed=0 near=1 same=0",
            "policy: after_defib bot=7 deployed=1 near=1 same=1",
        ])
        self.assertEqual((c['player_dispatch'], c['player_released']), (1, 1))
        self.assertEqual(c['same_near_return'], 0)
