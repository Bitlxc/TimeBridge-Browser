"""Check first-screen publication, incremental append and navigation cancellation over HTTP."""
from collections import Counter
import ctypes as ct
from ctypes import wintypes as wt
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import sys
import tempfile
from threading import Thread
import time

from PIL import ImageGrab

from page_packages import click
from search_home_window import children, nav, send, signed_browser, ui, until


def long_article(mixed=False):
    # Separate style bands leave time for multiple independent input events
    # even when the guest's timer granularity is coarser than the host's.
    def row(i):
        style = f' style="font-size:{18 + i % 2}px"' if mixed and 16 <= i < 240 else ''
        return f'<div{style}>Reading line {i:03d} with text</div>'

    return ('''<body style="font-size:18px;line-height:29px">
<div style="font-size:32px;line-height:48px;color:#204d72">First screen heading</div>
<div><a href="/next">Open next document</a> <a href="#last">Jump to last section</a></div>
''' + ''.join(map(row, range(700))) + '<h2 id="last">Last section marker</h2></body>').encode()


PAYLOAD = long_article()
UNIFORM = ('<body><div>Uniform first line</div>' +
           ''.join(f'<div>Plain row {i:03d} with text</div>' for i in range(700)) +
           '<div>Uniform end marker</div></body>').encode()

PROGRESS = ('''<body><div>Layout progress fixture</div><div><a href="/next">Open next document</a></div>'''
            + ''.join(f'<div style="font-size:{18 + i % 2}px">Layout row {i:03d}</div>'
                      for i in range(170)) + '<div>Layout progress end</div></body>').encode()


class Origin(BaseHTTPRequestHandler):
    long_payload = PAYLOAD

    def do_GET(self):
        self.server.hits[self.path] += 1
        if self.path in ('/long', '/cancel', '/jump'):
            body = self.long_payload
        elif self.path in ('/progress', '/progress-cancel'):
            body = PROGRESS
            version = self.server.hits[self.path] if self.path == '/progress' else 1
            if version == 2:
                body = body.replace(b'href="/next"', b'href="/new"')
            elif version >= 3:
                body = body.replace(b'font-size:18px', b'font-size:26px')
        elif self.path == '/uniform':
            body = UNIFORM
        elif self.path == '/next':
            body = b'<body>Independent destination</body>'
        elif self.path == '/new':
            body = b'<body>Updated destination</body>'
        else:
            self.send_error(404)
            return
        self.send_response(200)
        self.send_header('Content-Type', 'text/html; charset=utf-8')
        self.send_header('Content-Length', str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def log_message(self, *args):
        pass


def check(executable):
    with (tempfile.TemporaryDirectory() as tmp,
          ThreadingHTTPServer(('127.0.0.1', 0), Origin) as site,
          signed_browser(executable, tmp) as (window, address)):
        site.hits = Counter()
        Thread(target=site.serve_forever, daemon=True).start()
        base = f'http://127.0.0.1:{site.server_port}'

        def reader(marker):
            for handle, kind in children(window):
                if kind == b'edit' and handle != address and ui.IsWindowVisible(handle):
                    text = ct.create_unicode_buffer(28001)
                    ui.SendMessageW(handle, 13, len(text), ct.cast(text, ct.c_void_p))
                    if marker in text.value:
                        return handle, text.value

        def point(edit, index):
            xy = send(edit, 0xd6, index, 0)
            if ct.c_uint32(xy).value == 0xFFFFFFFF:
                return None
            return xy & 65535, ct.c_short(xy >> 16).value

        def left_click(edit, index):
            x, y = point(edit, index)
            xy = x | ((y + 5) << 16)
            send(edit, 0x201, 1, xy)
            send(edit, 0x202, 0, xy)

        def open_partial(path, first='First screen heading', last='Last section marker'):
            nav(window, address, base + path)
            edit, text = until(lambda: reader(first))
            a, b = text.index(first), text.index(last)
            assert point(edit, a) is not None
            assert point(edit, b) is None, 'Tail geometry was published before the first screen'
            return edit, text, a, b

        edit, text, heading, end = open_partial('/long')
        rows = send(edit, 0xba, 0, 0)
        assert 15 < rows < 160, rows
        first_pos = point(edit, heading)
        next_pos = point(edit, text.index('Open next document'))
        assert next_pos[1] - first_pos[1] == 48
        send(edit, 0xb6, 0, 2)
        scroll = send(edit, 0xce, 0, 0)
        assert scroll > 0
        shifted = point(edit, heading)
        until(lambda: point(edit, end))
        assert send(edit, 0xce, 0, 0) == scroll and point(edit, heading) == shifted
        assert send(edit, 0xba, 0, 0) >= 703

        # A far section jump can run while later rows are still being measured.
        edit, text, _, end = open_partial('/jump')
        left_click(edit, text.index('Jump to last section') + 1)
        until(lambda: send(edit, 0xce, 0, 0) > 500)
        rect = wt.RECT()
        send(edit, 0xb2, 0, ct.addressof(rect))
        assert rect.top < point(edit, end)[1] < rect.bottom
        click(window, 193, 23)
        until(lambda: send(edit, 0xce, 0, 0) == 0)

        edit, text, _, _ = open_partial('/cancel')
        left_click(edit, text.index('Open next document') + 1)
        target, _ = until(lambda: reader('Independent destination'))
        time.sleep(.4)
        assert reader('Independent destination')[0] == target and not reader('First screen heading')
        assert site.hits['/cancel'] == site.hits['/next'] == 1

        edit, _, _, end = open_partial('/uniform', 'Uniform first line', 'Uniform end marker')
        send(edit, 0xb6, 0, 65535)
        assert send(edit, 0xce, 0, 0) > 500
        assert rect.top < point(edit, end)[1] < rect.bottom
        # Confirm the visible status advances, acquires an ETA, and clears.
        fill, track, surface = (((184, 137, 137), (232, 229, 227), (247, 245, 243))
                                if 'PinkGreen' in executable else
                                ((93, 122, 140), (221, 225, 230), (244, 246, 248)))
        assert ui.SetWindowPos(window, 0, 0, min(0, ui.GetSystemMetrics(1)-800), 0, 0, 0x15)

        def status():
            image = ImageGrab.grab(window=window).convert('RGB')
            bar = list(image.crop((832, 751, 896, 752)).getdata())
            eta = image.crop((984, 737, 1008, 767)).tobytes()
            return bar, eta

        edit, text, _, end = open_partial('/progress', 'Layout progress fixture', 'Layout progress end')
        fills, etas = [], set()

        def capture_pending():
            if point(edit, end):
                return True
            bar, eta = status()
            n = bar.count(fill)
            if n:
                assert bar == [fill] * n + [track] * (64-n)
                fills.append(n)
                etas.add(eta)
            return False

        until(capture_pending)
        full_rows = send(edit, 0xba, 0, 0)
        tail_position = point(edit, end)
        original_spacing = point(edit, text.index('Layout row 001'))[1] - point(edit, text.index('Layout row 000'))[1]
        assert fills == sorted(fills) and len(set(fills)) >= 3, fills
        assert len(etas) >= 2, 'ETA still displays its initial placeholder'
        until(lambda: status()[0] == [surface] * 64)

        edit, text, _, end = open_partial('/progress-cancel', 'Layout progress fixture', 'Layout progress end')
        until(lambda: fill in status()[0])
        assert point(edit, end) is None
        left_click(edit, text.index('Open next document') + 1)
        until(lambda: reader('Independent destination'))
        until(lambda: status()[0] == [surface] * 64)
        # The canceled prefix should leave the previous complete page cached.
        # A fresh response can update a link without changing row geometry.
        nav(window, address, base + '/progress')
        edit, text = until(lambda: reader('Layout progress fixture'))
        assert site.hits['/progress'] == 2
        assert send(edit, 0xba, 0, 0) == full_rows
        assert point(edit, text.index('Layout progress end')) == tail_position
        assert status()[0] == [surface] * 64
        left_click(edit, text.index('Open next document') + 1)
        until(lambda: reader('Updated destination'))
        assert site.hits['/new'] == 1

        edit, text, _, end = open_partial('/progress', 'Layout progress fixture', 'Layout progress end')
        assert site.hits['/progress'] == 3
        assert point(edit, text.index('Layout row 001'))[1] - point(edit, text.index('Layout row 000'))[1] > original_spacing
        until(lambda: point(edit, end))
        site.shutdown()
        print('PASS', executable, 'layout cache survives cancellation, binds new links and invalidates on CSS change')
        print('PASS', executable, 'layout status pixel advances', sorted(set(fills)), 'ETA frames', len(etas))
        print('PASS', executable, 'first screen', rows, 'rows, stable scroll, distant anchor, cancellation and uniform End')


if __name__ == '__main__':
    for name in sys.argv[1:]:
        check(name)
