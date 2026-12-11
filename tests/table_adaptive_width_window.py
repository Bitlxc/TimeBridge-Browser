"""Verify geometry choice before image decoding, including rejected trials."""
import ctypes as ct
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import sys
import tempfile
from threading import Thread
from urllib.parse import urlsplit

from PIL import ImageGrab
from image_flow_window import COLOR, PICTURE
from page_packages import click
from search_home_window import children, nav, root, sample, send, signed_browser, ui, until


PAGE = (sample / 'table-adaptive-width.html').read_bytes()
TARGET = (sample / 'table-wrapped-target.html').read_bytes()
FILE = 'window-layout.c'
END = 'End of adaptive table sample.'


class Origin(BaseHTTPRequestHandler):
    def do_GET(self):
        path = urlsplit(self.path).path
        mime = 'text/html; charset=utf-8'
        if path == '/local-half.png':
            data, mime = PICTURE, 'image/png'
        elif path == '/table-wrapped-target.html':
            data = TARGET
        elif path == '/table-adaptive-width.html':
            data = PAGE
        elif path == '/capped':
            data = PAGE.replace(b'display: grid;', b'max-width: 580px; display: grid;')
        elif path == '/single':
            data = PAGE.replace(b'display: grid;', b'display: block;')
        elif path == '/short':
            data = PAGE.replace(FILE.encode(), b'code.c').replace(b'Restore scroll position', b'Fix rows')
            data = data.replace(b'Check coordinates', b'Check').replace(b'November ', b'')
            data = data.replace(b'Last activity', b'Note').replace(b'Updated', b'Day')
        else:
            self.send_error(404)
            return
        self.send_response(200)
        self.send_header('Content-Type', mime)
        self.send_header('Content-Length', str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    def log_message(self, *args):
        pass


def check(exe):
    with ThreadingHTTPServer(('127.0.0.1', 0), Origin) as site, tempfile.TemporaryDirectory() as tmp:
        worker = Thread(target=site.serve_forever, daemon=True)
        worker.start()
        try:
            with signed_browser(exe, tmp) as (win, addr):
                base = f'http://127.0.0.1:{site.server_port}'

                def read(marker):
                    for h, cls in children(win):
                        if h != addr and cls == b'edit' and ui.IsWindowVisible(h):
                            buf = ct.create_unicode_buffer(2048)
                            ui.SendMessageW(h, 13, len(buf), ct.cast(buf, ct.c_void_p))
                            if marker in buf.value:
                                return h, buf.value

                def open_case(path):
                    nav(win, addr, base + path)
                    return until(lambda: read(END))

                def xy(index):
                    packed = send(h, 0xd6, index, 0)
                    assert packed != -1, (index, text)
                    return packed & 65535, ct.c_short(packed >> 16).value

                def pos(label):
                    return xy(text.index(label))

                def view_width():
                    rect = (ct.c_long * 4)()
                    assert ui.GetClientRect(h, ct.byref(rect))
                    return rect[2] - rect[0]

                h, text = open_case('/table-adaptive-width.html')
                assert view_width() == 960 and text.count('\t') == 6, repr(text)
                left, top = pos('Source inventory')
                right, side_top = pos('Project overview')
                assert right - left > 600 and side_top == top, ((left, top), (right, side_top))
                assert pos('Last activity')[0] == pos('Restore scroll position')[0] == pos('Check coordinates')[0]
                assert pos('Updated')[0] == pos('November 30')[0] == pos('November 29')[0]
                assert pos(FILE)[1] == pos('November 30')[1] and pos('reader.c')[1] == pos('November 29')[1]
                x, y = pos(FILE)
                image_width = (right - left - 12) // 2
                picx, picy = xy(text.index('Rendering example\r\n') + len('Rendering example\r\n'))
                assert image_width > 280 and picx == left + (right - left - 12 - image_width)//2, (image_width, picx)

                def painted():
                    image = ImageGrab.grab(window=h).convert('RGB')
                    row = image.crop((picx, picy + 4, picx + image_width, picy + 5))
                    return row.getcolors(1) == [(image_width, COLOR)] and image.getpixel((picx + image_width, picy + 4)) != COLOR

                until(painted)
                if 'PinkGreen' in exe:
                    ImageGrab.grab(window=win).save(root / 'output/table-adaptive-width-desktop.png')
                point = (x + 4) | ((y + 5) << 16)
                send(h, 0x201, 1, point)
                send(h, 0x202, 0, point)
                until(lambda: read('Wrapped cell link target'))
                click(win, 193, 23)
                h, text = until(lambda: read(END))
                assert pos(FILE) == (x, y) and view_width() == 960
                assert pos('Last activity')[0] == pos('Restore scroll position')[0]
                until(painted)

                h, text = open_case('/capped')
                assert view_width() == 608 and ' | ' in text and '\t' not in text, repr(text)
                assert pos('Project overview')[1] == pos('Source inventory')[1]
                assert pos('Project overview')[0] - pos('Source inventory')[0] == 260
                h, text = open_case('/single')
                assert view_width() == 608 and text.count('\t') == 6, repr(text)
                assert pos('Project overview')[0] == pos('Source inventory')[0]
                h, text = open_case('/short')
                assert view_width() == 608 and text.count('\t') == 6, repr(text)
                assert 250 < pos('Project overview')[0] - pos('Source inventory')[0] < 300
                print('PASS', exe, f'wide table, {image_width}px image, Back, capped lane, single lane and compact fit')
        finally:
            site.shutdown()
            worker.join()


if __name__ == '__main__':
    for name in sys.argv[1:]:
        check(name)
