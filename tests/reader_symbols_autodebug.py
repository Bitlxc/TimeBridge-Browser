"""Chinese Win98: compare UTF-8 reader symbols with the embedded glyphs."""
import argparse
from collections import Counter
from contextlib import ExitStack
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
import re
import sys
import tempfile
from threading import Thread
from time import monotonic, sleep

from PIL import Image, ImageChops

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools/auto_debug'))
from server import Coordinator, Handler, PUBLISHER, atomic_text, queue

BIND = '192.168.64.1'
DEVICE = 'win98-vm'
HOME = ROOT / 'build/auto-debug-vm-acceptance'
INK = (61, 57, 53)


def glyph_pairs():
    data = (ROOT / 'win32/ui_font/emoji_codes.inc').read_text(encoding='ascii')
    tables = {name: [int(x, 16) for x in re.findall(r'0x[0-9a-f]+', values)]
              for name, values in re.findall(r'(\w+)\[\]\s*=\s*\{([^}]+)\}', data)}
    aliases = dict(zip(tables['scalars'], tables['aliases'], strict=True))
    return [
        ('Circled', '\u24b8\u24cf', (aliases[0x24b8], aliases[0x24cf])),
        ('Keycaps', '#\ufe0f\u20e31\u20e3', (tables['keycaps'][0], tables['keycaps'][3])),
        ('Region', '\U0001f1fa\U0001f1f8', (tables['regions'][20*26+18],)),
        ('Tagged', '\U0001f3f4\U000e0067\U000e0062\U000e0065\U000e006e\U000e0067\U000e007f',
         (tables['tagged'][0],)),
        ('Join', '\U0001f469\u200d\u2695\ufe0f', (aliases[0x1f469], aliases[0x2695])),
        ('Shared', '\u2027\u00b7\u2600\ufe0f\xa9\ufe0f\xae\xb6',
         (aliases[0x2027], 0xb7, aliases[0x2600], aliases[0xa9], aliases[0xae], aliases[0xb6])),
        ('Glues', '\xa0\u202f', (0xe700, 0xe701)),
        ('Literal', '?', (0x3f,)),
    ]


def page(reference):
    rows = []
    for label, source, aliases in glyph_pairs():
        assert all(aliases), label
        text = ''.join(f'&#x{cp:x};' for cp in aliases) if reference else source
        rows.append(f'<div>{label} L{text}R End{label}</div>')
    glue = '&#xe701;' if reference else '\u202f'
    rows += [f'<div style="width:120px">Head BBBB{glue}GlueTail</div>',
             '<div style="width:120px">Head CCCC SpaceTail</div>',
             '<p><a href="/target">Open destination</a></p>']
    # Back exercises the reader history, not another server request.
    return ('<!doctype html><meta charset="utf-8"><title>Reader symbols</title>' +
            ''.join(rows)).encode('utf-8')


class Origin(BaseHTTPRequestHandler):
    def log_message(self, *_):
        pass

    def do_GET(self):
        self.server.hits[self.path] += 1
        body = self.server.pages.get(self.path)
        if body is None:
            self.send_error(404)
            return
        self.send_response(200)
        self.send_header('Content-Type', 'text/html; charset=utf-8')
        self.send_header('Content-Length', str(len(body)))
        self.end_headers()
        self.wfile.write(body)


def run(old, new):
    with tempfile.TemporaryDirectory(prefix='tb-symbols-') as temp, ExitStack() as stack:
        origin = stack.enter_context(ThreadingHTTPServer((BIND, 0), Origin))
        origin.hits = Counter()
        origin.pages = {'/utf8': page(False), '/alias': page(True), '/target': b'<h1>Independent destination</h1>'}
        coordinator = stack.enter_context(Coordinator((BIND, 8089), HOME))
        for service in (origin, coordinator):
            Thread(target=service.serve_forever, daemon=True).start()
            stack.callback(service.shutdown)
        script = Path(temp) / 'symbols.tbs'
        base = f'http://{BIND}:{origin.server_port}'
        lines = ['TBDEBUG 1', 'ON_FAILURE_SHOT failure', f'OPEN {base}/utf8',
                 'WAIT FIRST_PAINT 15000', 'LOG symbols-first', 'WAIT COMPLETE 15000', 'LOG symbols-complete',
                 *(f'ASSERT_VISIBLE "End{label}"' for label, _, _ in glyph_pairs()),
                 'ASSERT_VISIBLE "BBBB"', 'ASSERT_VISIBLE "GlueTail"', 'ASSERT_VISIBLE "CCCC"',
                 'ASSERT_VISIBLE "SpaceTail"', 'SHOT symbols', 'DRAG_READER 1 7 370 35',
                 'ASSERT_SELECTED "EndCircled"', 'SHOT selected', 'CLICK_TEXT "Open destination"',
                 'WAIT COMPLETE 15000', 'ASSERT_VISIBLE "Independent destination"', 'BACK',
                 'WAIT COMPLETE 15000', 'ASSERT_VISIBLE "EndCircled"', 'SHOT back',
                 f'OPEN {base}/alias', 'WAIT COMPLETE 15000', 'ASSERT_VISIBLE "EndCircled"', 'SHOT reference', 'EXIT']
        script.write_text('\n'.join(lines) + '\n', encoding='ascii')
        before = None
        for exe in (old, new):
            origin.hits.clear()
            job = Handler.find_job(HOME / DEVICE, queue(HOME, DEVICE, exe.resolve(), script, PUBLISHER, 8))
            print(exe.name, job, flush=True)
            result = job / 'result'
            try:
                deadline = monotonic() + 90
                while not (result / 'AGENT.LOG').exists():
                    if monotonic() >= deadline:
                        raise TimeoutError(job)
                    sleep(.2)
                log = (result / 'DEBUG.LOG').read_text()
                print(log, end='')
                assert (result / 'AGENT.LOG').read_text().splitlines() == ['state=exited', 'exit=0']
                assert (result / 'RESULT.TXT').read_text().splitlines() == [
                    'status=ok', f'line={len(lines)}', 'screenshots=4']
                assert origin.hits == Counter({'/utf8': 1, '/alias': 1, '/target': 1}), origin.hits

                def frame(label):
                    path, = result.glob(f'*-{label}.bmp')
                    with Image.open(path) as img:
                        return img.convert('RGB').crop((24, 100, 1000, 718))

                def probe(label):
                    found = re.search(rf'layout-probe {label} rows=.* x=(\d+) y=(\d+) visible=1', log)
                    assert found, label
                    return tuple(map(int, found.groups()))

                symbols = frame('symbols')
                assert ImageChops.difference(symbols, frame('back')).getbbox() is None
                assert ImageChops.difference(symbols, frame('selected')).getbbox()
                if before is None:
                    before = symbols
                    continue
                assert ImageChops.difference(symbols, frame('reference')).getbbox() is None
                for label, _, _ in glyph_pairs():
                    x, y = probe('End'+label)
                    # Layout coordinates are EDIT-relative; the centered drawing
                    # has an inset and a baseline offset. Exclude neighboring rows.
                    strip = (0, y+7, symbols.width, y+33)
                    different = ImageChops.difference(symbols.crop(strip), before.crop(strip)).getbbox()
                    if label == 'Literal':
                        assert different is None, 'ordinary question mark changed'
                    elif label != 'Glues':
                        assert different, label
                        a, b, c, d = different
                        assert INK in symbols.crop((a, y+7+b, c, y+7+d)).getdata(), label
                    print(label, (x, y), different, flush=True)
                assert probe('BBBB')[1] == probe('GlueTail')[1]
                assert probe('CCCC')[1] != probe('SpaceTail')[1]
                print('PASS: UTF-8 equals glyph reference, selection and Back; request counts', dict(origin.hits))
            finally:
                if not (result / 'AGENT.LOG').is_file():
                    atomic_text(job / 'cancel', 'cancel\n')


if __name__ == '__main__':
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('old', type=Path)
    cli.add_argument('new', type=Path)
    args = cli.parse_args()
    run(args.old, args.new)
