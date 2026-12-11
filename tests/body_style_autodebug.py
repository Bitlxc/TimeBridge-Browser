"""Verify body styles ahead of first paint via a real browser navigation."""
import argparse
from collections import Counter
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from io import BytesIO
from pathlib import Path
import re
import shutil
import subprocess
import sys
from tempfile import TemporaryDirectory
from threading import Thread
import time

from PIL import Image, ImageChops

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools/auto_debug'))
from server import Coordinator, Handler, PUBLISHER, atomic_text, queue, register

RGB = (29, 171, 231)
PAGE = b'''<!doctype html><head><style>
body{font-size:16px;line-height:25px} .archive{width:700px;margin:auto} .order{display:none}
</style></head><body>
<div class=archive><main><h2>Unfamiliar archive</h2><p>Layout must apply before this heading.</p>
<img src=/chart.png alt="Chart" width=120 height=48>
<div class=retired><img src=/must-not-fetch.png alt="Inactive chart">This is retired content</div>
<p class=order>Latest summary</p><a href=/next>Open field report</a></main>
<aside><h2>Archive details</h2><p>Project information</p></aside></div>
<link rel=stylesheet href=/layout.css>
<style media="(min-width: 900px)">
.archive{display:grid;grid-template-columns:minmax(0,1fr) 180px;gap:18px}
.retired{display:none} .order{display:none}
</style>
<link rel=stylesheet href=/override.css>
<style media=print>.archive{display:block}</style>
<template><style>.archive{display:none}</style><link rel=stylesheet href=/must-not-fetch.css></template>
</body>'''
SCRIPT = '''TBDEBUG 1
ON_FAILURE_SHOT failed
OPEN {base}/page
WAIT FIRST_PAINT 12000
ASSERT_VISIBLE "Unfamiliar archive"
ASSERT_VISIBLE "Archive details"
ASSERT_ABSENT "This is retired content"
ASSERT_VISIBLE "Latest summary"
SHOT first
WAIT COMPLETE 12000
OPEN {base}/next
WAIT COMPLETE 12000
ASSERT_TEXT "Independent field report"
BACK
WAIT COMPLETE 12000
ASSERT_VISIBLE "Unfamiliar archive"
ASSERT_VISIBLE "Archive details"
ASSERT_VISIBLE "Latest summary"
SHOT returned
EXIT
'''


class Origin(BaseHTTPRequestHandler):
    def log_message(self, *_):
        pass

    def do_GET(self):
        self.server.hits[self.path] += 1
        mime = 'text/html; charset=utf-8'
        if self.path == '/page':
            body = PAGE
        elif self.path == '/next':
            body = b'<p>Independent field report</p>'
        elif self.path == '/layout.css':
            mime, body = 'text/css', b'.archive{display:block} .order{display:block}'
        elif self.path == '/override.css':
            mime, body = 'text/css', b'.order{display:block}'
        elif self.path == '/chart.png':
            buf = BytesIO()
            Image.new('RGB', (120, 48), RGB).save(buf, 'PNG')
            mime, body = 'image/png', buf.getvalue()
        else:
            self.send_error(404)
            return
        self.send_response(200)
        self.send_header('Content-Type', mime)
        self.send_header('Content-Length', str(len(body)))
        self.end_headers()
        self.wfile.write(body)


def run(exe, guest):
    bind = '192.168.64.1' if guest else '127.0.0.1'
    with TemporaryDirectory(prefix='tb-body-style-') as temp:
        stage = Path(temp)
        home = ROOT / 'build/auto-debug-vm-acceptance' if guest else stage / 'host'
        device = 'win98-vm' if guest else 'desktop'
        with (ThreadingHTTPServer((bind, 0), Origin) as site,
              Coordinator((bind, 8089 if guest else 0), home) as server):
            site.hits = Counter()
            for service in (site, server):
                Thread(target=service.serve_forever, daemon=True).start()
            process = job = None
            try:
                script = stage / 'body-style.tbs'
                script.write_text(SCRIPT.format(base=f'http://{bind}:{site.server_port}'), encoding='ascii')
                if not guest:
                    runner = stage / 'runner'
                    runner.mkdir()
                    shutil.copyfile(ROOT / 'build/tbagent.exe', runner / 'tbagent.exe')
                    register(home, device, bind, server.server_port, runner / 'AGENT.INI')
                    with (runner / 'AGENT.INI').open('a') as config:
                        config.write('Once=1\n')
                job = Handler.find_job(home / device, queue(home, device, exe.resolve(), script, PUBLISHER, 8))
                print(job, flush=True)
                if not guest:
                    process = subprocess.Popen([str(runner / 'tbagent.exe')], cwd=runner)
                result = job / 'result'
                deadline = time.monotonic() + 55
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
                    'status=ok', f'line={len(SCRIPT.splitlines())}', 'screenshots=2']
                for label in ('Unfamiliar archive', 'Archive details'):
                    coords = re.findall(rf'layout-probe {label} .* x=(-?\d+) y=(-?\d+) visible=1', log)
                    assert len(coords) == 2 and coords[0] == coords[1], (label, coords)
                    if label == 'Unfamiliar archive':
                        left = tuple(map(int, coords[0]))
                    else:
                        right = tuple(map(int, coords[0]))
                assert right[0] - left[0] >= 400 and right[1] == left[1], (left, right)
                first, returned = sorted(result.glob('*.bmp'))
                with Image.open(first) as a, Image.open(returned) as b:
                    crop = (24, 100, 1000, 718)
                    a, b = a.convert('RGB').crop(crop), b.convert('RGB').crop(crop)
                    assert not ImageChops.difference(a, b).getbbox()
                    pixels = list(a.getdata()).count(RGB)
                    assert pixels == 120 * 48, pixels
                assert site.hits == Counter(['/page', '/layout.css', '/override.css', '/chart.png', '/next']), site.hits
                print(f'PASS body style before first paint: {left=} {right=} {pixels=}; new navigation and Back', flush=True)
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
    parser.add_argument('exe', type=Path)
    parser.add_argument('--guest', action='store_true')
    args = parser.parse_args()
    run(args.exe, args.guest)
