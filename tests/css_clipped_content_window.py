"""Check clipped CSS boxes through the signed reader and its native hit map."""
from collections import Counter
import ctypes as ct
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
import sys
import tempfile
from threading import Thread

from PIL import ImageGrab
from page_packages import click
from search_home_window import children, nav, root, sample, send, signed_browser, ui, until


class Origin(SimpleHTTPRequestHandler):
    def __init__(self, *args):
        super().__init__(*args, directory=str(sample))

    def do_GET(self):
        self.server.hits[self.path] += 1
        super().do_GET()

    def log_message(self, *args):
        pass


def check(exe):
    with ThreadingHTTPServer(('127.0.0.1', 0), Origin) as site, tempfile.TemporaryDirectory() as tmp:
        site.hits = Counter()
        worker = Thread(target=site.serve_forever, daemon=True)
        worker.start()
        try:
            with signed_browser(exe, tmp) as (win, address):
                url = f'http://127.0.0.1:{site.server_port}/css-clipped-content.html'
                nav(win, address, url)

                def read(marker):
                    for edit, cls in children(win):
                        if edit == address or cls != b'edit' or not ui.IsWindowVisible(edit):
                            continue
                        buf = ct.create_unicode_buffer(1024)
                        ui.SendMessageW(edit, 13, len(buf), ct.cast(buf, ct.c_void_p))
                        if marker in buf.value:
                            return edit, buf.value

                def pos(edit, text, label):
                    packed = send(edit, 0xd6, text.index(label), 0)
                    assert packed != -1, label
                    return packed & 65535, ct.c_short(packed >> 16).value

                marker = 'Open released document'
                edit, text = until(lambda: read(marker))
                assert site.hits['/css-clipped-content.css'] == 1 and not site.hits['/not-an-image.png'], site.hits
                expected = ['Before clipped content', 'After clipped content', 'Visible override',
                            'Round clip remains readable', 'Legacy static note',
                            'Partial clip remains readable', marker]
                assert text.splitlines() == expected, repr(text)
                points = [pos(edit, text, label) for label in expected]
                assert len({x for x, _ in points}) == 1, points
                assert all(y2-y1 == 24 for (_, y1), (_, y2) in zip(points, points[1:])), points
                if 'PinkGreen' in exe:
                    ImageGrab.grab(window=win).save(root / 'output/css-clipped-content-desktop.png')
                x, y = points[-1]
                point = x + 4 | ((y + 6) << 16)
                send(edit, 0x201, 1, point)
                send(edit, 0x202, 0, point)
                until(lambda: read('Wrapped cell link target'))
                click(win, 193, 23)
                back_edit, back_text = until(lambda: read(marker))
                assert back_text == text and pos(back_edit, back_text, marker) == (x, y)
                assert site.hits['/table-wrapped-target.html'] == 1 and not site.hits['/not-a-page.html'], site.hits
                print('PASS', exe, 'zero-area clips, explicit reveal, contiguous rows, hit test and Back')
        finally:
            site.shutdown()
            worker.join()


if __name__ == '__main__':
    for name in sys.argv[1:]:
        check(name)
