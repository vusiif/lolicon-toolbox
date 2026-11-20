import json
from pathlib import Path
import tempfile
import unittest
import http.server
import threading
from unittest.mock import patch

from stream_receiver import ReasoningGuard, receive, run_serial, send


def event(thought='', answer='', finish=None, usage=None):
    value = {'id': 'fixture', 'model': 'fixture', 'choices': [
        {'delta': {'reasoning_content': thought, 'content': answer}, 'finish_reason': finish}]}
    if usage is not None:
        value['usage'] = usage
    return ('data: ' + json.dumps(value, ensure_ascii=False) + '\r\n\r\n').encode('utf-8')


class StreamReceiverTests(unittest.TestCase):
    def test_distinct_reasoning_does_not_hit_a_budget(self):
        guard = ReasoningGuard()
        for n in range(5000):
            self.assertFalse(guard.append(f'Candidate {n}: check the surviving byte and move to the next distinct slot.\n'))
        self.assertLessEqual(len(guard.tail), guard.WINDOW)

    def test_repeated_long_lines_before_answer_stop_queue(self):
        repeated = 'Repeatedly reconsider the same unresolved candidate without making any new decision.\n' * 300
        with tempfile.TemporaryDirectory() as temp:
            called = []
            def worker(job):
                called.append(job)
                return receive([event(thought=repeated)], Path(temp) / str(job))
            results = run_serial([1, 2, 3], worker)
            self.assertEqual(called, [1])
            self.assertEqual(results[0]['status'], 'repeated_reasoning')
            self.assertIn('Repeatedly', (Path(temp) / '1/thinking.txt').read_text())
            self.assertIsNone(results[0]['usage'])

    def test_repetition_in_a_final_answer_is_not_reasoning_failure(self):
        text = 'A repeated answer can be legitimate structured output.\n' * 300
        with tempfile.TemporaryDirectory() as temp:
            result = receive([event(answer=text, finish='stop')], temp)
            self.assertEqual(result['status'], 'completed')
            self.assertEqual(result['content'], text)

    def test_complete_answer_received_with_repetition_is_kept(self):
        repeated = 'Repeatedly reconsider the same unresolved candidate without making any new decision.\n' * 300
        with tempfile.TemporaryDirectory() as temp:
            result = receive([event(thought=repeated, answer='{"fills":{"1":"中"}}', finish='stop')], temp)
            self.assertEqual(result['status'], 'completed')
            self.assertEqual(json.loads(result['content'])['fills']['1'], '中')

    def test_utf8_boundaries_usage_and_partial_checkpoints(self):
        raw = event(thought='正在推敲候选字。', answer='{"fills":{"1":"中"}}', finish='stop', usage={'completion_tokens': 30}) + b'data: [DONE]\n\n'
        for width in [1, 7, len(raw)]:
            with tempfile.TemporaryDirectory() as temp:
                result = receive((raw[n:n + width] for n in range(0, len(raw), width)), temp)
                self.assertEqual(result['status'], 'completed')
                self.assertEqual(result['usage']['completion_tokens'], 30)
                self.assertEqual((Path(temp) / 'thinking.txt').read_text(), '正在推敲候选字。')

    def test_cancel_closes_owner_and_does_not_start_next_job(self):
        with tempfile.TemporaryDirectory() as temp:
            stopped, closed, calls = [False], [], []
            def chunks():
                try:
                    yield event(thought='first fragment')
                    stopped[0] = True
                    yield event(thought='not consumed')
                finally:
                    closed.append(True)
            def worker(job):
                calls.append(job)
                return receive(chunks(), Path(temp) / str(job), cancelled=lambda: stopped[0])
            result = run_serial([1, 2], worker)[0]
            self.assertEqual(result['status'], 'cancelled')
            self.assertEqual(calls, [1])
            self.assertEqual(closed, [True])
            self.assertEqual((Path(temp) / '1/thinking.txt').read_text(), 'first fragment')

    def test_transport_failure_preserves_received_data_without_retry(self):
        with tempfile.TemporaryDirectory() as temp:
            def broken():
                yield event(thought='received before the disconnect')
                self.assertIn('received', (Path(temp) / 'thinking.txt').read_text())
                raise OSError('simulated disconnect')
            result = receive(broken(), temp)
            self.assertEqual(result['status'], 'interrupted')
            self.assertEqual(result['error_type'], 'OSError')
            self.assertIn('disconnect', (Path(temp) / 'thinking.txt').read_text())
            self.assertIsNone(result['usage'])

    def test_http_error_is_one_request_and_does_not_store_auth(self):
        class Handler(http.server.BaseHTTPRequestHandler):
            calls = 0
            def do_POST(self):
                Handler.calls += 1
                body = json.loads(self.rfile.read(int(self.headers['Content-Length'])))
                self.server.observed_stream = body['stream']
                self.send_response(429); self.end_headers(); self.wfile.write(b'quota error')
            def log_message(self, *args):
                pass
        server = http.server.ThreadingHTTPServer(('127.0.0.1', 0), Handler)
        thread = threading.Thread(target=server.serve_forever, kwargs={'poll_interval': 0.01}, daemon=True)
        thread.start()
        try:
            with tempfile.TemporaryDirectory() as temp:
                result = send(f'http://127.0.0.1:{server.server_port}/chat/completions', {'model': 'test'}, 'test-only-secret', temp)
                self.assertEqual(result['status'], 'interrupted')
                self.assertEqual(result['http_status'], 429)
                self.assertEqual(Handler.calls, 1)
                self.assertTrue(server.observed_stream)
                for file in Path(temp).iterdir():
                    self.assertNotIn('test-only-secret', file.read_text())
        finally:
            server.shutdown(); server.server_close(); thread.join(timeout=1)

    def test_large_mixed_task_is_rejected_before_any_request(self):
        context = {'task': 'lossy_gbk_units', 'units': [{'id': str(n), 'length': 1} for n in range(200)]}
        body = {'messages': [{'role': 'user', 'content': json.dumps(context)}]}
        with tempfile.TemporaryDirectory() as temp, patch('urllib.request.build_opener', side_effect=AssertionError('No request allowed')):
            result = send('https://example.invalid', body, 'test-only-secret', temp)
            self.assertEqual(result['status'], 'task_too_large')
            self.assertEqual(list(Path(temp).iterdir()), [])


if __name__ == '__main__':
    unittest.main()
