"""Check mixed author sizes, line geometry, glyphs, selection and scroll on a signed build."""
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from threading import Thread
import ctypes as ct
from ctypes import wintypes as wt
import sys
import tempfile
from PIL import ImageGrab
from search_home_window import signed_browser, children, nav, send, until, ui, root, sample
from page_packages import click


class Origin(BaseHTTPRequestHandler):
    def do_GET(self):
        if self.path == '/local-article-next.html':
            render = '<body>Typography destination</body>'
        elif self.path == '/uniform':
            render = '<body style="font-size:30px;line-height:50px">Uniform start<br>Uniform end</body>'
        else:
            render = (sample / 'typography.html').read_text(encoding='utf8')
            if self.path == '/long':
                lines = ''.join(f'<div class="{style}">Line {i:02d}</div>'
                                for i in range(35) for style in ('heading', 'note'))
                render = render.replace('</body>', lines + '<div>End marker</div></body>')
        body = render.encode()
        self.send_response(200)
        self.send_header('Content-Type', 'text/html; charset=utf-8')
        self.send_header('Content-Length', str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def log_message(self, *args):
        pass


def check(name):
    with (tempfile.TemporaryDirectory() as tmp, ThreadingHTTPServer(('127.0.0.1', 0), Origin) as site,
          signed_browser(name, tmp) as (window, address)):
        Thread(target=site.serve_forever, daemon=True).start()
        base = f'http://127.0.0.1:{site.server_port}'

        def read(marker):
            for handle, kind in children(window):
                if kind == b'edit' and handle != address and ui.IsWindowVisible(handle):
                    buf = ct.create_unicode_buffer(8192)
                    ui.SendMessageW(handle, 13, len(buf), ct.cast(buf, ct.c_void_p))
                    if marker in buf.value:
                        return handle, buf.value

        def pos(index):
            point = send(edit, 0xd6, index, 0)
            return point & 65535, ct.c_short(point >> 16).value

        nav(window, address, base + '/typography.html')
        edit, text = until(lambda: read('Default face'))
        heading = text.index('READING')
        note = text.index('READING', heading + 1)
        link = text.index('Large link')
        assert pos(link)[1] - pos(heading)[1] == 50
        assert pos(text.index('Small note'))[1] - pos(note)[1] == 28
        assert pos(text.index('Nested second'))[1] - pos(text.index('Nested first'))[1] == 28
        word = 'The reference archive contains many carefully selected readings'
        big, small = text.index(word), text.rindex(word)
        assert pos(big + len(word) - 1)[1] - pos(big)[1] > pos(small + len(word) - 1)[1] - pos(small)[1]

        def ink_height(im, offset, color, height):
            x, y = pos(offset)
            end, _ = pos(offset + len('READING'))
            hits = [dy for dy in range(height) if any(im.getpixel((dx, y+dy)) == color for dx in range(x, end))]
            return 1 + hits[-1] - hits[0] if hits else 0

        def glyphs():
            im = ImageGrab.grab(window=edit).convert('RGB')
            large_height = ink_height(im, heading, (21, 86, 157), 48)
            small_height = ink_height(im, note, (117, 60, 33), 26)
            return (large_height, small_height) if small_height > 2 and large_height > small_height + 7 else None

        ink = until(glyphs)
        if 'PinkGreen' in name:
            ImageGrab.grab(window=window).save(root / 'output/typography-desktop.png')

        def point(index):
            x, y = pos(index)
            return x | ((y + 6) << 16)

        send(edit, 0x201, 1, point(heading))
        send(edit, 0x200, 1, point(link + 5))
        send(edit, 0x202, 0, point(link + 5))
        selection = send(edit, 0xb0, 0, 0)
        assert selection & 65535 == heading and selection >> 16 == link + 5
        send(edit, 0x201, 1, point(link + 1))
        send(edit, 0x202, 0, point(link + 1))
        until(lambda: read('Typography destination'))
        click(window, 193, 23)
        edit, text = until(lambda: read('Default face'))
        assert pos(link)[1] - pos(heading)[1] == 50

        nav(window, address, base + '/uniform')
        edit, text = until(lambda: read('Uniform end'))
        assert pos(text.index('Uniform end'))[1] - pos(text.index('Uniform start'))[1] == 50

        nav(window, address, base + '/long')
        edit, text = until(lambda: read('End marker'))
        send(edit, 0xb6, 0, 65535)
        assert send(edit, 0xce, 0, 0) > 0
        rect = wt.RECT()
        send(edit, 0xb2, 0, ct.addressof(rect))
        assert rect.top < pos(text.index('End marker'))[1] < rect.bottom
        site.shutdown()
        print('PASS', name, 'ink heights', ink, 'mixed wraps, line spacing, selection, link and page end')


if __name__ == '__main__':
    for executable in sys.argv[1:]:
        check(executable)
