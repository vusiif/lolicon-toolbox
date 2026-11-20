"""Frozen, serial, no-retry chat-completions experiments on observed damage.

prepare is offline and never reads credentials. run requires explicit execution
and the exact frozen call cap. Provider parameters are explicit, not inferred.
"""
import argparse
import hashlib
import json
import math
import os
from pathlib import Path
import re
import time
import urllib.error
import urllib.parse
import urllib.request

import agy_result
import bridge
import common
import observed_bridge as observed
import reply_evaluation

SOURCES = ('api_experiment.py', 'agy_result.py', 'reply_evaluation.py', 'observed_bridge.py',
           'batch_bridge.py', 'bridge.py', 'common.py', 'run.py')
TERMINAL = {'accepted', 'fallback', 'failed_http'}
MAX_RESPONSE_BYTES = 16 * 1024 * 1024


def write(path, value):
    path = Path(path)
    path.parent.mkdir(parents=True, exist_ok=True)
    with path.open('x', encoding='utf-8') as stream:
        json.dump(value, stream, ensure_ascii=False, indent=2, allow_nan=False)


def no_secrets(value):
    if isinstance(value, dict):
        for key, item in value.items():
            if key.lower() in {'api_key', 'apikey', 'authorization', 'password', 'secret', 'access_token', 'headers'}:
                raise ValueError('Credentials and custom headers are not experiment parameters')
            no_secrets(item)
    elif isinstance(value, list):
        for item in value:
            no_secrets(item)
    elif isinstance(value, float) and not math.isfinite(value):
        raise ValueError('Nonfinite parameter')


def validate_spec(spec):
    required = {'endpoint', 'key_env', 'timeout_seconds', 'max_calls', 'variants', 'cases'}
    if not isinstance(spec, dict) or set(spec) != required:
        raise ValueError('Spec must contain exactly ' + ', '.join(sorted(required)))
    url = urllib.parse.urlsplit(spec['endpoint'])
    if (url.scheme != 'https' and not (url.scheme == 'http' and url.hostname in {'localhost', '127.0.0.1', '::1'})) or not url.hostname or url.username or url.password or url.query or url.fragment:
        raise ValueError('Use an explicit HTTPS endpoint without credentials/query/fragment (HTTP loopback allowed for local tests)')
    if not re.fullmatch(r'[A-Za-z_][A-Za-z0-9_]*', spec['key_env']):
        raise ValueError('Invalid key environment variable name')
    if type(spec['timeout_seconds']) not in (int, float) or not 0 < spec['timeout_seconds'] <= 3600:
        raise ValueError('timeout_seconds must be in (0, 3600]')
    if type(spec['max_calls']) is not int or spec['max_calls'] < 1:
        raise ValueError('max_calls must be positive')
    if not isinstance(spec['variants'], list) or not spec['variants'] or not isinstance(spec['cases'], list) or not spec['cases']:
        raise ValueError('Nonempty variants/cases required')
    for kind, fields in (('variants', {'id', 'model', 'parameters'}), ('cases', {'id', 'case', 'job_index'})):
        ids = set()
        for item in spec[kind]:
            if not isinstance(item, dict) or set(item) != fields or not re.fullmatch(r'[A-Za-z0-9_-]+', item['id']) or item['id'] in ids:
                raise ValueError('Invalid or duplicate ' + kind + ' entry')
            ids.add(item['id'])
    if len(spec['cases']) * len(spec['variants']) != spec['max_calls']:
        raise ValueError('max_calls must equal the paired case/variant count')
    for variant in spec['variants']:
        params = variant['parameters']
        if not isinstance(variant['model'], str) or not variant['model'].strip() or not isinstance(params, dict):
            raise ValueError('Model and explicit parameters required')
        if {'model', 'messages', 'stream', 'n'} & set(params):
            raise ValueError('Reserved request parameter overridden')
        caps = [key for key in ('max_tokens', 'max_completion_tokens') if key in params]
        if len(caps) != 1 or type(params[caps[0]]) is not int or params[caps[0]] <= 0:
            raise ValueError('Choose one explicit positive output token cap supported by the provider')
        no_secrets(params)
    for case in spec['cases']:
        if type(case['job_index']) is not int or case['job_index'] < 0 or not isinstance(case['case'], str):
            raise ValueError('Case path and nonnegative job_index required')


def prepare(spec_path, out):
    spec_path, out = Path(spec_path).resolve(), Path(out).resolve()
    observed.fresh(out)
    spec = observed.load(spec_path)
    validate_spec(spec)
    out.mkdir(parents=True)
    exports, tasks = [], []
    for case in spec['cases']:
        source = (spec_path.parent / case['case']).resolve()
        export = out / 'cases' / case['id']
        observed.export(source, export, case['job_index'])
        exports.append({'id': case['id'], 'export': str(export), 'index': case['job_index']})
    count = len(spec['variants'])
    for round_ in range(count):
        for n, case in enumerate(exports):
            variant = spec['variants'][(round_ + n) % count]
            request = observed.load(Path(case['export']) / 'public/request.json')
            body = {'model': variant['model'], 'messages': request['messages'], 'stream': False, **variant['parameters']}
            task_id = case['id'] + '--' + variant['id']
            write(out / 'requests' / (task_id + '.json'), body)
            tasks.append({'id': task_id, 'case': case['id'], 'variant': variant['id'], 'export': case['export'],
                          'index': case['index'], 'body': 'requests/' + task_id + '.json'})
    files = {p.relative_to(out).as_posix(): bridge.digest(p) for p in sorted(out.rglob('*')) if p.is_file()}
    plan = dict(version=1, transport='chat-completions-json', endpoint=spec['endpoint'], key_env=spec['key_env'],
                timeout_seconds=spec['timeout_seconds'], max_calls=spec['max_calls'], retries=0, concurrency=1,
                completion_policy='Only exactly one stop-finished choice with valid listed complete picks, no tools/refusal; no API error/length recovery.',
                credential_policy='Key read only at explicit execution from the named process environment; never in artifacts.',
                selection_policy='Explicit cases; caller must preserve author/duplicate group isolation and record data-sharing scope before a real run.',
                sources={name: bridge.digest(Path(__file__).parent / name) for name in SOURCES},
                tool_sha256=bridge.digest(common.BUILD / 'LossyGbkTool.exe'), files=files, tasks=tasks)
    write(out / 'plan.json', plan)
    (out / 'plan.sha256').write_text(bridge.digest(out / 'plan.json') + '\n', encoding='ascii')
    return {'status': 'prepared_offline', 'planned_calls': len(tasks), 'network_calls': 0, 'credentials_read': False}


def verify(out):
    out = Path(out).resolve()
    if bridge.digest(out / 'plan.json') != (out / 'plan.sha256').read_text(encoding='ascii').strip():
        raise ValueError('Frozen plan changed')
    plan = observed.load(out / 'plan.json')
    for relative, digest in plan['files'].items():
        if bridge.digest(out / relative) != digest:
            raise ValueError('Frozen input changed: ' + relative)
    for name, digest in plan['sources'].items():
        if bridge.digest(Path(__file__).parent / name) != digest:
            raise ValueError('Frozen source changed: ' + name)
    if bridge.digest(common.BUILD / 'LossyGbkTool.exe') != plan['tool_sha256']:
        raise ValueError('Frozen native tool changed')
    return plan


def classify(envelope, choices):
    if not isinstance(envelope, dict) or envelope.get('error'):
        return {'action': 'fallback', 'reason': 'provider_error_or_invalid_envelope'}
    values = envelope.get('choices')
    if not isinstance(values, list) or len(values) != 1 or not isinstance(values[0], dict):
        return {'action': 'fallback', 'reason': 'expected_single_choice'}
    choice = values[0]
    if choice.get('index', 0) != 0 or choice.get('finish_reason') != 'stop':
        return {'action': 'fallback', 'reason': 'non_stop_finish', 'finish_reason': choice.get('finish_reason')}
    message = choice.get('message')
    if not isinstance(message, dict) or message.get('tool_calls') or message.get('function_call') or message.get('refusal'):
        return {'action': 'fallback', 'reason': 'tools_refusal_or_invalid_message'}
    result = agy_result.inspect({'status': 'SUCCESS', 'response': message.get('content')}, choices)
    return {'action': result.action, 'reason': result.reason, 'picks': result.picks, 'finish_reason': 'stop'}


class NoRedirect(urllib.request.HTTPRedirectHandler):
    def redirect_request(self, req, fp, code, msg, headers, newurl):
        # A plan freezes one endpoint. Do not forward credentials or issue a
        # second billed request through an implicit redirect.
        return None


def send(endpoint, body, key, timeout):
    start = time.monotonic()
    request = urllib.request.Request(endpoint, data=json.dumps(body, ensure_ascii=False, allow_nan=False).encode('utf-8'),
        headers={'Content-Type': 'application/json', 'Accept': 'application/json', 'Authorization': 'Bearer ' + key}, method='POST')
    with urllib.request.build_opener(NoRedirect()).open(request, timeout=timeout) as response:
        chunks, size = [], 0
        while True:
            # The socket timeout bounds each blocking operation; the elapsed
            # deadline is additionally checked between reads. One blocked read
            # may overshoot that deadline. Neither establishes server cancel.
            if time.monotonic() - start > timeout:
                raise TimeoutError('Response deadline')
            chunk = response.read1(min(65536, MAX_RESPONSE_BYTES + 1 - size))
            if time.monotonic() - start > timeout:
                raise TimeoutError('Response deadline')
            if not chunk:
                return b''.join(chunks)
            chunks.append(chunk)
            size += len(chunk)
            if size > MAX_RESPONSE_BYTES:
                raise ValueError('Response exceeded local size limit')


def report(out):
    out = Path(out).resolve()
    plan = verify(out)
    rows, profiles = [], {}
    for task in plan['tasks']:
        path = out / 'results' / task['id'] / 'state.json'
        state = observed.load(path) if path.exists() else {'status': 'not_started'}
        export = Path(task['export'])
        job = bridge.jobs({'damaged': export / 'private/doc/damaged.txt'})[task['index']]
        baseline = common.read(export / 'baseline/repaired.txt')
        truth = common.read(export / 'private/case/ground_truth.txt')
        after = common.read(out / 'results' / task['id'] / 'guarded/repaired.txt') if state['status'] == 'accepted' else baseline
        ids = list(job['ids'].values())
        row = dict(id=task['id'], variant=task['variant'], status=state['status'], slots=len(ids),
                   local=sum(baseline[i] == truth[i] for i in ids), after=sum(after[i] == truth[i] for i in ids),
                   fixed=sum(baseline[i] != truth[i] and after[i] == truth[i] for i in ids),
                   regressed=sum(baseline[i] == truth[i] and after[i] != truth[i] for i in ids),
                   usage=state.get('usage'), elapsed_seconds=state.get('elapsed_seconds'),
                   finish_reason=state.get('intake', {}).get('finish_reason'), reported_model=state.get('reported_model'),
                   reason=state.get('intake', {}).get('reason', state.get('reason')))
        rows.append(row)
        profile = profiles.setdefault(task['variant'], {key: 0 for key in ('slots', 'local', 'after', 'fixed', 'regressed', 'accepted', 'fallback', 'pending')})
        for key in ('slots', 'local', 'after', 'fixed', 'regressed'):
            profile[key] += row[key]
        profile['accepted' if state['status'] == 'accepted' else 'fallback' if state['status'] in TERMINAL else 'pending'] += 1
    result = dict(status='complete' if all(r['status'] in TERMINAL for r in rows) else 'incomplete',
                  metric='Requested P slots; known failures retain actual native baseline. Pending counts are explicit; incomplete reports are not final accuracy.',
                  attempts_reserved=sum((out / 'results' / t['id'] / 'attempt.json').exists() for t in plan['tasks']),
                  max_calls=plan['max_calls'], profiles=profiles, rows=rows)
    # Reports are derived, unlike immutable attempts and states.
    (out / 'summary.json').write_text(json.dumps(result, ensure_ascii=False, indent=2), encoding='utf-8')
    return result


def run(out, max_calls, *, execute=False):
    if not execute:
        raise ValueError('Live execution requires --execute')
    out = Path(out).resolve()
    plan = verify(out)
    if max_calls != plan['max_calls']:
        raise ValueError('Call cap must match the frozen plan exactly')
    for task in plan['tasks']:
        directory = out / 'results' / task['id']
        if directory.exists() and (not (directory / 'state.json').exists() or observed.load(directory / 'state.json')['status'] not in TERMINAL):
            raise ValueError('Unresolved previous attempt; diagnose it before any further request')
    remaining = [t for t in plan['tasks'] if not (out / 'results' / t['id']).exists()]
    if not remaining:
        return report(out)
    key = os.environ.get(plan['key_env'])
    if not key or any(c in key for c in '\r\n'):
        raise ValueError('Missing or invalid API key in the named process environment')
    for task in remaining:
        directory = out / 'results' / task['id']
        directory.mkdir(parents=True, exist_ok=False)
        write(directory / 'attempt.json', dict(status='reserved', body_sha256=bridge.digest(out / task['body']), retries=0))
        start = time.monotonic()
        body = observed.load(out / task['body'])
        state = {'status': 'attention', 'reason': 'completion_unknown'}
        stop = False
        try:
            raw = send(plan['endpoint'], body, key, plan['timeout_seconds'])
            write(directory / 'response-meta.json', dict(sha256=hashlib.sha256(raw).hexdigest(), bytes=len(raw)))
            text = raw.decode('utf-8-sig')
            if key in text:
                # Do not put an echoed credential in an artifact or score a
                # rewritten candidate response as if it were the actual reply.
                state = {'status': 'fallback', 'reason': 'credential_echo_response_withheld'}
            else:
                try:
                    envelope = json.loads(text)
                except (ValueError, RecursionError):
                    envelope = None
                write(directory / 'response.json', envelope)
                choices = json.loads(body['messages'][1]['content'])['choices']
                intake = classify(envelope, choices)
                state = dict(status='fallback', intake=intake, usage=envelope.get('usage') if isinstance(envelope, dict) else None,
                             reported_model=envelope.get('model') if isinstance(envelope, dict) else None)
                if intake['action'] == 'accept':
                    metrics = reply_evaluation.evaluate(Path(task['export']) / 'private/case', task['index'], intake['picks'], directory / 'guarded', 'direct-api')
                    state.update(status='accepted', metrics=metrics)
        except urllib.error.HTTPError as error:
            state = dict(status='failed_http', reason='http_error', http_status=error.code, billing='unknown')
            error.close()
            stop = True
        except (OSError, ValueError, RuntimeError, RecursionError, KeyError, TypeError, IndexError):
            # No exception text/response body: it can contain provider data or
            # credentials. A timeout does not prove the remote work stopped.
            state = dict(status='attention', reason='transport_or_application_requires_diagnosis', billing='unknown')
            stop = True
        state['elapsed_seconds'] = round(time.monotonic() - start, 6)
        write(directory / 'state.json', state)
        if stop:
            break
    return report(out)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    sub = parser.add_subparsers(dest='action', required=True)
    p = sub.add_parser('prepare')
    p.add_argument('--spec', type=Path, required=True)
    p.add_argument('--out', type=Path, required=True)
    for action in ('verify', 'report', 'run'):
        p = sub.add_parser(action)
        p.add_argument('--out', type=Path, required=True)
        if action == 'run':
            p.add_argument('--execute', action='store_true')
            p.add_argument('--max-calls', type=int, required=True)
    args = parser.parse_args()
    try:
        if args.action == 'prepare':
            result = prepare(args.spec, args.out)
        elif args.action == 'verify':
            plan = verify(args.out)
            result = dict(status='frozen_inputs_verified', planned_calls=len(plan['tasks']), network_calls=0, credentials_read=False)
        elif args.action == 'report':
            result = report(args.out)
        else:
            result = run(args.out, args.max_calls, execute=args.execute)
        print(json.dumps({k: v for k, v in result.items() if k != 'rows'}, ensure_ascii=False))
    except (ValueError, OSError, KeyError, TypeError) as error:
        # Validation messages contain local paths but never key values.
        parser.exit(2, type(error).__name__ + ': ' + str(error) + '\n')


if __name__ == '__main__':
    main()
