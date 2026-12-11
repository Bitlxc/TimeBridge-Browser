"""Check gzip document framing, decoded limits and unchanged resource semantics."""
import argparse
from collections import Counter
from contextlib import ExitStack
import gzip
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from io import BytesIO
from pathlib import Path
import shutil
import subprocess
import sys
from tempfile import TemporaryDirectory
from threading import Thread
import time

from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools/auto_debug'))
from server import Coordinator, Handler, PUBLISHER, atomic_text, queue, register

CAP = 2 * 1024 * 1024
RGB = (29, 171, 231)
TAIL = b'<p>Visible large document tail</p><p class=muted>Should be absent</p><img src=/graph.png width=80 height=40>'
PREFIX = b'<head><link rel=stylesheet href=/style.css></head><body><h1>Compressed document</h1>'


def html(size):
    return PREFIX + b'<!--' + b'z' * (size - len(PREFIX) - len(TAIL) - 7) + b'-->' + TAIL


EXACT = gzip.compress(html(CAP), mtime=0)
BADCRC = bytearray(EXACT)
BADCRC[-8] ^= 1
CASES = {
    '/large': (EXACT, 'text/html', 'chunked'),
    '/small': (gzip.compress(b'<p>Recovered from previous response</p>', mtime=0), 'text/html', 'fixed'),
    '/over': (gzip.compress(html(CAP + 1), mtime=0), 'text/html', 'fixed'),
    '/crc': (bytes(BADCRC), 'text/html', 'fixed'),
    '/truncated': (EXACT[:-4], 'text/html', 'fixed'),
    '/tail': (EXACT + b'x', 'text/html', 'fixed'),
    '/wire-over': (b'', 'text/html', 'over'),
    '/unchanged.tbp': (EXACT, 'application/x-timebridge-page', 'fixed'),
}
ERRORS = {
    '/over': 'Decoded document exceeds size limit',
    '/crc': 'Invalid gzip document',
    '/truncated': 'Incomplete gzip document',
    '/tail': 'Trailing bytes after gzip document',
    '/wire-over': 'Invalid or excessive Content-Length',
    '/unchanged.tbp': 'Unsupported content encoding',
}
GOOD = '''TBDEBUG 1
ON_FAILURE_SHOT failed
OPEN {base}/large
WAIT FIRST_PAINT 12000
LOG compressed-ready
WAIT COMPLETE 15000
ASSERT_VISIBLE "Compressed document"
ASSERT_VISIBLE "Visible large document tail"
ASSERT_ABSENT "Should be absent"
SHOT complete
OPEN {base}/small
WAIT COMPLETE 15000
ASSERT_TEXT "Recovered from previous response"
EXIT
'''
ERROR = '''TBDEBUG 1
OPEN {base}{path}
WAIT FIRST_PAINT 12000
EXIT
'''


class Origin(BaseHTTPRequestHandler):
    protocol_version = 'HTTP/1.1'

    def log_message(self, *_):
        pass

    def do_GET(self):
        path = self.path
        self.server.hits.append((path, self.headers.get('Accept-Encoding')))
        if path in CASES:
            body, kind, mode = CASES[path]
        elif path == '/style.css':
            body, kind, mode = b'.muted{display:none}', 'text/css', 'plain'
        elif path == '/graph.png':
            buffer = BytesIO()
            Image.new('RGB', (80, 40), RGB).save(buffer, 'PNG')
            body, kind, mode = buffer.getvalue(), 'image/png', 'plain'
        else:
            self.send_error(404)
            return
        self.send_response(200)
        self.send_header('Content-Type', kind)
        self.send_header('Connection', 'close')
        self.close_connection = True
        if mode != 'plain':
            self.send_header('Content-Encoding', 'gzip')
        if mode == 'chunked':
            self.send_header('Transfer-Encoding', 'chunked')
        else:
            self.send_header('Content-Length', str(CAP + 1 if mode == 'over' else len(body)))
        self.end_headers()
        if mode == 'chunked':
            cuts = (0, 1, 9, len(body) - 4, len(body))
            for start, end in zip(cuts, cuts[1:]):
                self.wfile.write(f'{end-start:x}\r\n'.encode() + body[start:end] + b'\r\n')
            self.wfile.write(b'0\r\n\r\n')
        elif body:
            self.wfile.write(body)


def check(exe, guest):
    bind = '192.168.64.1' if guest else '127.0.0.1'
    with ExitStack() as stack:
        stage = Path(stack.enter_context(TemporaryDirectory(prefix='tb-document-gzip-')))
        origin = stack.enter_context(ThreadingHTTPServer((bind, 0), Origin))
        home = ROOT / 'build/auto-debug-vm-acceptance' if guest else stage / 'host'
        device = 'win98-vm' if guest else 'desktop'
        server = stack.enter_context(Coordinator((bind, 8089 if guest else 0), home))
        origin.hits = []
        for service in (origin, server):
            Thread(target=service.serve_forever, daemon=True).start()
            stack.callback(service.shutdown)
        base = f'http://{bind}:{origin.server_port}'
        jobs = []
        process = None
        try:
            if not guest:
                runner = stage / 'runner'
                runner.mkdir()
                shutil.copyfile(ROOT / 'build/tbagent.exe', runner / 'tbagent.exe')
                register(home, device, bind, server.server_port, runner / 'AGENT.INI')
                process = subprocess.Popen([str(runner / 'tbagent.exe')], cwd=runner)
            # Run the successful navigation after every rejection, not before.
            for path, failure in (*ERRORS.items(), ('/large', None)):
                script = stage / (path[1:] + '.tbs')
                code = ERROR if failure else GOOD
                script.write_text(code.format(base=base, path=path), encoding='ascii')
                job = Handler.find_job(home / device, queue(home, device, exe.resolve(), script, PUBLISHER, 8))
                jobs.append(job)
                print(path, job, flush=True)
                result = job / 'result'
                deadline = time.monotonic() + 65
                while not (result / 'AGENT.LOG').is_file():
                    if time.monotonic() >= deadline:
                        raise TimeoutError(job)
                    if process is not None and process.poll() is not None:
                        raise RuntimeError(f'Agent exited without evidence: {process.returncode}')
                    time.sleep(.15)
                lines = (result / 'RESULT.TXT').read_text().splitlines()
                log = (result / 'DEBUG.LOG').read_text()
                print(log, end='')
                if failure:
                    assert lines == ['status=step_failed', 'line=3', 'screenshots=0'], (lines, log)
                    assert failure in log and 'NAV received' not in log and 'NAV parsed' not in log, log
                else:
                    assert lines[0] == 'status=ok' and lines[2] == 'screenshots=1', (lines, log)
                    assert f'bytes={CAP} total={CAP}' in log and 'NAV parsed ' in log, log
                    shot, = result.glob('*.bmp')
                    with Image.open(shot) as frame:
                        colors = Counter(frame.convert('RGB').crop((24, 100, 1000, 718)).getdata())
                        assert colors[RGB] == 3200, colors[RGB]
                    assert len(origin.hits) == len(ERRORS) + 4, origin.hits
                    assert Counter(path for path, _ in origin.hits) == Counter((*ERRORS, '/large', '/style.css', '/graph.png', '/small')), origin.hits
            for path, encoding in origin.hits:
                expect = 'identity' if path in ('/graph.png', '/unchanged.tbp') else 'gzip, identity'
                assert encoding == expect, (path, encoding)
            print('PASS: split gzip over HTTP chunks, exact 2 MiB, CRC/limits, literal package request, CSS and PNG after decoding, and recovery')
        finally:
            for job in jobs:
                if not (job / 'result/AGENT.LOG').is_file():
                    atomic_text(job / 'cancel', 'cancel\n')
            if process is not None and process.poll() is None:
                process.terminate()
                process.wait(timeout=8)


if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('exe', type=Path)
    p.add_argument('--guest', action='store_true')
    args = p.parse_args()
    check(args.exe, args.guest)
