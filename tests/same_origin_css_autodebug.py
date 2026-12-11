"""Measure same-origin CSS connection counts with real HTTP/1.1 and optional TLS 1.2."""
import argparse
from collections import Counter
import gzip
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
import re
import shutil
import socket
import subprocess
import sys
from tempfile import TemporaryDirectory
from threading import Lock, Thread
import time

from tls_fixture import certs

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools/auto_debug'))
from server import Coordinator, Handler, PUBLISHER, atomic_text, queue, register

STYLES = {
    '/base.css': b'.base{display:none}',
    '/theme.css': b'.theme{display:none}',
    '/finish.css': b'.finish{display:none}',
    '/closing.css': b'.closing{display:none}',
    '/short.css': b'.partial{display:none}',
    '/after.css': b'.after{display:none}',
}
SUFFIX = '/base.css', '/theme.css', '/finish.css'
PAGES = {'/cold': SUFFIX, '/warm': SUFFIX, '/revision': SUFFIX,
         '/broken': ('/closing.css', '/short.css', '/after.css')}
SCRIPT = '''TBDEBUG 1
ON_FAILURE_SHOT failed
OPEN {base}/cold
WAIT FIRST_PAINT 20000
LOG cold-first
ASSERT_VISIBLE "Origin styles cold"
ASSERT_ABSENT "Base styles omitted"
ASSERT_ABSENT "Theme styles omitted"
ASSERT_ABSENT "Final styles omitted"
SHOT cold
OPEN {base}/warm
WAIT FIRST_PAINT 20000
LOG warm-first
ASSERT_VISIBLE "Origin styles warm"
ASSERT_ABSENT "Base styles omitted"
ASSERT_ABSENT "Theme styles omitted"
ASSERT_ABSENT "Final styles omitted"
OPEN {base}/revision
WAIT FIRST_PAINT 20000
LOG revision-first
ASSERT_VISIBLE "Origin styles revision"
ASSERT_VISIBLE "Base styles omitted"
ASSERT_ABSENT "Theme styles omitted"
ASSERT_ABSENT "Final styles omitted"
OPEN {base}/broken
WAIT FIRST_PAINT 20000
LOG broken-first
ASSERT_VISIBLE "Origin styles broken"
ASSERT_ABSENT "Closing styles omitted"
ASSERT_VISIBLE "Truncated style not applied"
ASSERT_ABSENT "Later styles omitted"
EXIT
'''


class Site(ThreadingHTTPServer):
    def __init__(self, bind, tls=None, passive_policy=False):
        super().__init__((bind, 0), Origin)
        self.tls = tls
        self.passive_policy = passive_policy
        self.lock = Lock()
        self.hits = []
        self.phase = None

    def process_request_thread(self, request, addr):
        if self.tls:
            try:
                request.settimeout(8)
                request = self.tls.wrap_socket(request, server_side=True)
            except OSError:
                request.close()
                return
        super().process_request_thread(request, addr)


class Origin(BaseHTTPRequestHandler):
    protocol_version = 'HTTP/1.1'

    def log_message(self, *_):
        pass

    def do_GET(self):
        path = self.path
        port = self.client_address[1]
        tag = self.headers.get('If-None-Match')
        with self.server.lock:
            if path in PAGES:
                self.server.phase = path
            phase = self.server.phase
        ctype, headers, status = 'text/css', {}, 200
        if path in PAGES:
            ctype = 'text/html; charset=utf-8'
            if path == '/cold' and self.server.passive_policy:
                headers['Content-Security-Policy'] = "object-src 'none'; base-uri 'none'; script-src 'none'"
            sheets = ''.join(f'<link rel=stylesheet href={ref}>' for ref in PAGES[path])
            body = (f'<head>{sheets}</head><body><h1>Origin styles {phase[1:]}</h1>'
                    '<p class=base>Base styles omitted</p><p class=theme>Theme styles omitted</p>'
                    '<p class=finish>Final styles omitted</p><p class=closing>Closing styles omitted</p>'
                    '<p class=partial>Truncated style not applied</p><p class=after>Later styles omitted</p></body>').encode('ascii')
        elif path in STYLES:
            body = STYLES[path]
            if path in SUFFIX:
                headers['ETag'] = f'"{path[1:]}"'
                if phase == '/revision' and path == '/base.css':
                    if tag:
                        headers.update(ETag='"unrelated"', **{'Cache-Control': 'no-store'})
                        status = 304
                    else:
                        headers['ETag'] = '"revised"'
                        body = b'.base{display:block}'
                elif tag and tag == headers['ETag']:
                    status = 304
            if path == '/theme.css':
                body = gzip.compress(body, mtime=0)
                if status == 200:
                    headers['Content-Encoding'] = 'gzip'
        else:
            self.send_error(404)
            return
        with self.server.lock:
            wire = self.headers.get('Connection')
            sensitive = tuple(self.headers.get(key) for key in ('Origin', 'Cookie', 'Authorization'))
            self.server.hits.append((phase, path, port, tag, status, wire, sensitive, time.perf_counter_ns()))
        self.send_response(status)
        if status == 200:
            self.send_header('Content-Type', ctype)
        # In a 304 this legitimate header describes the representation,
        # not a response body that the next stylesheet must consume.
        self.send_header('Content-Length', str(len(body) + (14 if path == '/short.css' else 0)))
        if path == '/closing.css' or self.close_connection:
            self.send_header('Connection', 'close')
            self.close_connection = True
        for key, value in headers.items():
            self.send_header(key, value)
        self.end_headers()
        if status == 200:
            self.wfile.write(body)
        if path == '/short.css':
            self.close_connection = True
            try:
                self.connection.shutdown(socket.SHUT_WR)
            except OSError:
                pass


def verify(hits, baseline):
    expected = {
        '/cold': [('/base.css', 200), ('/theme.css', 200), ('/finish.css', 200)],
        '/warm': [('/base.css', 304), ('/theme.css', 304), ('/finish.css', 304)],
        '/revision': [('/base.css', 304), ('/base.css', 200), ('/theme.css', 304), ('/finish.css', 304)],
        '/broken': [('/closing.css', 200), ('/short.css', 200), ('/after.css', 200)],
    }
    counts = Counter()
    for phase, want in expected.items():
        doc, *requests = [h for h in hits if h[0] == phase]
        assert doc[1] == phase and doc[5] == 'close'
        assert [(h[1], h[4]) for h in requests] == want, hits
        ports = [h[2] for h in requests]
        assert doc[2] not in ports, hits
        assert all(h[5:7] == ('close' if baseline else 'keep-alive', (None, None, None)) for h in requests), hits
        assert all((h[3] is not None) == (h[4] == 304) for h in requests), hits
        counts[phase] = len(set(ports))
        if baseline:
            assert counts[phase] == len(ports), hits
        elif phase in ('/cold', '/warm'):
            assert counts[phase] == 1, hits
        elif phase == '/revision':
            assert ports[0] != ports[1] == ports[2] == ports[3], hits
        else:
            assert counts[phase] == 3, hits
        millis = (requests[-1][-1] - requests[0][-1]) / 1e6
        print(f'{phase}: {len(ports)} CSS GETs, {counts[phase]} CSS connections, first to last GET {millis:.1f} ms')
    print('PASS:', dict(counts), '(each page document used its own connection)')


def run(args):
    bind = '192.168.64.1' if args.guest else '127.0.0.1'
    with TemporaryDirectory(prefix='tb-css-reuse-') as temp:
        stage = Path(temp)
        tls = None
        if args.openssl:
            tls, = certs(stage, args.openssl, bind)
            subprocess.run(['pwsh', '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', 'win32/build.ps1',
                            '-Mode', 'Win98', '-Theme', 'PinkGreen', '-Variant', 'WssFixture', '-AutoDebug',
                            '-WssFixtureCa', str(stage / 'root.pem')], cwd=ROOT, check=True)
            exe = ROOT / 'build/TimeBridge-Interactive-PinkGreen-Win98-MMX-WssFixture-AutoDebug.exe'
        else:
            exe = args.exe.resolve()
        home = ROOT / 'build/auto-debug-vm-acceptance' if args.guest else stage / 'host'
        device = 'win98-vm' if args.guest else 'desktop'
        with (Site(bind, tls, args.passive_policy) as site, Coordinator((bind, 8089 if args.guest else 0), home) as server):
            for service in (site, server):
                Thread(target=service.serve_forever, daemon=True).start()
            process = job = None
            try:
                scheme = 'https' if tls else 'http'
                script = stage / 'css-reuse.tbs'
                script.write_text(SCRIPT.format(base=f'{scheme}://{bind}:{site.server_port}'), encoding='ascii')
                if not args.guest:
                    runner = stage / 'runner'
                    runner.mkdir()
                    shutil.copyfile(ROOT / 'build/tbagent.exe', runner / 'tbagent.exe')
                    register(home, device, bind, server.server_port, runner / 'AGENT.INI')
                    with (runner / 'AGENT.INI').open('a', encoding='ascii') as config:
                        config.write('Once=1\n')
                job = Handler.find_job(home / device, queue(home, device, exe, script, PUBLISHER, 8))
                print(job, flush=True)
                if not args.guest:
                    process = subprocess.Popen([str(runner / 'tbagent.exe')], cwd=runner)
                result = job / 'result'
                deadline = time.monotonic() + 110
                while not (result / 'AGENT.LOG').is_file():
                    if time.monotonic() >= deadline:
                        raise TimeoutError(job)
                    if process is not None and process.poll() is not None:
                        raise RuntimeError(f'Agent exited without evidence: {process.returncode}')
                    time.sleep(.1)
                log = (result / 'DEBUG.LOG').read_text()
                print(log, end='')
                assert (result / 'AGENT.LOG').read_text().splitlines() == ['state=exited', 'exit=0']
                assert (result / 'RESULT.TXT').read_text().splitlines() == [
                    'status=ok', f'line={len(SCRIPT.splitlines())}', 'screenshots=1']
                assert re.search(r'resource CSS short\.css: Incomplete response body', log), log
                verify(site.hits, args.baseline)
            finally:
                if job is not None and not (job / 'result/AGENT.LOG').is_file():
                    atomic_text(job / 'cancel', 'cancel\n')
                if process is not None:
                    try:
                        process.wait(timeout=4)
                    except subprocess.TimeoutExpired:
                        process.terminate()
                        process.wait(timeout=5)
                server.shutdown()
                site.shutdown()


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    build = parser.add_mutually_exclusive_group(required=True)
    build.add_argument('--exe', type=Path, help='Signed HTTP fixture build')
    build.add_argument('--openssl', help='Build a signed TLS test executable with an isolated CA')
    parser.add_argument('--guest', action='store_true')
    parser.add_argument('--passive-policy', action='store_true', help='Send an unrelated CSP on the cold page')
    parser.add_argument('--baseline', action='store_true', help='Compare the previous per-request HTTP behavior')
    args = parser.parse_args()
    if args.baseline and not args.exe:
        parser.error('--baseline requires a previous --exe')
    run(args)
