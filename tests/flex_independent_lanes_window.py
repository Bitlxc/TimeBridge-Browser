"""Signed Win98 artifact: mixed-size Flex lanes, shared paint and input geometry."""
import ctypes as ct
from collections import Counter
from ctypes import wintypes as wt
from http.server import ThreadingHTTPServer
import sys
import tempfile
from threading import Thread

from PIL import ImageGrab

from document_structure_window import Origin
from page_packages import click
from search_home_window import children, nav, root, send, signed_browser, ui, until


class LaneOrigin(Origin):
    paths = {**Origin.paths, '/flex-independent-lanes.html': 'text/html; charset=utf-8'}


def check(exe):
    with tempfile.TemporaryDirectory() as tmp, ThreadingHTTPServer(('127.0.0.1', 0), LaneOrigin) as site, signed_browser(exe, tmp) as (win, addr):
        site.hits = Counter()
        Thread(target=site.serve_forever, daemon=True).start()
        url = f'http://127.0.0.1:{site.server_port}/flex-independent-lanes.html'

        def read(marker):
            for handle, kind in children(win):
                if handle == addr or kind != b'edit' or not ui.IsWindowVisible(handle):
                    continue
                buf = ct.create_unicode_buffer(4096)
                ui.SendMessageW(handle, 13, len(buf), ct.cast(buf, ct.c_void_p))
                if marker in buf.value:
                    return handle, buf.value

        nav(win, addr, url)
        edit, text = until(lambda: read('End of independent lanes'))
        rect = wt.RECT()
        send(edit, 0xb2, 0, ct.addressof(rect))

        def pos(word):
            packed = send(edit, 0xd6, text.index(word), 0)
            assert packed != -1, word
            return packed & 65535, ct.c_short(packed >> 16).value

        left, top = pos('Directory')
        right, first_right = pos('Right one')
        assert (right-left, first_right-top) == (187, 0), (left, top, right, first_right, text)
        for word, x, dy in (
            ('Left child', left, 64), ('Last entry', left, 94),
            ('Open next', right, 27), ('Right three', right, 54), ('Right four', right, 81),
            ('Right larger', right, 108), ('Right final', right, 145),
            ('Both columns end', left, 182),
        ):
            assert pos(word) == (x, top+dy), (word, pos(word), x, top+dy)

        def bitmap():
            return ImageGrab.grab(window=edit).convert('RGB')

        def painted():
            pic = bitmap()
            column = pic.crop((left, top, left+145, top+64))
            return pic if (142, 55, 81) in column.getdata() else None

        before = until(painted)
        if 'PinkGreen' in exe:
            ImageGrab.grab(window=win).save(root / 'output/flex-independent-lanes-desktop.png')
        # Start the viewport at the second right line, in the middle of the
        # tall left line. Its already-started glyphs must still be painted.
        send(edit, 0xb6, 0, 2)
        assert send(edit, 0xce, 0, 0) == 2
        assert pos('Open next')[1] == rect.top and pos('Directory')[1] == rect.top-27
        region = (left, rect.top, right+125, rect.top+50)
        wanted = before.crop((left, top+27, right+125, top+77)).tobytes()
        until(lambda: bitmap().crop(region).tobytes() == wanted)
        send(edit, 0xb6, 0, -2)

        def point(x, y):
            return x | (y << 16)

        def tap(x, y):
            send(edit, 0x201, 1, point(x, y))
            send(edit, 0x202, 0, point(x, y))

        def selection():
            packed = send(edit, 0xb0, 0, 0)
            return packed & 65535, packed >> 16

        tap(left, top+29)
        assert selection() == (text.index('Directory'),)*2
        for key, word in ((0x28, 'Left child'), (0x28, 'Last entry'), (0x26, 'Left child'), (0x26, 'Directory')):
            send(edit, 0x100, key, 0)
            assert selection() == (text.index(word),)*2, (word, selection())

        link_x, link_y = pos('Open next')
        tap(link_x-5, link_y+5)
        tap(left+5, top+151)  # left lane ended, other lane still active
        send(edit, 0x201, 1, point(left, top+40))
        send(edit, 0x200, 1, point(link_x+1, link_y+5))
        send(edit, 0x202, 0, point(link_x+1, link_y+5))
        assert selection() == (text.index('Directory'), text.index('Open next'))
        assert site.hits['/local-article-next.html'] == 0

        send(edit, 0xb6, 0, 2)
        link_x, link_y = pos('Open next')
        tap(link_x+2, link_y+6)
        until(lambda: read('\u53e6\u4e00\u7bc7\u6587\u7ae0'))
        assert site.hits['/local-article-next.html'] == 1
        click(win, 193, 23)
        edit, text = until(lambda: read('Both columns end'))
        assert send(edit, 0xce, 0, 0) == 2 and pos('Open next')[1] == rect.top
        send(edit, 0xb6, 0, 65535)
        assert rect.top < pos('End of independent lanes')[1] < rect.bottom
        site.shutdown()
        print('PASS', exe, 'independent 64/30px and 27/37px rows, clip pixels, caret, links, selection, Back and End')


if __name__ == '__main__':
    for name in sys.argv[1:]:
        check(name)
