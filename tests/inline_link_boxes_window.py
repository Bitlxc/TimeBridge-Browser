"""Inline box advances are shared by selection, anti-aliased paint and hit testing."""
from collections import Counter
from contextlib import ExitStack
import ctypes as ct
from http.server import ThreadingHTTPServer
import sys
import tempfile
from threading import Thread

from PIL import ImageGrab

from document_structure_window import Origin
from page_packages import click
from search_home_window import children, nav, root, send, signed_browser, ui, until


class InlineOrigin(Origin):
    paths = {**Origin.paths, '/inline-link-boxes.html': 'text/html; charset=utf-8'}

    def do_GET(self):
        if self.path == '/inline-link-boxes.html' and getattr(self.server, 'revised', False):
            self.server.hits[self.path] += 1
            body = (root / 'demo/folio/sample/inline-link-boxes.html').read_bytes().replace(
                b'<a class="chip" href="first"><b>',
                b'<a class="chip" href="first" style="padding-left:16px"><b>', 1)
            self.send_response(200)
            self.send_header('Content-Type', self.paths[self.path])
            self.send_header('Content-Length', str(len(body)))
            self.end_headers()
            self.wfile.write(body)
            return
        if self.path not in ('/first', '/second'):
            return super().do_GET()
        self.server.hits[self.path] += 1
        body = f'<p>Target {self.path}</p>'.encode()
        self.send_response(200)
        self.send_header('Content-Type', 'text/html; charset=utf-8')
        self.end_headers()
        self.wfile.write(body)


def check(exe):
    with ExitStack() as stack:
        tmp = stack.enter_context(tempfile.TemporaryDirectory())
        site = stack.enter_context(ThreadingHTTPServer(('127.0.0.1', 0), InlineOrigin))
        site.hits = Counter()
        worker = Thread(target=site.serve_forever, daemon=True)
        worker.start()
        stack.callback(worker.join)
        stack.callback(site.shutdown)
        win, addr = stack.enter_context(signed_browser(exe, tmp))

        def read(marker):
            for h, kind in children(win):
                if h != addr and kind == b'edit' and ui.IsWindowVisible(h):
                    buf = ct.create_unicode_buffer(4096)
                    ui.SendMessageW(h, 13, len(buf), ct.cast(buf, ct.c_void_p))
                    if marker in buf.value:
                        return h, buf.value

        url = f'http://127.0.0.1:{site.server_port}/inline-link-boxes.html'
        nav(win, addr, url)
        edit, text = until(lambda: read('End of inline sample'))

        def pos(mark):
            p = send(edit, 0xd6, text.index(mark), 0)
            assert p != -1
            return p & 65535, ct.c_short(p >> 16).value

        assert 'AlphaBetaTail' in text and 'DocsCode' in text, text
        ax, ay = pos('Alpha')
        bx, by = pos('Beta')
        dx, dy = pos('Docs')
        cx, cy = pos('Code')
        assert ax - pos('Left edge')[0] == 12 and ay == by, (ax, ay, bx, by, text)
        assert pos('Archive')[1] > pos('Library')[1] and pos('Archive')[0] == pos('Library')[0]
        assert cx > dx and cy == dy and pos('Stable one')[0] == pos('Stable two')[0]

        def pixel_checks():
            im = ImageGrab.grab(window=edit).convert('RGB')
            for x, y, c in ((ax-8, ay+5, (219, 228, 238)), (bx-5, by+5, (234, 220, 207)),
                            (dx-8, dy+5, (219, 228, 238)), (cx-5, cy+5, (234, 220, 207))):
                if im.getpixel((x, y)) != c:
                    return False
            return True

        until(pixel_checks)
        if 'PinkGreen' in exe:
            ImageGrab.grab(window=win).save(root / 'output/inline-link-boxes-desktop.png')

        def xy(x, y):
            return x | ((y+5) << 16)

        send(edit, 0x201, 1, xy(ax, ay))
        send(edit, 0x200, 1, xy(bx, by))
        send(edit, 0x202, 0, xy(bx, by))
        selection = send(edit, 0xb0, 0, 0)
        assert (selection & 65535, selection >> 16) == (text.index('Alpha'), text.index('Beta'))
        assert not site.hits['/first'] and not site.hits['/second']

        for x, y, path in ((bx-5, by, '/second'), (cx-5, cy, '/second'), (ax-8, ay, '/first')):
            send(edit, 0x201, 1, xy(x, y))
            send(edit, 0x202, 0, xy(x, y))
            until(lambda: read('Target '+path))
            click(win, 193, 23)
            edit, text = until(lambda: read('End of inline sample'))
            assert pos('Alpha') == (ax, ay) and pos('Code') == (cx, cy)

        assert site.hits['/first'] == 1 and site.hits['/second'] == 2
        old_text = text
        site.revised = True
        requests = site.hits['/inline-link-boxes.html']
        nav(win, addr, url)
        until(lambda: site.hits['/inline-link-boxes.html'] > requests)

        def revised():
            nonlocal edit, text
            result = read('End of inline sample')
            if not result:
                return False
            edit, text = result
            return pos('Alpha')[0] == ax+4

        until(revised)
        assert text == old_text
        print('PASS', exe, '12px em padding, narrow wrap, table stops, shared paint/hit, original text, Back and padding cache invalidation')


if __name__ == '__main__':
    for name in sys.argv[1:]:
        check(name)
