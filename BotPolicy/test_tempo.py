import unittest
from pathlib import Path
import tempfile
from tempo_report import Contacts, Round, read_lines

def trigger(slot,opponent):
    return f'policy: trigger bot={slot} range=11.0 delay_ms=250 vs_player={int(opponent<0)} opponent={opponent}'

class TestReport(unittest.TestCase):
    def setUp(self):
        self.round=Round(b'23:59:58 core: loaded generation')

    def write(self,time,event):
        self.round.update(f'{time} {event}'.encode())

    def test_window(self):
        c=Contacts()
        for second,other in [(0,1),(0,1),(9,2),(10,3),(12,3)]:
            c.see(second,other)
        self.assertEqual(c.peak,2)
        self.assertEqual(c.gaps,[9,1,2])

    def test_rotated_log(self):
        with tempfile.TemporaryDirectory() as directory:
            log=Path(directory)/'server.log'
            log.with_suffix('.old.log').write_bytes(b'previous match\nstart\n')
            log.write_bytes(b'finish\n')
            self.assertEqual(list(read_lines(log,len(b'previous match\n'))),[b'start\n',b'finish\n'])
            self.assertEqual(list(read_lines(log,0)),[b'finish\n'])
            self.assertEqual(list(read_lines(log,7)),[])

    def test_incoming(self):
        for who in [1,1,4]:
            self.write('23:59:59',trigger(who,-1))
        self.write('00:00:03','policy: player hit bot=5')
        self.write('00:00:03','policy: player last_hit bot=5')
        f=self.round.report()
        self.assertEqual(f['incoming_s'],1)
        self.assertEqual(f['multi_incoming_s'],1)
        self.assertEqual(f['peak_attackers'],2)
        self.assertEqual(f['player_peak_10s'],3)
        self.assertEqual(f['player_median_gap_s'],4)
        self.assertEqual(f['player_last_hits'],1)

    def test_opponents(self):
        for slot,foe in [(2,1),(1,2),(1,3),(4,1)]:
            self.write('00:00:01',trigger(slot,foe))
        f=self.round.report()
        self.assertEqual(f['bots_in_contact'],4)
        self.assertEqual(f['bots_3plus_10s'],1)
        self.assertEqual(f['bot_peak_10s'],3)
        self.assertIsNone(f['player_hit_events'])

    def test_revive(self):
        for event in ['deployed=1 near=1 same=1 elapsed=10','deployed=0 near=1 same=0 elapsed=10',
                      'deployed=0 near=1 same=1 elapsed=61','deployed=0 near=1 same=1 elapsed=30']:
            self.write('00:00:01','policy: defib_release medic=2 bot=3')
            self.write('00:00:02','policy: after_defib bot=3 '+event)
        f=self.round.report()
        self.assertEqual(f['released'],4)
        self.assertEqual(f['same_body_returns'],1)
        self.assertEqual(f['near_redeploys'],1)

    def test_moving_draw_and_screened_dispatch(self):
        for event in ['policy: rescue_dispatch medic=4 target=1',
                      'revive: test runs to revive ally',
                      'policy: defib_draw medic=4 target=1 distance=3.20',
                      'policy: rescue_dispatch medic=3 target=2',
                      'policy: defib_draw medic=3 target=2 distance=2.30',
                      'policy: defib_release medic=3 bot=2']:
            self.write('00:00:01',event)
        f=self.round.report()
        self.assertEqual((f['rescue_runs'],f['at_body'],f['released']),(2,1,1))

    def test_legacy(self):
        self.write('23:59:59','policy: trigger bot=2 range=20 delay_ms=300')
        self.write('00:00:02','revive: test at target\'s body, defib out')
        f=self.round.report()
        self.assertEqual(f['shooters'],1)
        self.assertEqual(f['at_body'],1)
        self.assertIsNone(f['bots_in_contact'])
        self.assertIsNone(f['released'])

if __name__=='__main__':
    unittest.main()
