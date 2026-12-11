"""A/B recv syscalls and reader pixels on one cold, bounded Win98 replay."""
import argparse
from collections import Counter
from contextlib import ExitStack
from hashlib import sha256
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
import re
import sys
import tempfile
from threading import Thread
import time

from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools/auto_debug'))
from server import Coordinator, Handler, PUBLISHER, atomic_text, queue

BIND, DEVICE = '192.168.64.1', 'win98-vm'
MARKERS = re.compile(r'NET receive role=(DOC|CSS) selects=(\d+) recvs=(\d+) wouldblock=(\d+) response_started=(\d+) reused=(\d+)')
SCRIPT = '''TBDEBUG 1
ON_FAILURE_SHOT unavailable
OPEN {origin}/document
WAIT FIRST_PAINT 45000
LOG first-paint
WAIT COMPLETE 30000
ASSERT_VISIBLE "Receive loop sample"
ASSERT_VISIBLE "Style was received"
ASSERT_ABSENT "Unapplied stylesheet"
SHOT first
OPEN about:blank
BACK
WAIT COMPLETE 15000
ASSERT_VISIBLE "Style was received"
SHOT returned
EXIT
'''

# Bounded, identical HTML and stylesheet on each cold navigation. The inert
# comment exercises socket reads without inflating the published layout.
DOC = (b'<!doctype html><link rel=stylesheet href=/paced.css>'
       b'<link rel=stylesheet href=/after.css><body><h1>Receive loop sample</h1>'
       b'<p>Style was received</p><p class=hide>Unapplied stylesheet</p><!--' + b'x' * 1500000 + b'-->')
CSS = b'/*' + b'z' * 40000 + b'*/.hide{display:none}'
LATER = b'h1{font-size:29px}'


class Origin(BaseHTTPRequestHandler):
    protocol_version = 'HTTP/1.1'

    def log_message(self, *_):
        pass

    def do_GET(self):
        site = self.server
        site.hits[self.path] += 1
        if self.path == '/document':
            body, mime = DOC, 'text/html'
        elif self.path == '/paced.css':
            body, mime = CSS, 'text/css'
        elif self.path == '/after.css':
            body, mime = LATER, 'text/css'
        else:
            self.send_error(404)
            return
        if mime == 'text/css':
            site.css_ports.append(self.client_address[1])
        self.send_response(200)
        self.send_header('Content-Length', str(len(body)))
        self.send_header('Content-Type', mime)
        self.end_headers()
        if self.path == '/paced.css':
            # Exercise the optimistic recv's would-block path; deliberately
            # leave the request itself inside the original idle timeout.
            for i in range(0, len(body), 512):
                self.wfile.write(body[i:i + 512])
                time.sleep(.01)
        else:
            self.wfile.write(body)


def compare(baseline, candidate):
    home = ROOT / 'build/auto-debug-vm-acceptance'
    with ExitStack() as stack:
        folder = Path(stack.enter_context(tempfile.TemporaryDirectory(prefix='tb-recv-compare-')))
        script = folder / 'receive.tbs'
        site = stack.enter_context(ThreadingHTTPServer((BIND, 0), Origin))
        coord = stack.enter_context(Coordinator((BIND, 8089), home))
        script.write_text(SCRIPT.format(origin=f'http://{BIND}:{site.server_port}'), encoding='ascii')
        for server in (site, coord):
            Thread(target=server.serve_forever, daemon=True).start()
            stack.callback(server.shutdown)
        pixels = None
        docs = {'base': [], 'ready': []}
        for name, exe in (('base', baseline), ('ready', candidate), ('ready', candidate), ('base', baseline)):
            site.hits, site.css_ports = Counter(), []
            job = Handler.find_job(home / DEVICE, queue(home, DEVICE, exe.resolve(), script, PUBLISHER, 8))
            result = job / 'result'
            print(name, job, flush=True)
            try:
                deadline = time.monotonic() + 115
                while not (result / 'AGENT.LOG').is_file():
                    if time.monotonic() >= deadline:
                        raise TimeoutError(job)
                    time.sleep(.2)
                log = (result / 'DEBUG.LOG').read_text(encoding='utf-8')
                state = (result / 'RESULT.TXT').read_text().splitlines()
                assert state == ['status=ok', f'line={len(SCRIPT.splitlines())}', 'screenshots=2'], (state, log)
                assert (result / 'AGENT.LOG').read_text().splitlines() == ['state=exited', 'exit=0']
                assert site.hits == Counter({'/document': 1, '/paced.css': 1, '/after.css': 1}), site.hits
                assert len(site.css_ports) == 2 and len(set(site.css_ports)) == 1, site.css_ports
                # The read statistics only indicate whether the response started;
                # the separate NAV event verifies the exact document body size.
                stamp, = re.findall(rf'NAV received elapsed=(\d+) ms bytes={len(DOC)} total={len(DOC)}', log)
                calls = [(role, *map(int, rest)) for role, *rest in MARKERS.findall(log)]
                assert [c[0] for c in calls] == ['DOC', 'CSS', 'CSS'], log
                assert [c[-2:] for c in calls] == [(1, 0), (1, 0), (1, 1)], calls
                if name == 'ready':
                    assert calls[1][3] > 0, calls
                    assert calls[0][1] < calls[0][2], calls
                else:
                    assert all(c[1] >= c[2] for c in calls), calls
                docs[name].append(calls[0][1:3])
                for frame in sorted(result.glob('*.bmp')):
                    with Image.open(frame) as im:
                        dig = sha256(im.convert('RGB').crop((24, 100, 1000, 718)).tobytes()).hexdigest()
                    if pixels is None:
                        pixels = dig
                    assert pixels == dig, (job, frame)
                print(f'{name} document received {stamp} ms; calls {calls}; pixel hash {pixels}', flush=True)
            finally:
                if not (result / 'AGENT.LOG').is_file():
                    atomic_text(job / 'cancel', 'cancel\n')
        assert max(sel for sel, _ in docs['ready']) < min(sel for sel, _ in docs['base']), docs
        print('PASS ABBA: no additional GET; same pixels, same CSS connection reuse, fewer read-select calls.', flush=True)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('baseline', type=Path)
    parser.add_argument('candidate', type=Path)
    opts = parser.parse_args()
    compare(opts.baseline, opts.candidate)
