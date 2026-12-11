"""Compare a direct public large page and a byte-for-byte local HTML replay."""
import argparse
from contextlib import ExitStack
import gzip
from hashlib import sha256
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
import re
import sys
from tempfile import TemporaryDirectory
from threading import Thread
import time

from PIL import Image, ImageChops

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools' / 'auto_debug'))
from server import Coordinator, Handler, PUBLISHER, atomic_text, queue

BIND = '192.168.64.1'
DEVICE = 'win98-vm'
PATH = '/lang_select.html'
# Application pacing, not an RTT or packet-loss simulation. For the saved
# 2,035,116-byte page these finish in ~41 s or exceed the 60 s read deadline.
PACED = {'/paced-complete': 48 * 1024, '/paced-deadline': 24 * 1024}
RESUME_PATH, RESUME_TAG = '/paced-resume', '"fixed-sqlite-replay"'
SCRIPT = '''TBDEBUG 1
ON_FAILURE_SHOT unavailable
OPEN {url}
WAIT FIRST_PAINT 125000
LOG large-first-paint
WAIT COMPLETE 30000
ASSERT_TEXT "Simple Select Processing"
SHOT finished
EXIT
'''


def compare(exe, html, css, direct, compressed=False, paced=False, socket_trace=False, direct_only=False, paced_resume=False):
    home = ROOT / 'build/auto-debug-vm-acceptance'
    data, style = html.read_bytes(), css.read_bytes()
    print(f'Saved HTML {len(data)} bytes; SHA-256 {sha256(data).hexdigest()}', flush=True)
    if (paced or paced_resume) and not 64 * PACED['/paced-deadline'] < len(data) < 49 * PACED['/paced-complete']:
        raise ValueError('paced mode requires a document between 1.5 MiB and ~2.3 MiB')
    hits, tails = [], []
    wire = gzip.compress(data, mtime=0) if compressed else b''

    class Replay(BaseHTTPRequestHandler):
        def log_message(self, *_):
            pass

        def do_GET(self):
            hits.append(self.path)
            encoded = False
            tagged = paced_resume and self.path == RESUME_PATH
            rate = PACED['/paced-deadline'] if tagged else PACED.get(self.path) if paced else None
            tail, status = None, 200
            if self.path == PATH or rate or (compressed and self.path == '/compressed'):
                encoded = self.path == '/compressed' and 'gzip' in self.headers.get('Accept-Encoding', '')
                body, kind = (wire if encoded else data), 'text/html; charset=utf-8'
                if tagged and self.headers.get('Range'):
                    suffix = re.fullmatch(rf'bytes=([1-9]\d*)-{len(data)-1}', self.headers['Range'])
                    assert suffix and self.headers.get('If-Range') == RESUME_TAG, dict(self.headers)
                    tail = int(suffix[1])
                    assert 1_200_000 < tail < len(data) and self.headers.get('Accept-Encoding')=='identity'
                    body, status = data[tail:], 206
                    tails.append(tail)
            elif self.path == '/sqlite.css':
                body, kind = style, 'text/css'
            elif self.path == '/images/sqlite370_banner.svg':
                # The current renderer does not decode this MIME. Keep that
                # fallback, without depending on a live third request.
                body, kind = b'', 'image/svg+xml'
            else:
                self.send_error(404)
                return
            self.send_response(status)
            self.send_header('Content-Type', kind)
            if tagged:
                self.send_header('ETag', RESUME_TAG)
            if tail is not None:
                self.send_header('Content-Range', f'bytes {tail}-{len(data)-1}/{len(data)}')
            if encoded:
                self.send_header('Content-Encoding', 'gzip')
            self.send_header('Content-Length', str(len(body)))
            self.end_headers()
            try:
                if rate:
                    start = time.monotonic()
                    view = memoryview(body)
                    for i in range(0, len(body), 16 * 1024):
                        delay = start + i / rate - time.monotonic()
                        if delay > 0:
                            time.sleep(delay)
                        self.wfile.write(view[i:i + 16 * 1024])
                else:
                    self.wfile.write(body)
            except (ConnectionAbortedError, ConnectionResetError, BrokenPipeError):
                pass

    with ExitStack() as stack:
        tmp = Path(stack.enter_context(TemporaryDirectory(prefix='tb-large-page-')))
        site = stack.enter_context(ThreadingHTTPServer((BIND, 0), Replay))
        service = stack.enter_context(Coordinator((BIND, 8089), home))
        for srv in (site, service):
            Thread(target=srv.serve_forever, daemon=True).start()
            stack.callback(srv.shutdown)
        cases = [] if direct_only else [('saved', f'http://{BIND}:{site.server_port}{PATH}')]
        if compressed:
            cases.append(('gzip', f'http://{BIND}:{site.server_port}/compressed'))
        if paced:
            cases += [(path[1:], f'http://{BIND}:{site.server_port}{path}') for path in PACED]
        if paced_resume:
            cases.append(('paced-resume', f'http://{BIND}:{site.server_port}{RESUME_PATH}'))
        identity_frame = None
        if direct or direct_only:
            cases.append(('origin', 'https://www.sqlite.org' + PATH))
        for label, url in cases:
            script = tmp / f'{label}.tbs'
            script.write_text(SCRIPT.format(url=url), encoding='ascii')
            job = Handler.find_job(home / DEVICE, queue(home, DEVICE, exe, script, PUBLISHER, 8))
            result = job / 'result'
            print(label, job, flush=True)
            try:
                end = time.monotonic() + 155
                while not (result / 'AGENT.LOG').is_file():
                    if time.monotonic() >= end:
                        raise TimeoutError(job)
                    time.sleep(.25)
                report = (result / 'RESULT.TXT').read_text().splitlines()
                log = (result / 'DEBUG.LOG').read_text()
                print(report, log, sep='\n', flush=True)
                if socket_trace and (label != 'origin' or 'NAV headers ' in log):
                    assert re.search(r'NAV socket tls=[01] rcvbuf=[1-9]\d* B', log), log
                if label == 'paced-deadline':
                    assert report[:2] == ['status=step_failed', 'line=4'], report
                    assert 'NAV headers ' in log and 'NAV parsed ' not in log and 'NAV received ' not in log, log
                    marks = [(int(ms), int(count)) for ms, count in re.findall(
                        rf'NAV body elapsed=(\d+) ms bytes=(\d+) total={len(data)}', log)]
                    assert marks and 45_000 < marks[-1][0] <= 65_000 and marks[-1][1] < len(data), marks
                    truncated = re.search(rf'Download timed out \(([1-9]\d*)/{len(data)} bytes\)', log)
                    failure = re.search(r'^(\d+) ms step \d+ failure line 4', log, re.M)
                    assert truncated and marks[-1][1] <= int(truncated[1]) < len(data), log
                    assert failure and 59_000 <= int(failure[1]) < 68_000, log
                    assert hits.count('/sqlite.css') == 2 + int(compressed), hits
                    print('PASS: paced response crossed the whole-body deadline without publishing partial HTML')
                elif label != 'origin':
                    assert report[0] == 'status=ok', (report, hits)
                    assert re.search(rf'NAV received elapsed=\d+ ms bytes={len(data)} total={len(data)}', log), log
                    assert 'NAV parsed ' in log and 'NAV prepared ' in log, log
                    frame, = result.glob('*.bmp')
                    with Image.open(frame) as shot:
                        pixels = shot.convert('RGB').crop((24, 100, 1000, 718))
                    if label == 'saved':
                        assert hits.count(PATH) == hits.count('/sqlite.css') == 1, hits
                        identity_frame = pixels
                    elif label == 'paced-resume':
                        start, = tails
                        assert f'NAV resumed offset={start} total={len(data)}' in log, log
                        elapsed = int(re.search(r'NAV received elapsed=(\d+) ms', log)[1])
                        assert 70_000 < elapsed < 115_000, elapsed
                        assert hits.count(RESUME_PATH) == 2, hits
                        assert hits.count('/sqlite.css') == 2 + int(compressed) + int(paced), hits
                        assert not ImageChops.difference(identity_frame, pixels).getbbox()
                        print(f'PASS: after the first deadline, resumed at byte {start}, displayed identical content at {elapsed} ms')
                    elif label == 'paced-complete':
                        elapsed = int(re.search(r'NAV received elapsed=(\d+) ms', log)[1])
                        expected_ms = 1000 * len(data) // PACED['/paced-complete']
                        assert expected_ms - 1500 < elapsed < 60_000, elapsed
                        assert hits.count('/sqlite.css') == 2 + int(compressed), hits
                        assert not ImageChops.difference(identity_frame, pixels).getbbox()
                        print(f'PASS: paced identity response completed in {elapsed} ms with identical content pixels')
                    else:
                        assert re.search(rf'NAV headers elapsed=\d+ ms bytes=0 total={len(wire)}', log), log
                        assert hits.count('/compressed') == 1 and hits.count('/sqlite.css') == 2, hits
                        assert not ImageChops.difference(identity_frame, pixels).getbbox()
                        print(f'PASS: {len(wire)} compressed bytes instead of {len(data)}; identical content pixels')
                elif report[0] != 'status=ok':
                    print('Public sample not accepted; inspect the last completed NAV phase.', flush=True)
            finally:
                if not (result / 'AGENT.LOG').is_file():
                    atomic_text(job / 'cancel', 'cancel\n')


if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('exe', type=Path)
    p.add_argument('html', type=Path)
    p.add_argument('css', type=Path)
    p.add_argument('--direct', action='store_true', help='also test the actual origin without rewriting')
    p.add_argument('--direct-only', action='store_true', help='test only the unmodified public origin')
    p.add_argument('--gzip', action='store_true', help='also serve negotiated gzip and compare the actual pixels')
    p.add_argument('--paced', action='store_true', help='also test uncompressed responses below and above the 60 s deadline')
    p.add_argument('--paced-resume', action='store_true', help='also recover from the first deadline against an identity replay with a strong ETag')
    p.add_argument('--socket-trace', action='store_true', help='require the AutoDebug receive-buffer snapshot')
    args = p.parse_args()
    if args.direct_only and (args.gzip or args.paced or args.paced_resume):
        p.error('--direct-only cannot be used with replay options')
    compare(args.exe.resolve(), args.html, args.css, args.direct, args.gzip, args.paced,
            args.socket_trace, args.direct_only, args.paced_resume)
