from pathlib import Path
import tempfile
import unittest

if __package__:
    from .zoom_report import analyze, audit
else:
    from zoom_report import analyze, audit


PICK = 'zoom: choice b=7 frame=100 gun=AK12 slot=0 range=12.0 speed=1.2 threat=0 style=1 prior=0.430 p=0.500 want=1'
BUTTON = 'zoom: input b=7 frame=102 choice=100 trigger=1 want=1 before=0.00 sent=1 after=1.00 ok=1'
LEARN = 'zoom: result b=7 frame=102 choice=100 want=1 direct=0 reward=0.155'


def report(*lines):
    return audit(enumerate(lines))


class ZoomReportTests(unittest.TestCase):
    def test_one_choice_can_cover_multiple_trigger_samples_and_updates(self):
        result = report(PICK, BUTTON.replace('102', '100').replace('trigger=1', 'trigger=0'),
                        BUTTON, LEARN, BUTTON.replace('102', '120'),
                        LEARN.replace('102', '120').replace('direct=0', 'direct=1'))
        row = result['ranges_m']['12-25']
        self.assertEqual(result['all'], row)
        self.assertEqual(result['input_coverage'], 'all_choices_sampled')
        self.assertEqual((row['prior_mean'], row['probability_mean']), (.43, .5))
        self.assertEqual((row['choices'], row['zoom_choices'], row['accepted_choices'],
                          row['trigger_choices'], row['learned_choices']), (1, 1, 1, 1, 1))
        self.assertEqual((row['trigger_samples'], row['updates'], row['direct_updates'],
                          row['indirect_updates']), (2, 2, 1, 1))

    def test_range_boundaries_and_released_button_are_not_ads_measurements(self):
        stay = BUTTON.replace('want=1', 'want=0').replace('sent=1 after=1', 'sent=0 after=0')
        for distance, name in [(4, '4-12'), (11.9, '4-12'), (12, '12-25'),
                               (24.9, '12-25'), (25, '25+'), (121, '25+')]:
            report_row = report(PICK.replace('12.0', str(distance)).replace('want=1', 'want=0'), stay)
            row = report_row['ranges_m'][name]
            self.assertEqual((row['trigger_choices'], row['zoom_trigger_choices']), (1, 0))
            self.assertEqual(sum(report_row['cadence_sight'].values()), 0)
        control = report('cadence: b=1 ads=0', 'cadence: b=2 ads=2', 'cadence: b=3')
        self.assertEqual(control['cadence_sight'], dict(unknown=1, hip=0, raising=1, ads=0, invalid=1))
        self.assertEqual(control['input_coverage'], 'unobserved')
        self.assertIsNone(control['all']['prior_mean'])

    def test_stale_or_malformed_observations_never_create_learning_samples(self):
        for changed in (BUTTON.replace('b=7', 'b=3'), BUTTON.replace('choice=100', 'choice=78'),
                        BUTTON.replace('want=1', 'want=0'), BUTTON.replace('102', '99'),
                        BUTTON.replace('ok=1', 'ok=x'), BUTTON.replace('1.00', 'nan')):
            result = report(PICK, changed, LEARN)
            self.assertEqual(result['all']['missing_input_choices'], 1)
            self.assertEqual(result['all']['updates'], 0)
            self.assertEqual(result['input_coverage'], 'partial')
        for changed in (BUTTON.replace('after=1', 'after=0'), BUTTON.replace('sent=1', 'sent=0'),
                        BUTTON.replace('before=0', 'before=1'), BUTTON.replace('ok=1', 'ok=0')):
            counts = report(PICK, changed, LEARN)['all']
            self.assertEqual((counts['unconfirmed_choices'], counts['rejected_samples'],
                              counts['updates']), (1, 1, 0))
        stale = report(PICK, PICK.replace('100', '101'), BUTTON, LEARN)
        self.assertEqual(stale['all']['missing_input_choices'], 2)
        self.assertEqual(stale['issues']['unmatched_result'], 1)

    def test_exact_trigger_required_and_duplicates_cannot_inflate_totals(self):
        for changed in (BUTTON.replace('trigger=1', 'trigger=0'), BUTTON.replace('102', '101')):
            result = report(PICK, changed, LEARN)
            self.assertEqual(result['issues']['update_without_accepted_trigger'], 1)
            self.assertEqual(result['all']['updates'], 0)
        result = report(PICK, PICK, BUTTON, BUTTON, LEARN, LEARN)
        counts = result['all']
        self.assertEqual((counts['choices'], counts['trigger_samples'], counts['updates']), (1, 1, 1))
        self.assertEqual(sum(result['issues'].values()), 3)

    def test_rotated_log_and_offset(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            # Start beyond the end of the new file to exercise log rotation.
            prefix = b'00:00:00 core: loaded generation 0\n' + b' ' * 240
            (root/'log.begin').write_text(str(len(prefix)))
            (root/'BotMod_25205.old.log').write_bytes(
                prefix + ('23:59:58 core: loaded generation 1\n23:59:59 '+PICK+'\n').encode())
            (root/'live.log').write_text('00:00:00 '+BUTTON+'\n00:00:01 '+LEARN+'\n')
            self.assertEqual(analyze(root)['all']['updates'], 1)


if __name__ == '__main__':
    unittest.main()
