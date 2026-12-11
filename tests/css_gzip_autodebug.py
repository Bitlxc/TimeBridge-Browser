"""Exercise bounded gzip CSS through the signed browser and the real network reader."""
import argparse
from collections import Counter
import gzip
from hashlib import sha256
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
from threading import Thread
import time

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools/auto_debug'))
from server import Coordinator, Handler, PUBLISHER, atomic_text, queue, register

LIMIT = 768 * 1024


def rule(name):
    return f'.{name}{{display:none}}'.encode('ascii')


def exact(name, size):
    tail = rule(name)
    return b'/*' + b'z' * (size - len(tail) - 4) + b'*/' + tail


def pack(data):
    return gzip.compress(data, mtime=0)


# The fixed response exceeds one Reader window even on the wire.
fixed = b'/*' + b''.join(sha256(str(i).encode()).hexdigest().encode() for i in range(440)) + b'*/' + rule('fixed')
assert len(pack(fixed)) > 8192
GZIP = {
    'fixed': (pack(fixed), len(fixed)),
    'exact': (pack(exact('exact', LIMIT)), LIMIT),
    'decoded-over': (pack(exact('decoded-over', LIMIT + 1)), None),
    'wire-over': (b'', None),
    'gzip-short': (pack(rule('gzip-short'))[:-4], None),
    'http-short': (pack(rule('http-short')), None),
    'chunk-short': (pack(rule('chunk-short')), None),
    'trailing': (pack(rule('trailing')) + pack(b'/* second member */'), None),
    'crc': (None, None),
    'after': (rule('after'), len(rule('after'))),
}
crc = bytearray(pack(rule('crc')))
crc[-8] ^= 1
GZIP['crc'] = (bytes(crc), None)
BAD = {
    'decoded-over': 'Decoded stylesheet exceeds size limit',
    'wire-over': 'Response exceeds size limit',
    'gzip-short': 'Incomplete gzip stylesheet',
    'http-short': 'Incomplete response body',
    'chunk-short': 'Incomplete chunk header',
    'trailing': 'Trailing bytes after gzip stylesheet',
    'crc': 'Invalid gzip stylesheet',
}
PAGE = ('<!doctype html><head>' + ''.join(f'<link rel="stylesheet" href="/{k}.css">' for k in GZIP) +
        '</head><body><h1>Compression acceptance</h1>' +
        ''.join(f'<p class="{k}">Marker {k}</p>' for k in GZIP) + '</body>').encode('ascii')


class Origin(BaseHTTPRequestHandler):
    protocol_version = 'HTTP/1.1'

    def log_message(self, *_):
        pass

    def do_GET(self):
        self.server.hits[self.path] += 1
        style = self.path[1:].removesuffix('.css')
        if self.path == '/page':
            data = PAGE
        elif style in GZIP:
            data, _ = GZIP[style]
            assert self.headers.get('Accept-Encoding') == 'gzip, identity'
        else:
            self.send_error(404)
            return
        self.send_response(200)
        self.send_header('Content-Type', 'text/html' if self.path == '/page' else 'text/css')
        self.send_header('Connection', 'close')
        self.close_connection = True
        if style in GZIP and style != 'after':
            self.send_header('Content-Encoding', 'gzip')
        if style in ('exact', 'trailing', 'chunk-short'):
            self.send_header('Transfer-Encoding', 'chunked')
            self.end_headers()
            # Split the gzip header, compressed bits and trailer across HTTP chunks.
            cut = len(pack(rule('trailing'))) if style == 'trailing' else 1
            splits = sorted({0, cut, len(data) - 5, len(data)})
            wire = b''.join(f'{b-a:x};test=1\r\n'.encode() + data[a:b] + b'\r\n'
                            for a, b in zip(splits, splits[1:]))
            if style != 'chunk-short':
                wire += b'0\r\nX-Test: gzip\r\n\r\n'
            self.wfile.write(wire)
        else:
            size = LIMIT + 1 if style == 'wire-over' else len(data) + (4 if style == 'http-short' else 0)
            self.send_header('Content-Length', str(size))
            self.end_headers()
            self.wfile.write(data)


def check(exe, guest):
    bind = '192.168.64.1' if guest else '127.0.0.1'
    with tempfile.TemporaryDirectory(prefix='tb-css-gzip-') as temp:
        stage = Path(temp)
        home = ROOT / 'build/auto-debug-vm-acceptance' if guest else stage / 'host'
        device = 'win98-vm' if guest else 'desktop'
        with (ThreadingHTTPServer((bind, 0), Origin) as origin,
              Coordinator((bind, 8089 if guest else 0), home) as coordinator):
            origin.hits = Counter()
            for service in (origin, coordinator):
                Thread(target=service.serve_forever, daemon=True).start()
            job = runner = None
            try:
                script = stage / 'gzip.tbs'
                lines = ['TBDEBUG 1', 'ON_FAILURE_SHOT failed',
                         f'OPEN http://{bind}:{origin.server_port}/page',
                         'WAIT COMPLETE 35000', 'LOG gzip-stylesheets',
                         'ASSERT_TEXT "Compression acceptance"']
                for name, (_, length) in GZIP.items():
                    lines.append(f'ASSERT_{"TEXT" if length is None else "ABSENT"} "Marker {name}"')
                lines += ['SHOT gzip-stylesheets', 'EXIT']
                script.write_text('\n'.join(lines) + '\n', encoding='ascii')
                if not guest:
                    target = stage / 'tbagent.exe'
                    shutil.copyfile(ROOT / 'build/tbagent.exe', target)
                    config = stage / 'AGENT.INI'
                    register(home, device, bind, coordinator.server_port, config)
                    with config.open('a', encoding='ascii') as stream:
                        stream.write('Once=1\n')
                job = Handler.find_job(home / device, queue(home, device, exe.resolve(), script, PUBLISHER, 8))
                print(job, flush=True)
                if not guest:
                    runner = subprocess.Popen([str(target)], cwd=stage)
                result = job / 'result'
                deadline = time.monotonic() + 80
                while not (result / 'AGENT.LOG').is_file():
                    if time.monotonic() >= deadline:
                        raise TimeoutError(f'No result from {job.name}')
                    if runner and runner.poll() is not None:
                        raise RuntimeError(f'Desktop agent exited {runner.returncode}')
                    time.sleep(.2)
                if not guest:
                    archive = ROOT / 'build/css-gzip-desktop' / job.name
                    shutil.copytree(result, archive)
                    print('Evidence:', archive)
                log = (result / 'DEBUG.LOG').read_text(encoding='ascii', errors='replace')
                print(log, end='')
                assert (result / 'AGENT.LOG').read_text().splitlines() == ['state=exited', 'exit=0']
                assert (result / 'RESULT.TXT').read_text().splitlines() == [
                    'status=ok', f'line={len(lines)}', 'screenshots=1']
                assert origin.hits == Counter(('/page', *(f'/{name}.css' for name in GZIP))), origin.hits
                for name, (_, length) in GZIP.items():
                    expected = f'OK ({length} bytes)' if length is not None else BAD[name] + ' ('
                    assert f'resource CSS {name}.css: {expected}' in log, (name, expected)
                print('PASS: split gzip, exact decoded cap, independent wire cap, bad CRC, trailing bytes, incomplete gzip/HTTP, and later cascade')
            finally:
                if job and not (job / 'result/AGENT.LOG').is_file():
                    atomic_text(job / 'cancel', 'cancel\n')
                if runner:
                    try:
                        runner.wait(timeout=5)
                    except subprocess.TimeoutExpired:
                        runner.terminate()
                        runner.wait(timeout=5)
                coordinator.shutdown()
                origin.shutdown()


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('exe', type=Path)
    parser.add_argument('--guest', action='store_true')
    args = parser.parse_args()
    check(args.exe, args.guest)
