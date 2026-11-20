"""No-retry SSE receiver with incremental private artifacts and degeneration checks.

Estimates never stop generation. A repeated-reasoning result requires attention
and must stop the caller's remaining queue; it must not be retried automatically.
Cancellation is observed between reads/frames (or at the socket timeout).
"""
import json
from pathlib import Path
import urllib.request
import urllib.error


class ReasoningGuard:
    WINDOW = 16384
    MINIMUM = 8192
    CHECK_STEP = 1024
    MINIMUM_COPIES = 12

    def __init__(self):
        self.tail = ''
        self.total = self.next_check = 0
        self.repeated = False

    def append(self, text):
        self.total += len(text)
        self.tail = (self.tail + text)[-self.WINDOW:]
        if self.repeated or self.total < self.MINIMUM or self.total < self.next_check:
            return self.repeated
        self.next_check = self.total + self.CHECK_STEP
        copies, redundant, maximum = {}, 0, 0
        for line in self.tail.split('\n')[1:-1]:
            line = line.strip()
            if not 48 <= len(line) <= 1024:
                continue
            copies[line] = copies.get(line, 0) + 1
            maximum = max(maximum, copies[line])
            if copies[line] > 1:
                redundant += len(line)
        self.repeated = maximum >= self.MINIMUM_COPIES and redundant >= 1024 and redundant * 5 >= len(self.tail)
        return self.repeated


def receive(chunks, directory, cancelled=lambda: False):
    """Consume bytes once; keep text as it arrives, including on interruption.

    No request, credential or headers are written. The caller still validates
    the final JSON and applies byte guards. Received reasoning is never an answer.
    """
    directory = Path(directory)
    directory.mkdir(parents=True, exist_ok=True)
    guard, buffer, answer, usage = ReasoningGuard(), b'', '', None
    finish = response_id = model = None
    status, error_type, reasoning_characters, http_status = 'interrupted', None, 0, None
    iterator = iter(chunks)
    with (directory / 'thinking.txt').open('x', encoding='utf-8', newline='') as thought_file, \
            (directory / 'answer.txt').open('x', encoding='utf-8', newline='') as answer_file:
        try:
            done = False
            while not done:
                if cancelled():
                    status = 'cancelled'
                    break
                try:
                    chunk = next(iterator)
                except StopIteration:
                    break
                buffer = (buffer + chunk).replace(b'\r\n', b'\n')
                if len(buffer) > 1024 * 1024:
                    raise ValueError('Oversized stream frame')
                while b'\n\n' in buffer:
                    if cancelled():
                        status, done = 'cancelled', True
                        break
                    event, buffer = buffer.split(b'\n\n', 1)
                    parts = [line[5:].lstrip(b' ') for line in event.split(b'\n') if line.startswith(b'data:')]
                    if not parts:
                        continue
                    data = b'\n'.join(parts)
                    if data.strip() == b'[DONE]':
                        done = True
                        break
                    value = json.loads(data)
                    if value.get('error'):
                        raise ValueError('Server stream error')
                    response_id = value.get('id') or response_id
                    model = value.get('model') or model
                    if isinstance(value.get('usage'), dict):
                        usage = value['usage']
                    for choice in value.get('choices') or []:
                        delta = choice.get('delta') or {}
                        thought, content = delta.get('reasoning_content') or '', delta.get('content') or ''
                        thought_file.write(thought)
                        answer_file.write(content)
                        reasoning_characters += len(thought)
                        answer += content
                        if len(answer.encode('utf-8')) > 1024 * 1024:
                            raise ValueError('Oversized answer')
                        finish = choice.get('finish_reason') or finish
                        if guard.append(thought) and not answer.strip():
                            status, done = 'repeated_reasoning', True
                            break
                    if done:
                        break
                # A normal stop/crash no longer loses all preceding model text.
                thought_file.flush()
                answer_file.flush()
        except Exception as error:
            error_type = type(error).__name__  # never stringify bodies/credentials
            code = getattr(error, 'code', None)
            if isinstance(code, int):
                http_status = code
            if isinstance(error, urllib.error.HTTPError):
                error.close()
        finally:
            close = getattr(iterator, 'close', None)
            if close:
                try:
                    close()  # exits the HTTP owner outside its active read operation
                except Exception as error:
                    error_type = error_type or type(error).__name__
    if status == 'interrupted' and error_type is None and finish:
        status = 'completed'
    result = dict(status=status, finish_reason=finish, response_id=response_id, model=model,
                  usage=usage, reasoning_characters=reasoning_characters, answer_characters=len(answer),
                  error_type=error_type, http_status=http_status, content=answer)
    # A stopped transport cannot prove server cancellation or zero billing.
    metadata = {k: v for k, v in result.items() if k != 'content'}
    metadata['server_cancellation_confirmed'] = False
    (directory / 'state.json').write_text(json.dumps(metadata, ensure_ascii=False, indent=2), encoding='utf-8')
    return result


class _NoRedirect(urllib.request.HTTPRedirectHandler):
    def redirect_request(self, req, fp, code, msg, headers, newurl):
        return None


def send(endpoint, body, key, directory, cancelled=lambda: False, socket_timeout=120, allow_large_mixed=False):
    """One explicitly initiated request, always streaming; never retries."""
    if cancelled():
        return dict(status='cancelled', content='', usage=None)
    # Mirror the product's mixed-task planner. Large reading context is fine;
    # hundreds of simultaneous P/U guesses require an explicit experiment.
    try:
        context = json.loads(body.get('messages', [])[-1]['content'])
    except (ValueError, TypeError, KeyError, IndexError):
        context = {}
    if isinstance(context, dict) and context.get('task') == 'lossy_gbk_units':
        units = context.get('units', [])
        uncertain = sum(u.get('length', u.get('max', 0)) for u in units)
        if not allow_large_mixed and (len(units) > 8 or uncertain > 24):
            return dict(status='task_too_large', content='', usage=None,
                        reason='Split mixed partial/lost repair targets before sending. No request was made.')
    wire = json.dumps({**body, 'stream': True}, ensure_ascii=False, allow_nan=False).encode('utf-8')
    request = urllib.request.Request(endpoint, data=wire, method='POST', headers={
        'Authorization': 'Bearer ' + key, 'Content-Type': 'application/json', 'Accept': 'text/event-stream'})

    def chunks():
        with urllib.request.build_opener(_NoRedirect()).open(request, timeout=socket_timeout) as response:
            if 'text/event-stream' not in (response.headers.get('Content-Type') or ''):
                raise ValueError('Expected a stream')
            while chunk := response.read1(65536):
                yield chunk
    return receive(chunks(), directory, cancelled)


def run_serial(jobs, worker):
    """Stop queued work on cancellation, repetition or unknown completion."""
    results = []
    for job in jobs:
        result = worker(job)
        results.append(result)
        if result['status'] != 'completed':
            break
    return results
