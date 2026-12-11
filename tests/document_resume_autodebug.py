"""Exercise bounded continuation using the real browser, network and Win98 runner."""
import argparse
from collections import Counter
from contextlib import ExitStack
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
import shutil
import subprocess
import time
from tempfile import TemporaryDirectory
from threading import Thread

from PIL import Image, ImageChops

from document_gzip_autodebug import ROOT, Coordinator, Handler, PUBLISHER, atomic_text, queue, register

TOTAL = 2 * 1024 * 1024
SPLIT = 320 * 1024 + 7
TAG = '"document-version-1"'
TYPE = 'text/html; charset=utf-8'
HEAD = b'<link rel=stylesheet href=/style><body><h1>Continuation sample</h1><!--'
SEAM = b'--><p>Across the break &amp; still intact</p><!--'
END = b'--><p class=hide>Must not survive author CSS</p><p>The full document ends here</p>'
BODY = HEAD + b'x' * (SPLIT - 17 - len(HEAD)) + SEAM
BODY += b'x' * (TOTAL - len(BODY) - len(END)) + END
PARTIAL = 'Incomplete response body'
REJECTED = 'Document continuation rejected'
CASES = {
    '/reference': None,
    '/resume': None,
    '/weak': PARTIAL,
    '/untagged': PARTIAL,
    '/dual-tag': PARTIAL,
    '/policy': PARTIAL,
    '/tiny-prefix': PARTIAL,
    '/unsolicited': 'Unexpected partial document',
    '/wrong-range': REJECTED,
    '/wrong-total': REJECTED,
    '/changed': REJECTED,
    '/changed-type': REJECTED,
    '/full-200': REJECTED,
    '/redirect': REJECTED,
    '/gzip-tail': REJECTED,
    '/dual-length': REJECTED,
    '/short-tail': 'Document continuation incomplete',
}
GUEST_CASES = ('/reference', '/resume', '/weak', '/wrong-range', '/changed', '/full-200', '/short-tail')
PREFIX_ONLY = {'/weak', '/untagged', '/dual-tag', '/policy', '/tiny-prefix', '/unsolicited'}
GOOD = '''TBDEBUG 1
ON_FAILURE_SHOT failed
OPEN {url}
WAIT FIRST_PAINT 18000
WAIT COMPLETE 18000
LOG body-complete
ASSERT_VISIBLE "Across the break & still intact"
ASSERT_VISIBLE "The full document ends here"
ASSERT_ABSENT "Must not survive author CSS"
SHOT complete
OPEN {base}/next
WAIT FIRST_PAINT 12000
ASSERT_TEXT "Next page still works"
EXIT
'''
BAD = '''TBDEBUG 1
OPEN {url}
WAIT FIRST_PAINT 18000
EXIT
'''


class Origin(BaseHTTPRequestHandler):
    protocol_version = 'HTTP/1.1'

    def log_message(self, *_):
        pass

    def do_GET(self):
        path = self.path
        params = tuple(self.headers.get(h) for h in ('Range', 'If-Range', 'Accept-Encoding'))
        self.server.hits.append((path, params))
        headers = [('Content-Type', TYPE)]
        length, status = TOTAL, 200
        body = BODY[:SPLIT]
        if path in ('/next', '/style'):
            body = b'<p>Next page still works</p>' if path == '/next' else b'.hide { display: none; }'
            headers = [('Content-Type', TYPE if path == '/next' else 'text/css')]
            length = len(body)
        elif params[0]:
            assert params == (f'bytes={SPLIT}-{TOTAL-1}', TAG, 'identity'), params
            status, length, body = 206, TOTAL - SPLIT, BODY[SPLIT:]
            first = SPLIT - (path == '/wrong-range')
            total = TOTAL + (path == '/wrong-total')
            headers += [('Content-Range', f'bytes {first}-{TOTAL-1}/{total}'),
                        ('ETag', '"changed"' if path == '/changed' else TAG)]
            if path == '/changed-type':
                headers[0] = ('Content-Type', 'text/html; charset=gbk')
            elif path == '/full-200':
                status, length, body = 200, TOTAL, b''
                headers = [('Content-Type', TYPE), ('ETag', TAG)]
            elif path == '/redirect':
                status, length, body = 302, 0, b''
                headers = [('Location', '/next')]
            elif path == '/gzip-tail':
                headers.append(('Content-Encoding', 'gzip'))
            elif path == '/dual-length':
                headers.append(('Content-Length', str(length)))
            elif path == '/short-tail':
                body = body[:8000]
        else:
            assert path in CASES and params == (None, None, 'gzip, identity'), (path, params)
            if path != '/untagged':
                headers.append(('ETag', 'W/' + TAG if path == '/weak' else TAG))
            if path == '/reference':
                body = BODY
            elif path == '/dual-tag':
                headers.append(('ETag', TAG))
            elif path == '/policy':
                headers.append(('Content-Security-Policy', "default-src 'none'"))
            elif path == '/tiny-prefix':
                body = BODY[:6000]
            elif path == '/unsolicited':
                status, length, body = 206, 1024, b''
                headers.append(('Content-Range', f'bytes 0-1023/{TOTAL}'))
        self.send_response(status)
        for name, value in headers:
            self.send_header(name, value)
        self.send_header('Content-Length', str(length))
        self.send_header('Connection', 'close')
        self.end_headers()
        self.close_connection = True
        try:
            self.wfile.write(body)
        except (BrokenPipeError, ConnectionAbortedError, ConnectionResetError):
            pass


def check(exe, guest, all_guest):
    bind, device = ('192.168.64.1', 'win98-vm') if guest else ('127.0.0.1', 'desktop')
    with ExitStack() as stack:
        stage = Path(stack.enter_context(TemporaryDirectory(prefix='tb-document-resume-')))
        home = ROOT / 'build/auto-debug-vm-acceptance' if guest else stage / 'host'
        origin = stack.enter_context(ThreadingHTTPServer((bind, 0), Origin))
        origin.hits = []
        service = stack.enter_context(Coordinator((bind, 8089 if guest else 0), home))
        for server in (origin, service):
            Thread(target=server.serve_forever, daemon=True).start()
            stack.callback(server.shutdown)
        base = f'http://{bind}:{origin.server_port}'
        process, job, reference = None, None, None
        try:
            if not guest:
                runner = stage / 'runner'
                runner.mkdir()
                shutil.copyfile(ROOT / 'build/tbagent.exe', runner / 'tbagent.exe')
                register(home, device, bind, service.server_port, runner / 'AGENT.INI')
                process = subprocess.Popen([str(runner / 'tbagent.exe')], cwd=runner)
            for path in GUEST_CASES if guest and not all_guest else CASES:
                failure = CASES[path]
                script = stage / 'test.tbs'
                script.write_text((BAD if failure else GOOD).format(base=base, url=base+path), encoding='ascii')
                offset = len(origin.hits)
                job = Handler.find_job(home / device, queue(home, device, exe.resolve(), script, PUBLISHER, 8))
                result = job / 'result'
                print(path, job, flush=True)
                limit = time.monotonic() + 62
                while not (result / 'AGENT.LOG').is_file():
                    if time.monotonic() >= limit:
                        raise TimeoutError(job)
                    time.sleep(.2)
                report = (result / 'RESULT.TXT').read_text().splitlines()
                log = (result / 'DEBUG.LOG').read_text()
                hits = origin.hits[offset:]
                requests = Counter(name for name, _ in hits)
                if failure:
                    assert report == ['status=step_failed', 'line=3', 'screenshots=0'], (report, log, hits)
                    assert failure in log and 'NAV parsed ' not in log and 'NAV prepared ' not in log, log
                    assert requests == {path: 1 if path in PREFIX_ONLY else 2}, hits
                else:
                    assert report[0]=='status=ok', (report, log, hits)
                    assert f'bytes={TOTAL} total={TOTAL}' in log and 'NAV parsed ' in log, log
                    assert requests == {path: 1 if path=='/reference' else 2, '/style': 1, '/next': 1}, hits
                    if path == '/reference':
                        assert 'NAV resumed ' not in log, log
                    else:
                        assert f'NAV resumed offset={SPLIT} total={TOTAL}' in log, log
                    frame, = result.glob('*.bmp')
                    with Image.open(frame) as shot:
                        pixels = shot.convert('RGB').crop((24, 100, 1000, 718))
                    if path=='/reference':
                        reference = pixels
                    else:
                        assert not ImageChops.difference(reference, pixels).getbbox()
                print('PASS', path, flush=True)
        finally:
            if job is not None and not (job / 'result/AGENT.LOG').is_file():
                atomic_text(job / 'cancel', 'cancel\n')
            if process is not None and process.poll() is None:
                process.terminate()
                process.wait(timeout=8)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('exe', type=Path)
    parser.add_argument('--guest', action='store_true')
    parser.add_argument('--all-guest', action='store_true')
    args = parser.parse_args()
    check(args.exe, args.guest or args.all_guest, args.all_guest)
