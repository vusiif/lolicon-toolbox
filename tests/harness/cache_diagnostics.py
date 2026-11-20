"""Offline attribution of AGY cached replies and guarded actual outputs.

Reference text is used only for diagnostics after acceptance. No model calls,
parameter tuning, damage regeneration or response rewriting occur here.
"""
import argparse
from collections import Counter
import json
from pathlib import Path

import agy_result
import bridge
import common
import observed_bridge as observed


def attribute(choices, truth, before, after, picks=None):
    """One disjoint reason per final wrong slot; no fabricated model answers."""
    if set(choices) != set(truth) or set(truth) != set(before) or set(before) != set(after):
        raise ValueError('Slot sets differ')
    if picks is not None:
        agy_result.validate_picks({'picks': picks}, choices)
    counts = Counter(slots=len(truth))
    for slot, char in truth.items():
        available = char in choices[slot]
        counts['truth_in_choices' if available else 'truth_outside_choices'] += 1
        counts['local_right'] += before[slot] == char
        counts['actual_right'] += after[slot] == char
        counts['fixed'] += before[slot] != char and after[slot] == char
        counts['regressed'] += before[slot] == char and after[slot] != char
        if picks is not None:
            counts['answered_slots'] += 1
            counts['proposed_right'] += picks[slot] == char
            counts['proposed_changed_by_guard'] += picks[slot] != after[slot]
        if after[slot] == char:
            continue
        if not available:
            reason = 'wrong_truth_outside_choices'
        elif picks is None:
            reason = 'wrong_in_choices_no_accepted_reply'
        elif picks[slot] != after[slot]:
            reason = 'wrong_in_choices_proposal_withdrawn'
        else:
            reason = 'wrong_in_choices_model_choice'
        counts[reason] += 1
    assert counts['slots'] - counts['actual_right'] == sum(value for key, value in counts.items() if key.startswith('wrong_'))
    assert counts['actual_right'] - counts['local_right'] == counts['fixed'] - counts['regressed']
    return dict(counts)


def analyze(manifest_path, out):
    manifest_path, out = Path(manifest_path).resolve(), Path(out).resolve()
    observed.fresh(out)
    manifest = observed.load(manifest_path)
    rows, profiles, jobs = [], {}, {}
    source_hashes = {str(manifest_path): bridge.digest(manifest_path)}
    for dataset in manifest['datasets']:
        root = (manifest_path.parent / dataset['directory']).resolve()
        plan = observed.load(root / 'plan.json')
        source_hashes[str(root / 'plan.json')] = bridge.digest(root / 'plan.json')
        for task in plan['tasks']:
            source = Path(task['out'])
            observed.verify_case(source / 'private/case')
            request = observed.load(source / 'public/request.json')
            damaged = source / 'private/doc/damaged.txt'
            cache_key = bridge.digest(damaged)
            if cache_key not in jobs:
                jobs[cache_key] = bridge.jobs({'damaged': damaged})
            job = jobs[cache_key][task['index']]
            if request != {'messages': job['messages']}:
                raise ValueError('Cached request differs from damaged input')
            raw = source / 'private/response-raw.json'
            envelope = observed.load(raw)
            choices = json.loads(request['messages'][1]['content'])['choices']
            schema = observed.load(source / 'public/reply-schema.json') if task.get('schema') else None
            intake = agy_result.inspect(envelope, choices, schema_mode=task.get('schema', False), expected_schema=schema,
                                        allow_recovery=True, terminal_confirmed=True)
            before = common.read(source / 'baseline/repaired.txt')
            truth_text = common.read(source / 'private/case/ground_truth.txt')
            picks, actual = None, before
            if intake.action in ('accept', 'recoverable'):
                target = ((manifest_path.parent / dataset['guarded_results']).resolve() / task['id']
                          if dataset.get('guarded_results') else source / 'guarded-result')
                actual = common.read(target / 'repaired.txt')
                accepted = {int(k): v for k, v in observed.load(target / 'open-accepted-picks.json').items()}
                if not set(accepted) <= set(job['ids'].values()) or len(before) != len(actual) or any(actual[i] != accepted.get(i, char) for i, char in enumerate(before)):
                    raise ValueError('Guarded output differs outside accepted changes')
                picks = intake.picks
                source_hashes[str(target / 'repaired.txt')] = bridge.digest(target / 'repaired.txt')
            counts = attribute(choices, {k: truth_text[i] for k, i in job['ids'].items()},
                               {k: before[i] for k, i in job['ids'].items()}, {k: actual[i] for k, i in job['ids'].items()}, picks)
            row = dict(dataset=dataset['id'], id=task['id'], window=task.get('window', task['id']),
                       model=task.get('model', 'unknown'), schema=task.get('schema', False), intake=intake.action, reason=intake.reason,
                       backend_status=envelope.get('status'), denied_tools=bool(envelope.get('denied_actions')),
                       request_sha256=bridge.digest(source / 'public/request.json'), raw_sha256=bridge.digest(raw), counts=counts)
            rows.append(row)
            source_hashes[str(raw)] = row['raw_sha256']
            key = dataset['id'] + '/' + row['model'] + ('/schema' if row['schema'] else '/plain')
            profile = profiles.setdefault(key, {'calls': 0, 'counts': Counter(), 'intake': Counter(), 'failure_reasons': Counter()})
            profile['calls'] += 1
            profile['counts'].update(counts)
            profile['intake'][intake.action] += 1
            if picks is None:
                profile['failure_reasons'][intake.reason] += 1
    result = dict(status='complete', network_calls=0, cached_calls=len(rows), profiles=profiles, rows=rows, source_sha256=source_hashes,
        limitations='Repeated windows/configurations are not independent documents. Summaries remain per dataset/profile. Candidate availability is a local closed-list ceiling, not a measured model result. Validation errors are diagnostic only; no retuning or retries. Reference/model-memory caveats remain.')
    out.mkdir(parents=True)
    bridge.write_json(out / 'analysis.json', result)
    lines = ['# Cached error attribution', '', result['limitations'], '',
             '| Dataset/profile | Slots | Correct | Wrong: truth outside choices | Wrong: no reply | Wrong: withdrawn | Wrong: model choice |',
             '|---|---:|---:|---:|---:|---:|---:|']
    for key, profile in profiles.items():
        count = profile['counts']
        lines.append('| ' + ' | '.join(map(str, [key, *[count[k] for k in ('slots', 'actual_right', 'wrong_truth_outside_choices', 'wrong_in_choices_no_accepted_reply', 'wrong_in_choices_proposal_withdrawn', 'wrong_in_choices_model_choice')]])) + ' |')
    (out / 'SUMMARY.md').write_text('\n'.join(lines) + '\n', encoding='utf-8')
    return {'status': 'complete', 'cached_calls': len(rows), 'profiles': len(profiles), 'network_calls': 0}


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--manifest', type=Path, required=True)
    parser.add_argument('--out', type=Path, required=True)
    args = parser.parse_args()
    print(json.dumps(analyze(args.manifest, args.out)))
