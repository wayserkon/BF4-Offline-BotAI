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
    def test_raid_gap_separates_rejection_from_observed_new_body(self):
        previous = [(1, 2, 1, B)]
        failed = [(5, REQUEST), (5, OK.replace('ok=1', 'ok=0'))]
        passed = [(5, REQUEST), (5, OK)]
        result = team_a(failed, {2: previous})['raid_choices'][0]
        self.assertEqual(result['gap_to_failure_s'], 4)
        self.assertNotIn('gap_to_body_s', result)
        landed = team_a(passed, {2: previous+body(life=2)[1:]})['raid_choices'][0]
        self.assertEqual(landed['gap_to_body_s'], 4.25)
        self.assertNotIn('gap_to_failure_s', landed)
        self.assertNotIn('gap_to_failure_s', team_a(failed, {})['raid_choices'][0])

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

    def test_dispatch_frame_is_authoritative_and_legacy_logs_still_work(self):
        stamped = OK+' squad=4 frame=300'
        result = team_a([(5, REQUEST), (5, stamped)], {2: body(B), 3: body(B)})
        self.assertEqual(result['whole']['deploy_stamped'], 1)
        self.assertEqual(result['whole']['raid_near_continuous_3s'], 1)
        self.assertEqual(result['whole']['deep_continuous_3s'], 0)
        self.assertEqual(result['raid_choices'][0]['result'], 'near')
        self.assertEqual(result['raid_choices'][0]['distance_m'], 0)
        for changed in [stamped.replace('frame=300', 'frame=301'), stamped.replace('squad=4', 'squad=1')]:
            result = team_a([(5, REQUEST), (5, changed)], {2: body(), 3: body()})
            self.assertEqual(result['raid_choices'][0]['result'], 'unmatched')
            self.assertEqual(result['whole']['raid_candidate_ok'], 0)
        for frame in (270, 900):
            result = team_a([(5, OK+' frame='+str(frame))], {2: body()})
            self.assertEqual(result['whole']['deploy_new_life'], 0)
        self.assertEqual(team_a([(5, OK)], {2: body()})['whole']['deploy_new_life'], 1)

    def test_retries_defaults_and_other_choices_are_not_successful_relays(self):
        fallback = OK.replace('mate=3', 'mate=-1')
        lines = [(5, REQUEST), (5, fallback.replace('ok=1', 'ok=0')),
                 (6, REQUEST.replace('300', '360')), (6, fallback),
                 (7, REQUEST.replace('300', '420').replace('candidate=3', 'candidate=6')), (7, OK)]
        result = team_a(lines)
        self.assertEqual([r['result'] for r in result['raid_choices']], ['failed', 'fallback', 'not_selected'])
        counts = result['whole']
        self.assertEqual(counts['raid_selected'], 2)
        self.assertEqual(counts['raid_candidate_ok'], 0)
        self.assertEqual(counts['raid_failed'], 1)
        self.assertEqual(counts['raid_fallback'], 1)
        self.assertEqual(counts['raid_not_selected'], 1)

    def test_track_gaps_exclude_initial_spawns_team_changes_and_ambiguous_failures(self):
        failed = OK.replace('ok=1', 'ok=0')
        events = [(2, failed), (3, failed), (5, OK)]
        previous = [(2, 2, 1, B)]
        result = team_a(events, {2: previous+body(life=2)})['infantry_gaps_s']
        self.assertEqual(result['failed_attempt']['samples'], 1)
        self.assertEqual(result['failed_attempt']['median'], 1)
        self.assertEqual(result['new_life']['median'], 3)
        for initial in ([], [(2, 1, 1, B)]):
            result = team_a(events, {2: initial+body(life=2)})['infantry_gaps_s']
            self.assertEqual(result['failed_attempt']['samples'], 0)
            self.assertEqual(result['new_life']['samples'], 0)

    def test_legacy_beacon_without_team_cannot_be_attributed(self):
        lines = [(4, 'beacon: attempt b=2 flag=4'), (5, 'beacon: review b=2 before=1 left=0 used=1')]
        result = team_a(lines, {2: body()})['whole']
        self.assertEqual(result['beacon_attempts'], 0)
        self.assertEqual(result['beacon_inventory_decreased'], 0)

    def test_enemy_exclusion_is_planar_and_unobserved_enemies_do_not_count_as_clear(self):
        near = body((FAR[0]+24, FAR[1]+6, FAR[2]), team=1)
        edge = body((FAR[0]+25, FAR[1], FAR[2]), team=1)
        result = team_a([(5, 'siege: wave team=2')], {2: body(), 3: near[:3]+edge[4:]})
        record, = result['pressure_tracks']
        self.assertEqual(record['enemy_unknown'], 1)
        self.assertEqual(record['enemy_within_25m'], 3)
        self.assertEqual(record['longest_clear_s'], 2.25)
        self.assertIsNone(record['squad_dispatches'])
        self.assertEqual(result['whole']['guerrilla_candidate'], 0)

    def test_pressure_visits_split_and_count_only_other_members_of_the_same_squad(self):
        lines = [(5.5, 'lanes: choice=1 b=3 team=2 squad=4'), (6, 'siege: wave team=2'),
                 (6.25, OK+' squad=4 frame=375'), (6.5, OK+' squad=5 frame=390'),
                 (6.75, OK.replace('bot=2', 'bot=3')+' squad=4 frame=405')]
        result = team_a(lines, {3: body()[:8]+body(life=2)[8:]})
        first, last = result['pressure_tracks']
        self.assertEqual(first['start'], 6)
        self.assertEqual(first['squad_dispatches'], 1)
        self.assertIsNone(last['lane_squad'])
        self.assertIsNone(last['squad_dispatches'])
        old, = team_a(lines[:2]+[(6.25, OK)], {3: body()})['pressure_tracks']
        self.assertIsNone(old['squad_dispatches'])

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
