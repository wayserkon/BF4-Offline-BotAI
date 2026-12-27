from pathlib import Path
import tempfile
import unittest

if __package__:
    from .probe_foothold import B, Footprints, audit, depth, flag_samples, ownership
else:
    from probe_foothold import B, Footprints, audit, depth, flag_samples, ownership


FAR = (-184.620, 59.3, -283.316)
TIMES = {i*15: i*.25 for i in range(81)}
NAMES = {4: 'C', 3: 'B'}
REQUEST = 'policy: raid_request bot=2 team=2 mate=3 squad=4 frame=300 candidate=3'
OK = 'policy: deploy bot=2 team=2 mate=3 ok=1 retry=0'


def team_a(lines, tracks=None, flags=None):
    return audit(lines, .5, 20, Footprints(TIMES, tracks or {}), flags or {}, NAMES)['A']


def body(point=FAR, life=1, team=2):
    return [(5+.25*i, team, life, point) for i in range(14)]


class FootholdTests(unittest.TestCase):
    def test_candidates_and_volunteers_are_not_deployments(self):
        events = [(5, "guerrilla: candidate team=2 squad=1 frame=300 b=2 mate=3 radio=1"),
                  (5, "guerrilla: arrival team=2 squad=1 goal=4 frame=300 b=2 join=1")]
        result = team_a(events, {})["whole"]
        self.assertEqual(result["guerrilla_candidate"], 1)
        self.assertEqual(result["radio_near_candidate"], 1)
        self.assertEqual(result["joined_raid"], 1)
        self.assertEqual(result["deploy_ok"], 0)

    def test_signed_projection_and_vertical_separation(self):
        self.assertEqual(depth(2, (-146, 64, -516)), (False, False))
        self.assertEqual(depth(2, FAR), (True, True))
        self.assertEqual(depth(1, FAR), (False, False))
        self.assertEqual(depth(1, B), (True, False))
        upstairs = (FAR[0], FAR[1]+4, FAR[2])
        result = team_a([(5, OK)], {2: body(), 3: body(upstairs)})['whole']
        self.assertEqual(result['mate_ok'], 1)
        self.assertEqual(result['mate_near_new_life'], 0)

    def test_new_life_must_match_synchronous_deploy_and_candidate(self):
        lines = [(1, 'siege: wave team=2'), (5, REQUEST), (5, OK), (5, OK)]
        side = team_a(lines, {2: body(), 3: body()})
        self.assertEqual(side['pressure'], [[1.0, 20]])
        counts = side['under_pressure']
        self.assertEqual(counts['raid_candidate_near_new_life'], 1)
        self.assertEqual(counts['deep_continuous_3s'], 1)
        self.assertEqual(counts['deploy_new_life'], 1)
        for changed in [REQUEST.replace('candidate=3', 'candidate=4'),
                        REQUEST.replace('bot=2', 'bot=7'),
                        REQUEST.replace('frame=300', 'frame=1080')]:
            counts = team_a([(5, changed), (5, OK)], {2: body(), 3: body()})['whole']
            self.assertEqual(counts['raid_candidate_ok'], 0)

    def test_gaps_deaths_and_teleports_break_sustained_depth(self):
        rows = body()
        for changed in (rows[:4]+rows[5:], rows[:4]+body(life=2)[4:],
                        rows[:4]+body((FAR[0]+12, FAR[1], FAR[2]))[4:]):
            counts = team_a([(5, OK)], {2: changed})['whole']
            self.assertEqual(counts['deep_continuous_3s'], 0)
        for lines in ([], [(5, OK.replace('ok=1', 'ok=0'))], [(2, OK)]):
            self.assertEqual(team_a(lines, {2: rows})['whole']['deploy_new_life'], 0)
        ambiguous = rows[:1]+body(life=2)[1:]
        self.assertEqual(team_a([(5, OK)], {2: ambiguous})['whole']['deploy_new_life'], 0)

    def test_flag_samples_use_map_coordinates_not_slot_or_fixed_index(self):
        with tempfile.TemporaryDirectory() as root:
            path = Path(root)/'trace.csv'
            data = ('sec,flag,owner,fx,fy,fz,team\n'
                    '0,7,1,-197.79,64.7,-528.64,2\n'
                    '0,8,0,-196.30,64.6,-400.93,1\n'
                    '0,9,1,-184.62,59.3,-283.32,2\n'
                    '0,nan,nan,nan,nan,nan,1\n')
            path.write_text(data, encoding='utf8')
            flags, ids = flag_samples(path)
            self.assertEqual(ids, {7: 'A', 8: 'B', 9: 'C'})
            self.assertEqual(flags['C'][1], [(0, 1)])
            path.write_text(data+'1,7,1,-196.30,64.6,-400.93,2\n', encoding='utf8')
            with self.assertRaises(ValueError):
                flag_samples(path)

    def test_neutral_and_missing_flags_are_not_enemy_captures(self):
        self.assertEqual(list(ownership([(0, 1), (.25, 0), (.5, 1), (2, 2)])),
                         [(0, 0, 1, 0), (.5, .5, 1, 1), (2, 2, 2, 0)])
        flags = {'C': (FAR, [(0, 1), (.25, 0), (.5, 2), (.75, 2)])}
        self.assertEqual(team_a([], flags=flags)['whole']['held_enemy_flag_3s'], 0)

    def test_default_near_stable_flag_requires_both_log_and_track(self):
        flags = {'C': (FAR, [(t, 1 if t < .5 else 2) for t in TIMES.values()])}
        rear = 'policy: rear_arrival bot=2 team=2 frame=300 mate=-1 depth=0.8 default_near=4'
        lines = [(5, rear), (5, OK.replace('mate=3', 'mate=-1'))]
        observed = team_a(lines, {2: body()}, flags)['whole']
        self.assertEqual(observed['held_enemy_flag_3s'], 1)
        self.assertEqual(observed['default_near_held_nonhome_flag'], 1)
        for events in [lines[:1], lines[1:], [(5, REQUEST), *lines],
                       [(5, rear.replace('near=4', 'near=3')), lines[1]]]:
            self.assertEqual(team_a(events, {2: body()}, flags)['whole']['default_near_held_nonhome_flag'], 0)
        self.assertEqual(team_a(lines, {2: body(B)}, flags)['whole']['near_held_nonhome_flag'], 0)

    def test_entity_link_requires_matching_owner_team_drop_and_inventory(self):
        attempt = 'beacon: attempt b=2 raid=1 team=2'
        debit = 'countergear: debit drop=300 owner=2 team=2 kind=beacon before=1 left=0'
        link = 'countergear: link drop=300 owner=2 team=2 kind=beacon'
        counts = team_a([(4, attempt), (5, debit), (8, link), (9, link)], {2: body()})['whole']
        self.assertEqual(counts['raid_beacon_entity_links'], 1)
        self.assertEqual(counts['linked_placer_deep'], 1)
        for changed in [link.replace('owner=2', 'owner=3'), link.replace('team=2', 'team=1'),
                        link.replace('300', '301'), link.replace('beacon', 'TUGS')]:
            self.assertFalse(team_a([(5, debit), (6, changed)])['whole']['beacon_entity_links'])
        self.assertFalse(team_a([(5, debit.replace('left=0', 'left=1')), (6, link)])['whole']['beacon_entity_links'])

    def test_plan_needs_same_goal_and_team_hold_beyond_capture_message(self):
        flags = {'C': (FAR, [(t, 1 if t < 6 else 2) for t in TIMES.values()])}
        lines = [(3, 'guerrilla: plan team=2 squad=4 goal=4 frame=180'),
                 (5, 'guerrilla: anchor team=2 squad=4 goal=4 frame=300 b=2'),
                 (6, 'guerrilla: capture team=2 squad=4 goal=4 frame=360')]
        result = team_a(lines, {2: body()}, flags)['whole']
        self.assertEqual(result['guerrilla_anchor_deep'], 1)
        self.assertEqual(result['guerrilla_capture_enemy_held_3s'], 1)
        end = (5, 'guerrilla: end team=2 squad=4 goal=4 frame=300 reason=lost')
        for changed in (lines[1:], [lines[0], end, lines[2]]):
            counts = team_a(changed, flags=flags)['whole']
            self.assertEqual(counts['guerrilla_capture_enemy_held_3s'], 0)


if __name__ == '__main__':
    unittest.main()
