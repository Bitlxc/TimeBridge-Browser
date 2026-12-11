"""Compare published block geometry, transparency and history on desktop or Win98."""
import argparse
from collections import Counter
from contextlib import ExitStack
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from io import BytesIO
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
from threading import Thread
import time

from PIL import Image, ImageChops

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools/auto_debug'))
from server import Coordinator, Handler, PUBLISHER, atomic_text, queue, register

DARK, LIGHT, SIGNAL = (18, 52, 81), (232, 204, 150), (223, 27, 73)
LEFT, RIGHT = (23, 61, 49), (102, 52, 77)
PAGE = (ROOT / 'tests/fixtures/block-surface.html').read_bytes().replace(
    b'<!--REPEATED-->', b''.join(f'<p>Filler paragraph {i:02}</p>'.encode() for i in range(44)))
FALLBACK = (b'<h1>Native fallback heading</h1><section style="background-color:#123451">'
            b'<img src=/mark.png alt="Matte replacement text"></section>'
            b'<img src=/mark.png alt="Plain image replacement">' + b'<br>' * 4100 + b'<p>Tail text</p>')
SCRIPT = '''TBDEBUG 1
ON_FAILURE_SHOT failure
OPEN {base}/surfaces
WAIT FIRST_PAINT 18000
LOG surface-first
WAIT COMPLETE 18000
LOG surface-complete
ASSERT_VISIBLE "Dark surface heading"
ASSERT_VISIBLE "Outside sibling"
ASSERT_ABSENT "First matte fallback"
ASSERT_ABSENT "Second matte fallback"
SHOT initial
JUMP "Second sample marker"
ASSERT_VISIBLE "Left card text"
ASSERT_VISIBLE "Right card text"
SHOT tail
CLICK_TEXT "Left card ends"
WAIT COMPLETE 18000
LOG surface-next
ASSERT_VISIBLE "Independent destination"
BACK
WAIT COMPLETE 18000
ASSERT_VISIBLE "Left card text"
ASSERT_VISIBLE "Right card text"
SHOT returned
'''
FALLBACK_SCRIPT = '''OPEN {base}/fallback
WAIT COMPLETE 18000
ASSERT_VISIBLE "Native fallback heading"
ASSERT_VISIBLE "Matte replacement text"
ASSERT_ABSENT "Plain image replacement"
SHOT fallback
'''


class Origin(BaseHTTPRequestHandler):
    def log_message(self, *_):
        pass

    def do_GET(self):
        self.server.hits[self.path] += 1
        reply = {'/surfaces': ('text/html; charset=utf-8', PAGE), '/mark.png': ('image/png', self.server.mark),
                 '/after': ('text/html', b'<p>Independent destination</p>'),
                 '/fallback': ('text/html', FALLBACK)}
        if self.path not in reply:
            return self.send_error(404)
        mime, content = reply[self.path]
        self.send_response(200)
        self.send_header('Content-Type', mime)
        self.send_header('Content-Length', str(len(content)))
        self.end_headers()
        self.wfile.write(content)


def crop(result, name):
    with Image.open(next(result.glob(f'*-{name}.bmp'))) as frame:
        return frame.convert('RGB').crop((30, 100, 985, 722))


def pixels(image, color):
    points = [(i % image.width, i // image.width) for i, c in enumerate(image.getdata()) if c == color]
    assert points, color
    x, y = zip(*points)
    return min(x), min(y), max(x)+1, max(y)+1, len(points)


def check_pixels(result):
    first = crop(result, 'initial')
    dl, dt, dr, db, count = pixels(first, DARK)
    il, it, ir, ib, _ = pixels(first, LIGHT)
    assert (dr-dl, ir-il, il-dl) == (532, 254, 44), (dl, dr, il, ir)
    assert dl < il < ir < dr and dt < it < ib < db and count > 15000
    # The child's outer margins show its parent, both horizontally and vertically.
    assert first.getpixel((il-1, it+2)) == DARK and first.getpixel((ir, it+2)) == DARK
    assert first.getpixel((ir-4, it-1)) == DARK and first.getpixel((ir-4, ib)) == DARK
    assert first.getpixel((dr, dt+1)) != DARK and first.getpixel((dr-1, db)) != DARK
    signals = Counter((i // first.width) for i, c in enumerate(first.getdata()) if c == SIGNAL)
    assert len(signals) == 16 and set(signals.values()) == {8}, signals
    rows = sorted(signals)
    for group, matte in ((rows[:8], DARK), (rows[8:], LIGHT)):
        y = group[0]
        x = next(i for i in range(first.width) if first.getpixel((i,y)) == SIGNAL)
        # Adjacent fully transparent pixels in the same image decode lie in their author matte.
        assert first.getpixel((x-3,y)) == matte and first.getpixel((x+12,y)) == matte, (x,y,matte)
    tail = crop(result, 'tail')
    ll, lt, lr, lb, _ = pixels(tail, LEFT)
    rl, rt, rr, rb, _ = pixels(tail, RIGHT)
    assert (lr-ll, rl-lr, rr-rl, lt-rt) == (210, 24, 326, 0), (ll, lr, rl, rr, lt, rt)
    assert lb > rb and tail.getpixel((lr+5,lt+5)) not in (LEFT, RIGHT)
    assert ImageChops.difference(tail, crop(result, 'returned')).getbbox() is None
    fallback = crop(result, 'fallback')
    assert pixels(fallback, SIGNAL)[-1] == 64 and DARK not in set(fallback.getdata())
    print('PASS: padding/margins, two mattes, Flex gaps, Back pixels and native fallback')


def run(args):
    with tempfile.TemporaryDirectory(prefix='tb-block-surface-') as path, ExitStack() as stack:
        work = Path(path)
        home = ROOT / 'build/auto-debug-vm-acceptance' if args.guest else work / 'host'
        bind, device = ('192.168.64.1', 'win98-vm') if args.guest else ('127.0.0.1', 'desktop')
        origin = stack.enter_context(ThreadingHTTPServer((bind, 0), Origin))
        server = stack.enter_context(Coordinator((bind, 8089 if args.guest else 0), home))
        mark = Image.new('RGBA', (40, 20))
        mark.paste((*SIGNAL, 255), (16, 6, 24, 14))
        encoded = BytesIO()
        mark.save(encoded, format='PNG')
        origin.mark, origin.hits = encoded.getvalue(), Counter()
        runner, job = None, None
        script = work / 'block-surface.tbs'
        body = SCRIPT + ('' if args.timing_only else FALLBACK_SCRIPT) + 'EXIT\n'
        script.write_text(body.format(base=f'http://{bind}:{origin.server_port}'), encoding='ascii')
        if not args.guest:
            shutil.copyfile(ROOT / 'build/tbagent.exe', work / 'tbagent.exe')
            register(home, device, bind, server.server_port, work / 'AGENT.INI')
            with (work / 'AGENT.INI').open('a') as config:
                config.write('Once=1\n')
        for service in (origin, server):
            Thread(target=service.serve_forever, daemon=True).start()
            stack.callback(service.shutdown)
        try:
            job = Handler.find_job(home / device, queue(home, device, args.exe.resolve(), script, PUBLISHER, 8))
            result = job / 'result'
            if not args.guest:
                runner = subprocess.Popen([str(work / 'tbagent.exe')], cwd=work)
            deadline = time.monotonic()+100
            while not (result / 'AGENT.LOG').is_file():
                if time.monotonic()>deadline or (runner is not None and runner.poll() is not None):
                    raise RuntimeError(f'No artifacts: {job}')
                time.sleep(.1)
            if not args.guest:
                saved = ROOT / 'build/block-surface-desktop' / job.name / 'result'
                shutil.copytree(result, saved, dirs_exist_ok=True)
                result = saved
            print(result, flush=True)
            log = (result / 'DEBUG.LOG').read_text()
            print('Timing:', re.findall(r'^.*(?:surface-first|surface-complete|surface-next|NAV prepared).*$', log, re.M))
            assert (result / 'AGENT.LOG').read_text().splitlines() == ['state=exited', 'exit=0'], log
            screenshots = 3 if args.timing_only else 4
            assert (result / 'RESULT.TXT').read_text().splitlines() == [
                'status=ok', f'line={len(body.splitlines())}', f'screenshots={screenshots}'], log
            hits = Counter({'/surfaces': 1, '/mark.png': 1, '/after': 1})
            if not args.timing_only:
                hits.update({'/fallback': 1, '/mark.png': 1})
            assert origin.hits == hits, origin.hits
            for card in ('Left card text', 'Right card text'):
                coordinates = re.findall(rf'layout-probe {card} .*? (top=.*) visible=1', log)
                assert len(coordinates) == 2 and coordinates[0] == coordinates[1], coordinates
            if not args.timing_only:
                check_pixels(result)
        finally:
            if job and not (job / 'result/AGENT.LOG').is_file():
                atomic_text(job / 'cancel', 'cancel\n')
            if runner is not None and runner.poll() is None:
                runner.wait(timeout=8)


if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('exe', type=Path)
    p.add_argument('--guest', action='store_true')
    p.add_argument('--timing-only', action='store_true', help='measure baseline without requiring new paint')
    run(p.parse_args())
