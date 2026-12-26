import csv
import tempfile
import unittest
from pathlib import Path
from profile_ticks import export, ticks


class FrameProfile(unittest.TestCase):
    def test_pool_and_peer_windows(self):
        sample = "10:15:00 perf: 2.33 ms a tick (63 bots) - brain 0.2/2.4"
        pair = "10:14:40 formation: pair b=1 peer=2 join=1 priorSplit=1 from=18.0 to=20.0 move=11.0"
        first, second, third = ticks([
            sample, "10:14:00 jobs: workers=4",
            "10:14:30 jobs: submitted=131 routes=100 fallback=5 late=1 tactics=25 stale=0 levels=10",
            "10:14:30 planner: limit=1 exhausted=2 changed=0 broken=2 swim=8 legs=9",
            pair, pair.replace("priorSplit=1", "priorSplit=0"), pair.replace("join=1","join=0"),
            sample, "10:15:33 jobs: workers=1", sample])
        self.assertEqual(first["workers"],0)
        self.assertEqual(second["workers"],4)
        self.assertEqual(second["jobs_routes"],100)
        self.assertEqual(second["jobs_exhausted"],2)
        self.assertEqual(second["jobs_legs"],9)
        self.assertEqual(second["jobs_swim"],8)
        self.assertEqual(second["reunion_windows"],1)
        self.assertEqual(second["closer_at_move"],1)
        self.assertEqual(second["closer_later"],0)
        self.assertNotIn("jobs_submitted",third)
        self.assertNotIn("jobs_broken",third)
        self.assertEqual(third["reunion_windows"],0)

    def test_isolate_round_across_midnight(self):
        with tempfile.TemporaryDirectory() as folder:
            log = Path(folder)/"round.log"
            output = Path(folder)/"ticks.csv"
            outer = b"10:00:00 perf: 10.123 ms a tick (8 bots) - nav 4.21/11.2\n"
            block = (b"23:59:42 perf: 3.100 ms a tick (63 bots) - pilot 1.500/2.3\r\n"
                     b"23:59:53 voice: example\n"
                     b"00:00:12 perf: 2.300 ms a tick (63 bots) - pilot 0.340/1.1 squadveh 0.2/1.2\n")
            log.write_bytes(outer+block+outer)
            export(log,len(outer),len(outer)+len(block),output)
            with output.open(newline="") as stream:
                samples = list(csv.DictReader(stream))
            self.assertEqual(len(samples), 2)
            self.assertEqual(samples[1]["squadveh_max_ms"], "1.2")
            self.assertEqual(samples[0]["pilot_mean_ms"], "1.5")
            self.assertNotIn("nav_mean_ms",samples[0])
            with self.assertRaises(ValueError):
                export(log,0,log.stat().st_size+1,output)
