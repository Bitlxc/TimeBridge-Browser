"""Desktop/Win98 HTTP image tests and opt-in native HTTPS SQLite SVG acceptance."""
import argparse
from collections import Counter
from contextlib import ExitStack
import gzip
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
import re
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

TAG = '"sqlite-svg-static"'
SCRIPT = '''TBDEBUG 1
ON_FAILURE_SHOT failure
OPEN {base}/article/first
WAIT FIRST_PAINT 18000
LOG svg-first
WAIT COMPLETE 18000
ASSERT_VISIBLE "Figure at the top"
SHOT svg-first
OPEN {base}/article/second
WAIT COMPLETE 18000
LOG cached-svg
ASSERT_VISIBLE "Figure at the top"
SHOT svg-304
OPEN {base}/denied
WAIT COMPLETE 15000
ASSERT_VISIBLE "Policy suppressed figure"
ASSERT_VISIBLE "Denied image"
SHOT denied
OPEN {base}/invalid
WAIT COMPLETE 15000
LOG rejected-svg
ASSERT_TEXT "Broken image did not replace this article"
ASSERT_TEXT "Active SVG"
ASSERT_TEXT "Oversized SVG"
ASSERT_TEXT "Incorrect MIME"
SHOT invalid
OPEN {base}/look-like.svg
WAIT COMPLETE 15000
SHOT wrong-type
OPEN {base}/compressed.svg
WAIT COMPLETE 15000
SHOT gzip-svg
OPEN {base}/after
WAIT COMPLETE 15000
ASSERT_VISIBLE "After the image"
EXIT
'''
PUBLIC = '''TBDEBUG 1
ON_FAILURE_SHOT failure
OPEN https://www.sqlite.org/lang.html
WAIT COMPLETE 85000
LOG sqlite-inline
ASSERT_TEXT "Small. Fast. Reliable."
SHOT sqlite-article
OPEN https://www.sqlite.org/images/sqlite370_banner.svg
WAIT COMPLETE 55000
LOG sqlite-standalone
SHOT sqlite-direct
EXIT
'''
TIMING = '''TBDEBUG 1
OPEN {base}/article/timing
WAIT FIRST_PAINT 18000
LOG svg-first
WAIT COMPLETE 18000
LOG svg-complete
SHOT timing
EXIT
'''


class Origin(BaseHTTPRequestHandler):
    def log_message(self, *_):
        pass

    def do_GET(self):
        path = self.path
        validator = self.headers.get('If-None-Match')
        self.server.hits.append((path, validator))
        status, mime, headers = 200, 'text/html; charset=utf-8', {}
        if path.startswith('/article/'):
            content = b'<h1>Figure at the top</h1><img src="/figure?q=1" alt="Logo fallback"><p>Keep reading</p>'
        elif path == '/denied':
            content = b'<h1>Policy suppressed figure</h1><img src="/not-requested.svg" alt="Denied image">'
            headers['Content-Security-Policy'] = "img-src 'none'"
        elif path == '/invalid':
            content = (b'<p>Broken image did not replace this article</p><img src="/active.svg" alt="Active SVG">'
                       b'<img src="/huge.svg" alt="Oversized SVG"><img src="/wrong.svg" alt="Incorrect MIME">')
        elif path == '/active.svg':
            mime = 'image/svg+xml'
            content = (b'<svg xmlns="http://www.w3.org/2000/svg" width="100" height="100">'
                       b'<rect width="100" height="100" fill="red"/><image href="/not-requested.svg"/>'
                       b'<script/></svg>')
        elif path == '/huge.svg':
            mime, content = 'image/svg+xml', self.server.svg.ljust(65537, b' ')
        elif path in ('/wrong.svg', '/look-like.svg'):
            mime, content = 'text/plain', self.server.svg
        elif path == '/figure?q=1':
            mime, content = 'image/svg+xml', self.server.svg
            headers['ETag'] = TAG
            if validator == TAG:
                status, content = 304, b''
        elif path == '/compressed.svg':
            mime, content = 'image/svg+xml', gzip.compress(self.server.svg)
            headers['Content-Encoding'] = 'gzip'
        elif path == '/after':
            content = b'<h1>After the image</h1>'
        else:
            self.send_error(404)
            return
        self.send_response(status)
        self.send_header('Content-Type', mime)
        self.send_header('Content-Length', str(len(content)))
        for k, v in headers.items():
            self.send_header(k, v)
        self.end_headers()
        try:
            self.wfile.write(content)
        except (ConnectionResetError, BrokenPipeError, ConnectionAbortedError):
            pass    # MIME/length rejection may close after headers.


def picture(path):
    return np.asarray(Image.open(path).convert('RGB'), dtype=np.int16)


def blue(data):
    r, g, b = data.transpose(2, 0, 1)
    return (r < 90) & (g > 80) & (b > 150) & (b-g > 40)


def region(data):
    ys, xs = np.where(blue(data))
    assert len(xs) > 200, 'SQLite blue figure missing'
    return (xs.min(), ys.min(), xs.max()+1, ys.max()+1), len(xs)


def compare(result, label, reference=None):
    shot = next(result.glob(f'*-{label}.bmp'))
    # Ignore native browser chrome and the scroll track.
    pixels = picture(shot)[94:725, 0:1000]
    if reference is None:
        return region(pixels)
    (x, y, _, _), n = region(pixels)
    (rx, ry, _, _), expected = region(reference)
    assert abs(n-expected)<expected*.02, (n, expected)
    h, w, _ = reference.shape
    # Native reader may clip outer white image margin at the content edge.
    left, top = x-rx, y-ry
    l, t = max(0,-left), max(0,-top)
    crop = pixels[top+t:top+h, left+l:left+w]
    assert crop.shape == reference[t:,l:].shape, crop.shape
    error = np.abs(crop-reference[t:,l:]).mean()
    assert error < 2, (label, error)
    return float(error)


def check(a):
    bind, device = ('192.168.64.1', 'win98-vm') if a.guest else ('127.0.0.1', 'desktop')
    with ExitStack() as stack:
        stage = Path(stack.enter_context(tempfile.TemporaryDirectory(prefix='tb-static-svg-')))
        output = a.output or ROOT / 'output'
        output.mkdir(parents=True, exist_ok=True)
        home = ROOT / 'build/auto-debug-vm-acceptance' if a.guest else stage / 'host'
        origin = stack.enter_context(ThreadingHTTPServer((bind, 0), Origin))
        origin.hits, origin.svg = [], a.svg.read_bytes()
        service = stack.enter_context(Coordinator((bind, 8089 if a.guest else 0), home))
        for server in (origin, service):
            Thread(target=server.serve_forever, daemon=True).start()
            stack.callback(server.shutdown)
        process, job = None, None
        try:
            if not a.guest:
                runner = stage / 'runner'
                runner.mkdir()
                shutil.copyfile(ROOT / 'build/tbagent.exe', runner / 'tbagent.exe')
                register(home, device, bind, service.server_port, runner / 'AGENT.INI')
                process = subprocess.Popen([str(runner / 'tbagent.exe')], cwd=runner)
            base = f'http://{bind}:{origin.server_port}'
            reference = picture(a.reference)
            cases = [('local', SCRIPT, a.exe)]
            if a.public:
                cases.append(('public', PUBLIC, a.exe))
            if a.baseline:
                cases += [('timing-old', TIMING, a.baseline), ('timing-new', TIMING, a.exe)]
            for label, template, exe in cases:
                origin.hits.clear()
                script = stage / f'{label}.tbs'
                script.write_text(template.format(base=base), encoding='ascii')
                job = Handler.find_job(home / device, queue(home, device, exe.resolve(), script, PUBLISHER, 8))
                print(label, job, flush=True)
                result = job / 'result'
                deadline = time.monotonic() + 170
                while not (result / 'AGENT.LOG').is_file():
                    if time.monotonic() >= deadline:
                        raise TimeoutError(job)
                    time.sleep(.25)
                report = (result / 'RESULT.TXT').read_text().splitlines()
                log = (result / 'DEBUG.LOG').read_text()
                print(log, end='')
                assert report[0]=='status=ok', (report, origin.hits)
                if label=='local':
                    assert Counter(path for path, _ in origin.hits)==Counter([
                        '/article/first', '/article/second', '/figure?q=1', '/figure?q=1', '/denied',
                        '/invalid', '/active.svg', '/huge.svg', '/wrong.svg', '/look-like.svg', '/compressed.svg', '/after']), origin.hits
                    assert [v for p,v in origin.hits if p=='/figure?q=1']==[None,TAG], origin.hits
                    assert 'IMG active.svg: decode failed' in log and 'IMG huge.svg: Response exceeds size limit' in log, log
                    assert len(re.findall(r'IMG figure: decoded', log))==2, log
                    for name in ('svg-first','svg-304','gzip-svg'):
                        print(name, 'mean pixel error vs native decoder', compare(result, name, reference))
                    for name in ('denied','invalid','wrong-type'):
                        assert not blue(picture(next(result.glob(f'*-{name}.bmp')))[94:725,0:1000]).any(), name
                if label=='public':
                    assert re.search(r'IMG sqlite370_banner.svg: decoded \(\d+ bytes\)',log), log
                    for name in ('sqlite-article', 'sqlite-direct'):
                        print(name, compare(result, name))
                        Image.open(next(result.glob(f'*-{name}.bmp'))).save(output / f'{device}-{name}.png')
                    print('SQLite standalone pixel error', compare(result,'sqlite-direct',reference))
                    if a.inline_reference:
                        print('SQLite article pixel error', compare(result,'sqlite-article',picture(a.inline_reference)))
                if label.startswith('timing-'):
                    assert [p for p,_ in origin.hits]==['/article/timing','/figure?q=1'], origin.hits
                    print('timing', re.findall(r'^\d+ ms .*svg-(?:first|complete) line.*$', log,re.M))
                print('PASS', label, flush=True)
        finally:
            if job is not None and not (job / 'result/AGENT.LOG').is_file():
                atomic_text(job / 'cancel', 'cancel\n')
            if process is not None and process.poll() is None:
                process.terminate()
                process.wait(timeout=8)


if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('exe', type=Path)
    p.add_argument('--svg', type=Path, default=ROOT / 'build/sqlite-logo-origin-probe.svg')
    p.add_argument('--reference', type=Path, default=ROOT / 'output/sqlite-svg-reference.png')
    p.add_argument('--inline-reference', type=Path, help='native decoder output at the original author size (200x101)')
    p.add_argument('--output', type=Path)
    p.add_argument('--guest', action='store_true')
    p.add_argument('--public', action='store_true')
    p.add_argument('--baseline', type=Path)
    check(p.parse_args())
