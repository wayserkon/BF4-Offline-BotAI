"""Audit infantry zoom requests in a trial log, one JSON object per directory.

Use log.begin, live.log and the previous log if rotated, as in probe_foothold.
Ranges are the logged distances at decision time, with inclusive lower bounds.
Counts ending in 'choices' count each decision once. Trigger samples are
logged button edges/changes, not bullets or a complete record of every frame.
An update must match the same bot, choice, request and accepted trigger frame.
Observed sight stages come only from the separate, automatic-weapon cadence
log. It has no frame key, so these observations cannot be joined to buttons.
"""
import argparse
from collections import Counter
import json
import math
from pathlib import Path

if __package__:
    from .metro_flanks import META, segment
else:
    from metro_flanks import META, segment


def bucket(distance):
    if not math.isfinite(distance) or distance < 4:
        raise ValueError('invalid zoom choice range')
    return '4-12' if distance < 12 else '12-25' if distance < 25 else '25+'


def bit(fields, name):
    if fields[name] not in ('0', '1'):
        raise ValueError(name)
    return int(fields[name])


def unit(fields, name):
    value = float(fields[name])
    if not 0 <= value <= 1:
        raise ValueError(name)
    return value


def audit(lines):
    ranges = {name: Counter() for name in ('4-12', '12-25', '25+')}
    ads = Counter(unknown=0, hip=0, raising=0, ads=0, invalid=0)
    issues, active = Counter(), {}
    seen, completed = set(), set()
    for _, text in lines:
        if text.startswith('cadence: b='):
            phase = dict(META.findall(text)).get('ads')
            ads[{'0': 'unknown', '1': 'hip', '2': 'raising', '3': 'ads'}.get(phase, 'invalid')] += 1
        if not text.startswith('zoom: '):
            continue
        kind = text[6:].split(' ', 1)[0]
        a = dict(META.findall(text))
        try:
            bot, frame = int(a['b']), int(a['frame'])
            if bot < 0 or frame < 0:
                raise ValueError('negative bot or frame')
            want = bit(a, 'want')
            if kind == 'choice':
                row = ranges[bucket(float(a['range']))]
                prior, p = unit(a, 'prior'), unit(a, 'p')
                if bot in active and frame <= active[bot][0]:
                    issues['duplicate_or_old_choice'] += 1
                    continue
                row.update(choices=1, zoom_choices=want, prior=prior, p=p)
                active[bot] = frame, want, row, set(), set()
                continue
            if kind not in ('input', 'result'):
                raise ValueError('unknown event')
            start = int(a['choice'])
            if bot not in active or active[bot][:2] != (start, want) or frame < start:
                issues['unmatched_'+kind] += 1
                continue
            _, _, row, flags, triggers = active[bot]
            key = bot, frame
            if kind == 'input':
                trigger, sent, ok = (bit(a, k) for k in ('trigger', 'sent', 'ok'))
                before, after = float(a['before']), float(a['after'])
                if not math.isfinite(before+after):
                    raise ValueError('invalid level')
                if key in seen:
                    issues['duplicate_input'] += 1
                    continue
                seen.add(key)
                if 'input' not in flags:
                    row['input_choices'] += 1
                    flags.add('input')
                if not ok or sent != want or abs(before) > .01 or abs(after-want) > .01:
                    row['rejected_samples'] += 1
                    continue
                if 'accepted' not in flags:
                    row.update(accepted_choices=1, zoom_accepted_choices=want)
                    flags.add('accepted')
                if trigger:
                    if not triggers:
                        row.update(trigger_choices=1, zoom_trigger_choices=want)
                    triggers.add(frame)
                    row.update(trigger_samples=1, zoom_trigger_samples=want)
            else:
                direct = bit(a, 'direct')
                unit(a, 'reward')
                if frame not in triggers:
                    issues['update_without_accepted_trigger'] += 1
                    continue
                if key in completed:
                    issues['duplicate_result'] += 1
                    continue
                completed.add(key)
                if 'learn' not in flags:
                    row['learned_choices'] += 1
                    flags.add('learn')
                row.update(updates=1, zoom_updates=want, direct_updates=direct,
                           indirect_updates=1-direct)
        except (KeyError, ValueError):
            issues['invalid_event'] += 1

    rows = list(ranges.values())
    ranges['all'] = sum(rows, Counter())
    for name, counts in ranges.items():
        n = counts['choices']
        out = {k: counts[k] for k in (
            'choices', 'zoom_choices', 'input_choices', 'accepted_choices', 'zoom_accepted_choices',
            'rejected_samples', 'trigger_choices', 'zoom_trigger_choices', 'trigger_samples',
            'zoom_trigger_samples', 'learned_choices', 'updates', 'zoom_updates',
            'direct_updates', 'indirect_updates')}
        out['missing_input_choices'] = n-counts['input_choices']
        out['unconfirmed_choices'] = counts['input_choices']-counts['accepted_choices']
        out['prior_mean'] = round(counts['prior']/n, 4) if n else None
        out['probability_mean'] = round(counts['p']/n, 4) if n else None
        ranges[name] = out
    total = ranges.pop('all')
    coverage = 'unobserved' if not total['choices'] else (
        'partial' if issues or total['accepted_choices'] < total['choices'] or
        total['rejected_samples'] else 'all_choices_sampled')
    return dict(input_coverage=coverage, all=total, ranges_m=ranges, issues=issues,
                cadence_sight=ads)


def analyze(folder, current=None):
    return dict(name=folder.name, **audit(segment(folder, current)))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('folders', type=Path, nargs='+')
    parser.add_argument('--current-log', type=Path, help='Only for a recording in progress')
    args = parser.parse_args()
    for directory in args.folders:
        print(json.dumps(analyze(directory, args.current_log), allow_nan=False))
