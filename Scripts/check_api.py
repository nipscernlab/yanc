#!/usr/bin/env python3
"""check_api.py <yanc> [-- <compiler and sources>]: yanc's own tests of its API

The conformance cases of the laboratory's standard (tests/conformance) are the
same for every program. Here is what section 19 of the standard leaves to each
one: the limits at the limit and one past it, the versioned manifest against the
one the code makes, the examples and their schemas, the catalogue of errors
(docs/ERRORS.md) against the reasons in the code, the command line and the call
record.

After `--` comes the command that builds yanc, with no -o: with it the deadline
and the size of an output are tested too, on builds with other limits, since no
API of yanc is slow or long. Says what does not match and exits 1; 0 when all does.
"""
import json
import os
import re
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')
RECORD = ['time', 'level', 'id', 'method', 'outcome', 'status', 'reason', 'duration_us', 'trace_id',
          'span_id', 'parent_span_id', 'client', 'replayed', 'message']
problems, checks = [], 0
seen = set()                    # every (status, reason) that came back


def check(ok, what):
    global checks
    checks += 1
    if not ok:
        problems.append(what)


def run(args, data=b'', **env):
    clean = {k: v for k, v in os.environ.items() if not k.startswith('YANC_')}
    return subprocess.run(args, input=data, capture_output=True, timeout=60, env={**clean, **env})


def session(yanc, lines, **env):
    done = run([yanc, 'serve', '--stdio'], b''.join(line + b'\n' for line in lines), **env)
    found = [json.loads(line) for line in done.stdout.split(b'\n')[:-1]]
    check(done.returncode == 0 and len(found) == len(lines), f'{len(lines)} lines got {len(found)} responses, exit {done.returncode}')
    for one in found:
        reason_of(one)
    return found, done.stderr.decode('utf-8').splitlines()


def request(method, params=None, ident=1):
    return json.dumps({'jsonrpc': '2.0', 'id': ident, 'method': method, 'params': params or {}}).encode()


def reason_of(message):
    data = message.get('error', {}).get('data')
    if data:
        seen.add((data['status'], data['reason']))
    return data['reason'] if data else 'ok'


def limits(yanc, manifest):
    limit = manifest['capabilities']['limits']
    call = request('yanc.list_apis')
    size, depth, ident = limit['max_request_bytes'], limit['max_nesting_depth'], limit['max_id_string_bytes']

    def nested(levels):          # the request and params are two of them
        return call.replace(b'"params": {}', b'"params": {"a": ' + b'[' * (levels - 2) + b']' * (levels - 2) + b'}')
    lines = [call.ljust(size), call.ljust(size + 1), call.ljust(size) + b'\r', b'x' * (4 * size), call,
             nested(depth), nested(depth + 1),
             request('yanc.list_apis', ident='i' * ident), request('yanc.list_apis', ident='i' * (ident + 1)),
             request('yanc.list_apis', ident='\u00e9' * (ident // 2)), request('yanc.list_apis', ident='\u00e9' * (ident // 2) + 'i')]
    wanted = ['ok', 'REQUEST_TOO_LARGE', 'ok', 'REQUEST_TOO_LARGE', 'ok', 'UNKNOWN_FIELD', 'NESTING_TOO_DEEP',
              'ok', 'INVALID_ID', 'ok', 'INVALID_ID']
    found, _ = session(yanc, lines)
    got = [reason_of(one) for one in found]
    check(got == wanted, f'the limits: {got}, not {wanted}')
    # the largest request there is, all of it wrong: the error stays small
    many = b'{"jsonrpc":"2.0","id":1,"method":"yanc.manifest","params":{%s}}' % b','.join(b'"%06d":1' % i for i in range(90000))
    found, _ = session(yanc, [many, many.replace(b'"000001"', b'"000000"')])
    got = [reason_of(one) for one in found]
    check(got == ['UNKNOWN_FIELD', 'DUPLICATE_MEMBER'], f'a request with 90000 unknown parameters: {got}')
    check(all(len(json.dumps(one)) < 65536 for one in found), 'an error grew with the request')
    check(found[0]['error']['data']['details'][-1].get('omitted') == 90000 - 15, 'the details left out are not counted')


KEYWORDS = {'type', 'properties', 'required', 'additionalProperties', 'items', 'enum', '$ref', 'description'}
TYPES = {'object': dict, 'array': list, 'string': str, 'boolean': bool, 'null': type(None)}


def fits(value, schema, defs, where):
    """JSON Schema 2020-12, with the keywords yanc's schemas have: any other is a problem."""
    check(set(schema) <= KEYWORDS, f'{where}: this test does not know {set(schema) - KEYWORDS}')
    if '$ref' in schema:
        fits(value, defs[schema['$ref'].removeprefix('#/$defs/')], defs, where)
    kinds = schema.get('type', [])
    kinds = kinds if isinstance(kinds, list) else [kinds]
    check(not kinds or any(isinstance(value, TYPES[k]) if k in TYPES else k == 'integer' and type(value) is int for k in kinds),
          f'{where}: not of the type {kinds}')
    check('enum' not in schema or value in schema['enum'], f'{where}: not one of {schema.get("enum")}')
    if isinstance(value, dict):
        rules = schema.get('properties', {})
        check(set(schema.get('required', [])) <= set(value), f'{where}: a required member is missing')
        check(schema.get('additionalProperties', True) or set(value) <= set(rules), f'{where}: a member its schema does not have')
        for name in set(rules) & set(value):
            fits(value[name], rules[name], defs, f'{where}/{name}')
    if isinstance(value, list) and 'items' in schema:
        for i, one in enumerate(value):
            fits(one, schema['items'], defs, f'{where}/{i}')


def without(value, pointers):
    value = json.loads(json.dumps(value))
    for pointer in pointers:
        *path, last = pointer.split('/')[1:]
        inside = value
        for name in path:
            inside = inside[name]
        del inside[last]
    return value


def examples(yanc, manifest):
    for api in manifest['apis']:
        found, _ = session(yanc, [request(api['name'], one['params']) for one in api['examples']])
        for one, message in zip(api['examples'], found):
            where = f"{api['name']}: {one['description']}"
            fits(one['params'], api['params'], manifest['$defs'], where)
            if 'error' in one:
                data = message.get('error', {}).get('data', {})
                check({k: data.get(k) for k in ('status', 'reason')} == one['error'], f'{where}: not the error it says')
                check(one['error'] in api['errors'], f'{where}: an error the API does not declare')
            elif 'result' not in message:
                check(False, f'{where}: gave {reason_of(message)}')
            else:
                data = message['result']['data']
                check(without(data, one['vary']) == without(one['result'], one['vary']), f'{where}: not the result it says')
                fits(data, api['result'], manifest['$defs'], where)


def catalogue(manifest):
    """docs/ERRORS.md: a section a status, and in it a row a reason."""
    with open(os.path.join(ROOT, 'docs', 'ERRORS.md'), encoding='utf-8') as f:
        text = f.read()
    said, section, sections = {}, None, []
    for line in text.splitlines():
        if line.startswith('## '):
            section = line[3:].strip()
            sections.append(section)
        row = re.match(r'\| `([A-Z0-9_]+)` \|', line)
        if row:
            said[row[1]] = section
    errors = manifest['errors']
    wanted = {one['reason']: one['status'] for one in errors['reasons']}
    wanted.update(dict.fromkeys(errors['warnings'], 'Warnings'))
    check(said == wanted, f'docs/ERRORS.md and the code differ: {sorted(set(said.items()) ^ set(wanted.items()))}')
    check(sections == [one['status'] for one in errors['statuses']] + ['Warnings'], 'docs/ERRORS.md: a section for each status, in order')


def command_line(yanc):
    call, listing = [yanc, 'call'], 'yanc.list_apis'
    for args, data, code in (
            ([listing], b'', 0), ([listing, '{}'], b'', 0), ([listing, '-'], b'{\n}\n', 0), ([listing, '-'], b'\xef\xbb\xbf{}\r\n', 0),
            ([listing, '-'], b'', 10), ([listing, '{'], b'', 10), ([listing, '-'], b' ' * 3000000, 16),
            (['yanc.nothing'], b'', 11), (['a"b\\\u00e9'], b'', 11), ([listing, '[]'], b'', 10),
            ([listing, '{"_meta":{"idempotency_key":"8e03978e-40d5-43e8-bc93-6894a57f9324"}}'], b'', 19)):
        done = run(call + args, data)
        lines = done.stdout.split(b'\n')
        check(done.returncode == code and len(lines) == 2 and lines[1] == b'', f'yanc call {args}: exit {done.returncode}, not {code}')
        message = json.loads(lines[0])
        reason_of(message)
        check(('result' in message) == (code == 0), f'yanc call {args}: the response and the exit code differ')
    for args in (['call'], ['call', 'a', '{}', 'b'], ['serve'], ['serve', '--http'], ['manifest', 'x']):
        done = run([yanc, *args])
        check(done.returncode == 2 and not done.stdout and done.stderr, f'yanc {args}: not a usage error')
    for name in ('YANC_LOG', 'YANC_LOG_FORMAT'):
        done = run([yanc, 'call', listing], **{name: 'loud'})
        check(done.returncode == 2 and not done.stdout and name.encode() in done.stderr, f'{name}=loud is not refused')


def call_record(yanc):
    secret = 'only-in-the-parameters'
    lines = [request('yanc.list_apis', {'_meta': {'client': {'name': 'test', 'version': '1'},
                                                  'traceparent': '00-' + 'a' * 32 + '-' + 'b' * 16 + '-01'}}, 'x'),
             request('yanc.describe', {'api': secret}), b'{', b'']
    found, log = session(yanc, lines, YANC_LOG_FORMAT='json')
    records = [json.loads(line) for line in log]
    check([list(one) for one in records] == [RECORD] * 4, 'the call record: one a line, with the members of section 16 in order')
    check([(r['id'], r['outcome'], r['reason']) for r in records]
          == [('x', 'ok', None), (1, 'error', 'API_NOT_FOUND'), (None, 'error', 'PARSE_ERROR'), (None, 'error', 'PARSE_ERROR')], 'the call record: outcomes')
    first = records[0]
    check((first['trace_id'], first['parent_span_id'], first['client']) == ('a' * 32, 'b' * 16, {'name': 'test', 'version': '1'}), 'the call record: the caller')
    metas = [one['result']['meta'] if 'result' in one else one['error']['data']['meta'] for one in found]
    check([(m['trace_id'], m['span_id']) for m in metas] == [(r['trace_id'], r['span_id']) for r in records], 'the call record: not the identifiers of `meta`')
    check(len({r['span_id'] for r in records}) == 4, 'a span_id is repeated')
    _, text = session(yanc, lines)
    check(len(text) == 4 and all(re.match(r'time="[^"]*Z" level="info" id=', one) for one in text) and 'client="test/1"' in text[0], 'the call record as text')
    check(secret not in ''.join(log + text), 'the call record holds a parameter')
    _, trace = session(yanc, lines, YANC_LOG='trace')
    check(len(trace) == 12 and secret in ''.join(trace), 'YANC_LOG=trace: the messages')


def other_limits(build, yanc):
    """The deadline and the size of an output, on builds with other limits."""
    found, _ = session(yanc, [request('yanc.list_apis')])
    size = len(json.dumps(found[0]['result']['data'], separators=(',', ':')))
    with tempfile.TemporaryDirectory() as folder:
        def made(name, define):
            path = os.path.join(folder, name + ('.exe' if os.name == 'nt' else ''))
            done = subprocess.run([*build, '-D' + define, '-o', path], capture_output=True, text=True)
            return path if done.returncode == 0 else done.stderr
        wanted = {'late': ('API_TIMEOUT_MS=0', 'TIMEOUT'), 'fits': (f'API_MAX_OUTPUT_BYTES={size}', 'ok'),
                  'long': (f'API_MAX_OUTPUT_BYTES={size - 1}', 'RESPONSE_TOO_LARGE')}
        with ThreadPoolExecutor(3) as pool:
            paths = list(pool.map(lambda name: made(name, wanted[name][0]), wanted))
        for (define, reason), path in zip(wanted.values(), paths):
            if not os.path.exists(path):
                check(False, f'{define}: yanc was not built: {path[-300:]}')
                continue
            message = session(path, [request('yanc.list_apis')])[0][0]
            check(reason_of(message) == reason, f'{define}: {reason_of(message)}, not {reason}')
            if reason == 'RESPONSE_TOO_LARGE':
                detail = message['error']['data']['details'][0]
                check((detail['limit'], detail['actual']) == (size - 1, size), f'{define}: {detail}')


def main():
    args = sys.argv[1:]
    build = args[args.index('--') + 1:] if '--' in args else []
    if not args or args[0] == '--':
        sys.exit(__doc__)
    yanc = os.path.abspath(args[0])
    written = run([yanc, 'manifest'])
    manifest = json.loads(written.stdout)
    with open(os.path.join(ROOT, 'docs', 'manifest.json'), 'rb') as f:
        check(f.read().replace(b'\r\n', b'\n') == written.stdout, 'docs/manifest.json is not what `yanc manifest` writes: write it again')
    check(session(yanc, [request('yanc.manifest')])[0][0]['result']['data'] == manifest, 'yanc.manifest and `yanc manifest` differ')
    limits(yanc, manifest)
    examples(yanc, manifest)
    catalogue(manifest)
    command_line(yanc)
    call_record(yanc)
    if build:
        other_limits(build, yanc)
    declared = {(one['status'], one['reason']) for one in manifest['errors']['reasons']}
    check(seen <= declared, f'not in the catalogue: {seen - declared}')
    for one in problems:
        print('check_api:', one)
    print(f'check_api: {checks - len(problems)} of {checks} checks passed')
    sys.exit(1 if problems else 0)


if __name__ == '__main__':
    main()
