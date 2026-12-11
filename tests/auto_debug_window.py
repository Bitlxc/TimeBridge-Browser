"""Run the signed debug build via the signed executor and verify the received CAB and pixels."""
from __future__ import annotations

import ctypes
from http.client import HTTPConnection
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from io import BytesIO
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
from threading import Thread
import time

from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools' / 'auto_debug'))
from server import Coordinator, PUBLISHER, auth, queue, register, sha


class Fixture(BaseHTTPRequestHandler):
    def do_GET(self):
        if self.path == '/image.png':
            encoded = BytesIO()
            Image.new('RGB', (400, 120), (0, 128, 128)).save(encoded, 'PNG')
            body, mime = encoded.getvalue(), 'image/png'
        elif self.path == '/article':
            body = (b'<article><h1>TimeBridge automation</h1><img src="/image.png">' +
                    b''.join(f'<p>Sample paragraph {i}</p>'.encode() for i in range(50)) +
                    b'<h2>Last section</h2><p>Navigation checkpoint</p></article>')
            mime = 'text/html; charset=utf-8'
        else:
            self.send_error(404)
            return
        self.send_response(200)
        self.send_header('Content-Type', mime)
        self.send_header('Content-Length', str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def log_message(self, *_):
        pass


def post(port, key, job_id, data, digest):
    path = f'/v1/desktop/result/{job_id}'
    http = HTTPConnection('127.0.0.1', port, timeout=10)
    try:
        http.request('POST', path, data, {'X-TB-Auth': auth(key, 'POST', path, digest), 'X-TB-SHA256': digest})
        response = http.getresponse()
        return response.status, response.read()
    finally:
        http.close()


def interrupt_post(port, key, job_id, data, digest):
    path = f'/v1/desktop/result/{job_id}'
    http = HTTPConnection('127.0.0.1', port, timeout=10)
    try:
        http.putrequest('POST', path)
        http.putheader('Content-Length', str(len(data)))
        http.putheader('X-TB-Auth', auth(key, 'POST', path, digest))
        http.putheader('X-TB-SHA256', digest)
        http.endheaders()
        http.send(data[:len(data) // 2])
    finally:
        http.close()


def save_script(path, fixture_port):
    path.write_bytes((f'TBDEBUG 1\nOPEN http://127.0.0.1:{fixture_port}/article\n'
                      'WAIT FIRST_PAINT 15000\nLOG first\nSHOT first\n'
                      'WAIT COMPLETE 15000\nJUMP "Last section"\nWAIT PAINT 5000\n'
                      'ASSERT_TEXT "Navigation checkpoint"\nSHOT last\n'
                      'OPEN about:blank\nBACK\nWAIT COMPLETE 15000\nASSERT_TEXT "TimeBridge automation"\nEXIT\n').encode())


def run(exe):
    with tempfile.TemporaryDirectory(prefix='tb-test-') as temp:
        home = Path(temp)
        host = home / 'host'
        runner = home / 'runner'
        runner.mkdir()
        script = home / 'test.tbs'
        log_snapshot = ROOT / 'build' / 'auto-debug-test'
        log_snapshot.mkdir(exist_ok=True)
        shutil.copyfile(ROOT / 'build' / 'tbagent.exe', runner / 'tbagent.exe')
        with FixtureServer(('127.0.0.1', 0), Fixture) as fixture, Coordinator(('127.0.0.1', 0), host) as coordinator:
            for service in (fixture, coordinator):
                Thread(target=service.serve_forever, daemon=True).start()
            try:
                register(host, 'desktop', '127.0.0.1', coordinator.server_port, runner / 'AGENT.INI')
                with (runner / 'AGENT.INI').open('a') as config:
                    config.write('Once=1\n')
                save_script(script, fixture.server_port)
                job_id = queue(host, 'desktop', exe, script, PUBLISHER, 8)
                key = bytes.fromhex((host / 'desktop' / 'key').read_text())
                job = next((host / 'desktop').glob(f'*-{job_id}'))
                garbage = bytes(64)
                assert post(coordinator.server_port, key, job_id, garbage, '0' * 64)[0] == 422
                assert post(coordinator.server_port, key, job_id, garbage, sha(garbage))[0] == 422
                assert not (job / 'result').exists()
                replay = (ROOT / 'build' / 'auto-debug-test' / 'result.cab').read_bytes()
                interrupt_post(coordinator.server_port, key, job_id, replay, sha(replay))
                until = time.monotonic() + 5
                while time.monotonic() < until and list(job.glob('receive-*')):
                    time.sleep(0.05)
                assert not (job / 'result').exists()
                process = subprocess.Popen([str(runner / 'tbagent.exe')], cwd=runner)
                try:
                    # The fixture's explicit SHOTs require a visible foreground browser.
                    until = time.monotonic() + 75
                    find = ctypes.windll.user32.FindWindowW
                    while process.poll() is None and time.monotonic() < until:
                        window = find('TimeBridgeMinimal98', None)
                        if window:
                            ctypes.windll.user32.SetForegroundWindow(window)
                        time.sleep(0.1)
                    assert process.wait(timeout=1) == 0
                finally:
                    if process.poll() is None:
                        process.terminate()
                        process.wait(timeout=5)
                    if (job / 'result').exists():
                        shutil.copytree(job / 'result', log_snapshot, dirs_exist_ok=True)
                result = job / 'result'
                assert (result / 'RESULT.TXT').read_text().splitlines() == ['status=ok', 'line=15', 'screenshots=2'], (result / 'RESULT.TXT').read_text()
                assert 'exit=0' in (result / 'AGENT.LOG').read_text()
                assert 'IMG image.png: decoded' in (result / 'DEBUG.LOG').read_text()
                first, last = sorted(result.glob('*.bmp'))
                assert Image.open(first).size == (1024, 768)
                assert sum(pixel == (0, 128, 128) for pixel in Image.open(first).getdata()) > 10000
                assert sum(pixel == (0, 128, 128) for pixel in Image.open(last).getdata()) == 0
                archive = (result / 'result.cab').read_bytes()
                assert post(coordinator.server_port, key, job_id, archive, sha(archive)) == (200, b'ok\n')
                print('PASS: signed browser and runner, file integrity, interrupted-upload rejection, two real screenshots, CAB extraction, and ACK replay')
            finally:
                coordinator.shutdown()
                fixture.shutdown()


class FixtureServer(ThreadingHTTPServer):
    daemon_threads = True


if __name__ == '__main__':
    run(Path(sys.argv[1]).resolve())
