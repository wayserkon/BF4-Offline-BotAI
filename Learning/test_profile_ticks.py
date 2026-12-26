import csv
import tempfile
import unittest
from pathlib import Path
from profile_ticks import export


class FrameProfile(unittest.TestCase):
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
