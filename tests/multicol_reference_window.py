"""Compare balanced, width-driven list fragmentation with Edge at a fixed viewport.

The wide list should split without rearranging source text. The narrow list
should retain its original single-column geometry.
"""
from collections import Counter
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from threading import Thread
import argparse
import ctypes as ct
import tempfile

from PIL import ImageGrab
from search_home_window import children, nav, root, send, signed_browser, ui, until


FIXTURE = Path(__file__).resolve().parent / 'fixtures' / 'multicol-reference-list.html'
MARKERS = ('Wide alpha entry', 'Wide beta entry', 'Wide gamma entry', 'Wide delta entry',
           'Narrow first entry', 'Narrow second entry', 'After the first list')


class FixtureOrigin(SimpleHTTPRequestHandler):
    def __init__(self, *args, **kwargs):
        super().__init__(*args, directory=str(FIXTURE.parent), **kwargs)

    def log_message(self, *_):
        pass

    def do_GET(self):
        self.server.hits[self.path] += 1
        if self.path == '/' + FIXTURE.name:
            super().do_GET()
        else:
            self.send_error(404)


def check_geometry(points):
    a, b, c, d, first, second, after = points
    assert a[0] == b[0] and a[1] < b[1] and a[0] < c[0], points
    assert c[0] == d[0] and (c[1], d[1]) == (a[1], b[1]), points
    assert first[0] == second[0] and first[1] < second[1], points
    assert b[1] < after[1] < first[1], points


def check_edge():
    from playwright.sync_api import sync_playwright
    with sync_playwright() as pw:
        browser = pw.chromium.launch(channel='msedge', headless=True)
        page = browser.new_page(viewport={'width': 1024, 'height': 768}, device_scale_factor=1)
        page.set_content(FIXTURE.read_text(encoding='ascii'))
        ids = ('wide-one', 'wide-two', 'wide-three', 'wide-four', 'narrow-one', 'narrow-two', 'after')
        boxes = [page.locator(f'#{ident}').bounding_box() for ident in ids]
        points = [(r['x'], r['y']) for r in boxes]
        page.screenshot(path=str(root / 'output/multicol-reference-edge.png'))
        browser.close()
    print('Edge', dict(zip(MARKERS, points)), flush=True)
    check_geometry(points)


def check_native(exe):
    with (tempfile.TemporaryDirectory() as tmp,
          ThreadingHTTPServer(('127.0.0.1', 0), FixtureOrigin) as site,
          signed_browser(exe, tmp) as (win, addr)):
        site.hits = Counter()
        thread = Thread(target=site.serve_forever, daemon=True)
        thread.start()
        try:
            nav(win, addr, f'http://127.0.0.1:{site.server_port}/{FIXTURE.name}')

            def read():
                for h, kind in children(win):
                    if h != addr and kind == b'edit' and ui.IsWindowVisible(h):
                        text = ct.create_unicode_buffer(4096)
                        ui.SendMessageW(h, 13, len(text), ct.cast(text, ct.c_void_p))
                        if 'Delta definition' in text.value:
                            return h, text.value

            edit, text = until(read)
            assert [text.index(marker) for marker in MARKERS[:4]] == sorted(text.index(marker) for marker in MARKERS[:4])
            points = []
            for marker in MARKERS:
                xy = send(edit, 0xd6, text.index(marker), 0)
                assert xy != -1, marker
                points.append((xy & 65535, ct.c_short(xy >> 16).value))
            assert site.hits == Counter({'/' + FIXTURE.name: 1}), site.hits
            ImageGrab.grab(window=win).save(root / 'output/multicol-reference-timebridge.png')
            print('TimeBridge', dict(zip(MARKERS, points)), flush=True)
            check_geometry(points)
        finally:
            site.shutdown()
            thread.join()


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('exe', help='signed EXE filename in build/')
    parser.add_argument('--edge', action='store_true', help='also check the reference layout in Edge')
    args = parser.parse_args()
    if args.edge:
        check_edge()
    check_native(args.exe)
