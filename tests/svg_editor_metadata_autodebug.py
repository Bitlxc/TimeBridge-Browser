"""Win98 check for ordinary Inkscape metadata on an external SVG image."""
import argparse
from contextlib import ExitStack
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
from threading import Thread
import time

import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools/auto_debug'))
from server import Coordinator, Handler, PUBLISHER, atomic_text, queue, register

SCRIPT = '''TBDEBUG 1
ON_FAILURE_SHOT failure
OPEN {base}/
WAIT COMPLETE 30000
ASSERT_TEXT "W3C metadata fixture"
ASSERT_TEXT "Visible content after image"
SHOT w3c-metadata
EXIT
'''


class Origin(BaseHTTPRequestHandler):
    def log_message(self, *_):
        pass

    def do_GET(self):
        self.server.hits.append(self.path)
        if self.path == '/':
            body = (b'<h1>W3C metadata fixture</h1><img src="/w3c.svg" width="200" height="200" '
                    b'alt="W3C logo"><p>Visible content after image</p>')
            mime = 'text/html; charset=utf-8'
        elif self.path == '/w3c.svg':
            body = self.server.svg
            mime = 'image/svg+xml'
        else:
            self.send_error(404)
            return
        self.send_response(200)
        self.send_header('Content-Type', mime)
        self.send_header('Content-Length', str(len(body)))
        self.end_headers()
        try:
            self.wfile.write(body)
        except (ConnectionResetError, BrokenPipeError, ConnectionAbortedError):
            pass


def check(a):
    bind, device = ('192.168.64.1', 'win98-vm') if a.guest else ('127.0.0.1', 'desktop')
    with ExitStack() as stack:
        stage = Path(stack.enter_context(tempfile.TemporaryDirectory(prefix='tb-svg-metadata-')))
        home = ROOT / 'build/auto-debug-vm-acceptance' if a.guest else stage / 'host'
        origin = stack.enter_context(ThreadingHTTPServer((bind, 0), Origin))
        origin.svg, origin.hits = a.svg.read_bytes(), []
        service = stack.enter_context(Coordinator((bind, 8089 if a.guest else 0), home))
        for server in (origin, service):
            Thread(target=server.serve_forever, daemon=True).start()
            stack.callback(server.shutdown)
        process = job = None
        try:
            if not a.guest:
                runner = stage / 'runner'
                runner.mkdir()
                shutil.copyfile(ROOT / 'build/tbagent.exe', runner / 'tbagent.exe')
                register(home, device, bind, service.server_port, runner / 'AGENT.INI')
                process = subprocess.Popen([str(runner / 'tbagent.exe')], cwd=runner)
            script = stage / 'w3c-metadata.tbs'
            script.write_text(SCRIPT.format(base=f'http://{bind}:{origin.server_port}'), encoding='ascii')
            job = Handler.find_job(home / device,
                                   queue(home, device, a.exe.resolve(), script, PUBLISHER, 8))
            print('job', job, flush=True)
            result = job / 'result'
            deadline = time.monotonic() + 180
            while not (result / 'AGENT.LOG').is_file():
                if time.monotonic() >= deadline:
                    raise TimeoutError(job)
                time.sleep(.25)
            report = (result / 'RESULT.TXT').read_text().splitlines()
            log = (result / 'DEBUG.LOG').read_text()
            print(log, end='')
            assert report[0] == 'status=ok', report
            assert origin.hits == ['/', '/w3c.svg'], origin.hits
            shot = next(result.glob('*-w3c-metadata.bmp'))
            frame = np.asarray(Image.open(shot).convert('RGB'))
            r, g, b = frame.transpose(2, 0, 1)
            blue = (r < 45) & (g > 45) & (g < 130) & (b > 100) & (b > g)
            assert int(blue.sum()) > 1000, f'W3C blue logo missing from screenshot ({blue.sum()} pixels)'
            print('PASS W3C external SVG: decoded in reader; visible blue pixels', int(blue.sum()), flush=True)
        finally:
            if job is not None and not (job / 'result/AGENT.LOG').is_file():
                atomic_text(job / 'cancel', 'cancel\n')
            if process is not None and process.poll() is None:
                process.terminate()
                process.wait(timeout=8)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('exe', type=Path)
    parser.add_argument('--svg', type=Path, default=ROOT / 'tests/fixtures/w3c-logo-inkscape.svg')
    parser.add_argument('--guest', action='store_true')
    check(parser.parse_args())
