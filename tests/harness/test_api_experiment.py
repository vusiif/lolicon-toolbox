"""Offline contract and native-application tests; never calls an API."""
import copy
import json
import os
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch
import urllib.error

import api_experiment as api
import common
from test_reply_evaluation import fixture


class ApiExperimentTests(unittest.TestCase):
    def setUp(self):
        base = common.ROOT / '.sandbox-test'
        base.mkdir(exist_ok=True)
        temp = tempfile.TemporaryDirectory(prefix='api-experiment-', dir=base)
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        fixture(self.root / 'observed', bytes.fromhex('E4 B8 B0 AE'))
        self.spec = dict(endpoint='https://example.invalid/v1/chat/completions', key_env='HARNESS_TEST_KEY', timeout_seconds=2,
            max_calls=2, variants=[dict(id='default', model='test', parameters={'max_tokens': 100}),
                                  dict(id='explicit', model='test', parameters={'max_tokens': 100, 'reasoning_effort': 'high'})],
            cases=[dict(id='ambiguous', case='observed', job_index=0)])
        self.spec_path, self.out = self.root / 'spec.json', self.root / 'run'

    def prepare(self):
        api.write(self.spec_path, self.spec)
        with patch.object(api, 'send', side_effect=AssertionError('Offline preparation accessed network')), patch.object(api.os.environ, 'get', side_effect=AssertionError('Offline preparation read environment')):
            result = api.prepare(self.spec_path, self.out)
            plan = api.verify(self.out)
        self.assertEqual(result['network_calls'], 0)
        return plan

    @staticmethod
    def response(body, finish='stop'):
        choices = json.loads(body['messages'][1]['content'])['choices']
        picks = {k: v[0] for k, v in choices.items()}
        return json.dumps(dict(model='reported', choices=[dict(index=0, finish_reason=finish, message={'content': json.dumps({'picks': picks})})],
                               usage={'prompt_tokens': 5, 'completion_tokens': 3, 'total_tokens': 8})).encode()

    def execute(self, sender):
        with patch.dict(os.environ, {'HARNESS_TEST_KEY': 'test-secret-never-log'}), patch.object(api, 'send', side_effect=sender) as mocked:
            result = api.run(self.out, 2, execute=True)
        return result, mocked.call_count

    def test_offline_prepare_preserves_real_damage_and_explicit_parameters(self):
        plan = self.prepare()
        self.assertEqual(plan['retries'], 0)
        self.assertEqual((self.out / 'cases/ambiguous/private/case/damaged.txt').read_bytes(), (self.root / 'observed/damaged.txt').read_bytes())
        bodies = [api.observed.load(self.out / t['body']) for t in plan['tasks']]
        self.assertEqual(bodies[0]['messages'], bodies[1]['messages'])
        self.assertNotIn('reasoning_effort', bodies[0])
        self.assertEqual(bodies[1]['reasoning_effort'], 'high')
        self.assertNotIn('thinking', bodies[1])
        self.assertNotIn('authorization', json.dumps(bodies).lower())

    def test_explicit_execution_and_cap_required_before_key_access(self):
        self.prepare()
        with patch.object(api.os.environ, 'get', side_effect=AssertionError('Premature key read')):
            with self.assertRaises(ValueError):
                api.run(self.out, 2)
            with self.assertRaises(ValueError):
                api.run(self.out, 3, execute=True)

    def test_native_mock_pipeline_and_completed_tasks_never_resent(self):
        self.prepare()
        result, count = self.execute(lambda endpoint, body, key, timeout: self.response(body))
        self.assertEqual(count, 2)
        self.assertEqual(result['status'], 'complete')
        self.assertTrue(all(r['status'] == 'accepted' and r['reported_model'] == 'reported' for r in result['rows']))
        for path in (self.out / 'results').glob('*/guarded/metrics.json'):
            self.assertEqual(api.observed.load(path)['unrequested_changes'], 0)
        with patch.object(api, 'send', side_effect=AssertionError('Completed request resent')), patch.object(api.os.environ, 'get', side_effect=AssertionError('Unnecessary credential read')):
            self.assertEqual(api.run(self.out, 2, execute=True)['attempts_reserved'], 2)

    def test_timeout_stops_queue_and_blocks_unknown_attempt_on_resume(self):
        self.prepare()
        result, count = self.execute(TimeoutError('test-secret-never-log'))
        self.assertEqual(count, 1)
        self.assertEqual(result['status'], 'incomplete')
        self.assertEqual([r['status'] for r in result['rows']], ['attention', 'not_started'])
        with patch.object(api, 'send', side_effect=AssertionError('Unknown request retried')):
            with self.assertRaises(ValueError):
                api.run(self.out, 2, execute=True)
        self.assertFalse(any('test-secret-never-log' in p.read_text(encoding='utf-8') for p in (self.out / 'results').rglob('*.json')))

    def test_http_auth_error_stops_without_retry_or_error_body_logging(self):
        self.prepare()
        error = urllib.error.HTTPError('https://example.invalid', 401, 'test-secret-never-log', {}, None)
        result, count = self.execute(error)
        self.assertEqual(count, 1)
        self.assertEqual(result['rows'][0]['status'], 'failed_http')
        self.assertEqual(result['rows'][1]['status'], 'not_started')
        self.assertFalse(any('test-secret-never-log' in p.read_text(encoding='utf-8') for p in (self.out / 'results').rglob('*.json')))

    def test_length_finished_payload_falls_back_even_if_choices_are_valid(self):
        self.prepare()
        result, count = self.execute(lambda endpoint, body, key, timeout: self.response(body, 'length'))
        self.assertEqual(count, 2)
        self.assertTrue(all(r['status'] == 'fallback' and r['after'] == r['local'] for r in result['rows']))

    def test_credential_echo_is_withheld(self):
        self.prepare()
        result, _ = self.execute(lambda *args: b'{"echo":"test-secret-never-log"}')
        self.assertTrue(all(r['status'] == 'fallback' for r in result['rows']))
        self.assertFalse(list((self.out / 'results').rglob('response.json')))
        self.assertFalse(any('test-secret-never-log' in p.read_text(encoding='utf-8') for p in (self.out / 'results').rglob('*.json')))

    def test_frozen_request_and_reference_tampering_rejected(self):
        plan = self.prepare()
        path = self.out / plan['tasks'][0]['body']
        path.write_bytes(path.read_bytes() + b' ')
        with self.assertRaises(ValueError):
            api.verify(self.out)
        path.write_bytes(path.read_bytes()[:-1])
        truth = self.out / 'cases/ambiguous/private/case/ground_truth.txt'
        truth.write_bytes(truth.read_bytes() + b' ')
        with self.assertRaises(ValueError):
            api.verify(self.out)

    def test_invalid_profiles_and_secrets_rejected(self):
        mutations = [('endpoint', 'https://host/path?key=secret'), ('endpoint', 'http://remote.example/v1'),
                     ('endpoint', 'https://user:secret@host/v1'), ('max_calls', 3)]
        for key, value in mutations:
            spec = copy.deepcopy(self.spec)
            spec[key] = value
            with self.assertRaises(ValueError):
                api.validate_spec(spec)
        for params in ({'max_tokens': 1, 'stream': True}, {'max_tokens': 1, 'headers': {'Authorization': 'secret'}},
                       {'max_tokens': 0}, {'max_tokens': 1, 'max_completion_tokens': 1}):
            spec = copy.deepcopy(self.spec)
            spec['variants'][0]['parameters'] = params
            with self.assertRaises(ValueError):
                api.validate_spec(spec)

    def test_wire_request_and_redirect_policy(self):
        class Response:
            chunks = [b'{"choices":[]}', b'']
            def __enter__(self): return self
            def __exit__(self, *args): pass
            def read1(self, limit): return self.chunks.pop(0)
        with patch.object(api.urllib.request, 'build_opener') as build:
            build.return_value.open.return_value = Response()
            raw = api.send('https://example.invalid/v1/chat/completions', {'stream': False, 'messages': []}, 'private-test', 4)
        self.assertEqual(raw, b'{"choices":[]}')
        request = build.return_value.open.call_args.args[0]
        self.assertEqual(request.get_method(), 'POST')
        self.assertEqual(json.loads(request.data), {'stream': False, 'messages': []})
        self.assertEqual(request.get_header('Authorization'), 'Bearer private-test')
        self.assertIsInstance(build.call_args.args[0], api.NoRedirect)
        self.assertIsNone(api.NoRedirect().redirect_request(None, None, 307, '', {}, 'https://other.invalid'))

    def test_invalid_choices_and_tool_calls_cannot_enter_application(self):
        choices = {'1': '甲乙'}
        self.assertEqual(api.classify({'choices': []}, choices)['action'], 'fallback')
        for message in ({'content': '{"picks":{"1":"丙"}}'}, {'content': '{"picks":{"1":"甲"}}', 'tool_calls': [{}]},
                        {'content': '{"picks":{"1":"甲"}}', 'refusal': 'no'}, {'content': '{}{}'}):
            value = {'choices': [{'finish_reason': 'stop', 'message': message}]}
            self.assertEqual(api.classify(value, choices)['action'], 'fallback')


if __name__ == '__main__':
    unittest.main()
