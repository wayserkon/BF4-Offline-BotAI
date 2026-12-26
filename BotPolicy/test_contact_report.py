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
            "policy: defib_input medic=5 charged=60 down_frames=258 timer=9.8",
            "policy: defib_input medic=1 charged=26 down_frames=350 timer=6.9",
            "policy: after_defib bot=-1 deployed=0 near=1 same=0",
            "policy: after_defib bot=7 deployed=1 near=1 same=1",
        ])
        self.assertEqual((c['player_dispatch'], c['player_released']), (1, 1))
        self.assertEqual(c['same_near_return'], 0)
        self.assertEqual(c['full_charge_commands'], 1)
        self.assertEqual(c['redeployed_after_shock'], 1)

    def test_native_return_requires_evidence_without_deployment(self):
        sample = "policy: body_return bot=1 age=240 same=1 near=1 hp=42.0 deployed=0 released=0"
        c = report([sample, sample.replace("bot=1", "bot=-1"),
                    sample.replace("deployed=0", "deployed=1"),
                    sample.replace("age=240", "age=680"),
                    sample.replace("hp=42.0", "hp=0")])
        self.assertEqual(c["bot_returns"], 4)
        self.assertEqual(c["deploy_returns"], 1)
        self.assertEqual(c["same_without_request"], 1)
        self.assertEqual(c["near_without_request"], 1)

    def test_smoke_and_fast_release_are_only_commands(self):
        c = report([
            "field: kit b=1 grenade=frag style=3 paddles=1",
            "loader started (test)",
            "field: kit b=2 grenade=M18 style=1 paddles=1",
            "field: kit b=3 grenade=M18 style=1 paddles=0",
            "policy: rescue_dispatch medic=2 target=7 style=41",
            "policy: rescue_dispatch medic=3 target=4 style=5",
            "policy: rescue_smoke medic=2 target=7",
            "policy: rescue_smoke_input medic=2",
            "field: counter b=2 kind=2 mask=64",
            "field: counter b=2 kind=2 mask=64",
            "policy: defib_input medic=2 charged=6 down_frames=359",
            "policy: defib_input medic=3 charged=6 down_frames=360",
            "policy: rescue_exit medic=2 route=0",
            "policy: trade action=0 gaps=1",
        ])
        self.assertEqual((c["paddle_lives"], c["smoke_lives"]), (1, 1))
        self.assertEqual((c["gap_samples"], c["gap_dispatch"], c["risk_dispatch"]), (1, 1, 1))
        self.assertEqual((c["rescue_smoke"], c["rescue_smoke_input"], c["within_6s"]), (1, 1, 1))
        self.assertEqual(c["smoke_used"], 1)
        self.assertEqual((c["rescue_exit"], c["exit_routes"], c["same_near_return"]), (1, 0, 0))

    def test_engine_pairs_same_round_time_and_id_only(self):
        from contact_report import telemetry
        c = telemetry([
            "PlayerHeader\t0\tignored", "Revive\t0\t1.20\t3", "Revived\t-1\t1.20\t3",
            "Revived\t-1\t1.20\t3", "Revive\t-1\t4\t7", "Revived\t0\t4\t7",
            "Revive\t-1\t5\t8", "Revived\t-1\t5\t8",
            "Revive\t0\t6\t9", "Revived\t-1\t7\t9", "Revived\t-1\t6\t11",
            "RoundHeader", "Revived\t-1\t6\t9",
        ])
        self.assertEqual((c["pairs"],c["by_player"],c["on_player"],c["anonymous_pair"]), (3,1,1,1))

    def test_in_place_recovery_does_not_attribute_a_reviver(self):
        event = "policy: body_return bot=2 age=276 same=1 near=1 hp=100.0 deployed=0 released=0"
        c = report([event, event.replace("released=0","released=1").replace("100.0","20.0"),
                    event.replace("near=1","near=0"), event.replace("same=1","same=0"),
                    event.replace("age=276","age=750"), event.replace("deployed=0","deployed=1"),
                    event.replace("bot=2","bot=-1")])
        self.assertEqual((c["same_with_input"], c["same_without_input"], c["same_full_hp"]), (1,1,1))
        self.assertEqual(c["same_without_request"], 2)
        self.assertEqual(c["same_near_return"], 0)
