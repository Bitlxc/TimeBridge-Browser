"""Equal CSS em/rem and px pairs on the Win98 article layout and image path."""
import argparse
from collections import Counter
from contextlib import ExitStack
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
from threading import Thread
from time import monotonic, sleep

from PIL import Image, ImageChops
from image_priority_window import png

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools/auto_debug'))
from server import Coordinator, Handler, PUBLISHER, atomic_text, queue, register

SIGNALS = ((18, 157, 112), (189, 29, 106), (65, 89, 217))
IMAGES = dict(zip(('/root.png', '/inline.png', '/cap.png'), (png(color, (160, 80)) for color in SIGNALS)))
GEOMETRY = ((96, 48), (42, 21), (72, 36))
UNITS = {
    '/relative': ('2rem', '1.5em', '3rem', '0rem'),
    '/pixel': ('48px', '42px', '72px', '0px'),
}
DOCUMENT = (ROOT / 'tests/fixtures/font-relative-dim.html').read_bytes()


def page(path):
    raw = DOCUMENT
    for token, length in zip(('ROOT_HEIGHT', 'LOCAL_WIDTH', 'CAP_WIDTH', 'ZERO_WIDTH'), UNITS[path]):
        raw = raw.replace(f'@{token}@'.encode(), length.encode())
    return raw


class Origin(BaseHTTPRequestHandler):
    def log_message(self, *_):
        pass

    def do_GET(self):
        self.server.hits[self.path] += 1
        if self.path in UNITS:
            mime, body = 'text/html', page(self.path)
        elif self.path in IMAGES:
            mime, body = 'image/png', IMAGES[self.path]
        elif self.path == '/zero.png':
            mime, body = 'image/png', IMAGES['/cap.png']
        elif self.path == '/target':
            mime, body = 'text/html', b'<h2>Relative geometry destination</h2>'
        else:
            return self.send_error(404)
        self.send_response(200)
        self.send_header('Content-Type', mime)
        self.send_header('Content-Length', str(len(body)))
        self.end_headers()
        self.wfile.write(body)


def frame(result, label):
    path, = result.glob(f'*-{label}.bmp')
    with Image.open(path) as im:
        return im.convert('RGB').crop((24, 102, 992, 710))


def dimensions(image, color, *, at=None):
    points = [(i % image.width, i // image.width) for i, pixel in enumerate(image.getdata())
              if pixel == color and (at is None or i // image.width < at)]
    x, y = zip(*points)
    area = (max(x)-min(x)+1, max(y)-min(y)+1)
    assert len(points) == area[0]*area[1], (color, area, len(points))
    return area, max(y)+1


def run(a):
    bind, device = ('192.168.64.1', 'win98-vm') if a.guest else ('127.0.0.1', 'desktop')
    with tempfile.TemporaryDirectory(prefix='tb-font-relative-') as temp, ExitStack() as stack:
        stage = Path(temp)
        home = ROOT / 'build/auto-debug-vm-acceptance' if a.guest else stage / 'host'
        origin = stack.enter_context(ThreadingHTTPServer((bind, 0), Origin))
        origin.hits = Counter()
        coordinator = stack.enter_context(Coordinator((bind, 8089 if a.guest else 0), home))
        if not a.guest:
            shutil.copyfile(ROOT / 'build/tbagent.exe', stage / 'tbagent.exe')
            register(home, device, bind, coordinator.server_port, stage / 'AGENT.INI')
            with (stage / 'AGENT.INI').open('a') as config:
                config.write('Once=1\n')
        for service in (origin, coordinator):
            Thread(target=service.serve_forever, daemon=True).start()
            stack.callback(service.shutdown)
        lines = ['TBDEBUG 1', 'ON_FAILURE_SHOT failure']
        for label in ('relative', 'pixel'):
            lines += [f'OPEN http://{bind}:{origin.server_port}/{label}', 'WAIT FIRST_PAINT 18000',
                      f'LOG {label}-first', 'WAIT COMPLETE 18000', f'LOG {label}-complete',
                      'ASSERT_VISIBLE "Relative image geometry"', 'ASSERT_VISIBLE "Open target"']
            if not a.baseline or label != 'relative':
                lines += ['ASSERT_VISIBLE "Zero fallback marker"']
            lines.append(f'SHOT {label}')
        lines += ['CLICK_TEXT "Open target"', 'WAIT COMPLETE 18000', 'LOG target-loaded',
                  'ASSERT_VISIBLE "Relative geometry destination"', 'BACK', 'WAIT COMPLETE 18000',
                  'ASSERT_VISIBLE "Open target"', 'SHOT restored', 'EXIT']
        script = stage / 'font-relative-dim.tbs'
        script.write_text('\n'.join(lines) + '\n', encoding='ascii')
        job = Handler.find_job(home / device, queue(home, device, a.exe.resolve(), script, PUBLISHER, 8))
        result = job / 'result'
        runner = None
        try:
            if not a.guest:
                runner = subprocess.Popen([str(stage / 'tbagent.exe')], cwd=stage)
            deadline = monotonic() + 100
            while not (result / 'AGENT.LOG').is_file():
                if monotonic()>=deadline or (runner is not None and runner.poll() is not None):
                    raise RuntimeError(job)
                sleep(.2)
            if not a.guest:
                stored = ROOT / 'build/font-relative-dim-desktop' / job.name / 'result'
                shutil.copytree(result, stored, dirs_exist_ok=True)
                result = stored
            print(result, flush=True)
            log = (result / 'DEBUG.LOG').read_text()
            print(log, end='')
            assert (result / 'AGENT.LOG').read_text().splitlines() == ['state=exited', 'exit=0']
            assert (result / 'RESULT.TXT').read_text().splitlines() == [
                'status=ok', f'line={len(lines)}', 'screenshots=3']
            want = Counter({'/relative': 1,'/pixel': 1,'/target': 1, **dict.fromkeys(IMAGES, 2)})
            if a.baseline:
                want['/zero.png'] = 1
            assert origin.hits == want, origin.hits
            relative, pixel, restored = (frame(result, label) for label in ('relative', 'pixel', 'restored'))
            assert tuple(dimensions(pixel, c)[0] for c in SIGNALS) == GEOMETRY
            if a.baseline:
                assert dimensions(relative, SIGNALS[0])[0] != GEOMETRY[0]
            else:
                assert tuple(dimensions(relative,c)[0] for c in SIGNALS) == GEOMETRY
                assert ImageChops.difference(relative, pixel).getbbox() is None
            assert ImageChops.difference(pixel, restored).getbbox() is None
            print('PASS: source fetch counts, concrete image geometry, unit parity and Back pixels')
        finally:
            if not (job/'result/AGENT.LOG').is_file():
                atomic_text(job/'cancel','cancel\n')
            if runner is not None and runner.poll() is None:
                runner.wait(timeout=8)


if __name__ == '__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('exe', type=Path)
    p.add_argument('--guest', action='store_true')
    p.add_argument('--baseline', action='store_true', help='measure old readable fallback without unit parity')
    run(p.parse_args())
