"""Check Grid track geometry and reader behavior in signed native windows."""
import ctypes as ct
from collections import Counter
from http.server import ThreadingHTTPServer
import sys
import tempfile
from threading import Thread

from PIL import ImageGrab

from flex_nested_lanes_window import LaneOrigin
from image_flow_window import COLOR
from page_packages import click
from search_home_window import children, nav, root, send, signed_browser, ui, until


class GridOrigin(LaneOrigin):
    paths = {**LaneOrigin.paths, '/grid-reader.html': 'text/html; charset=utf-8'}


def check(exe):
    with tempfile.TemporaryDirectory() as tmp, ThreadingHTTPServer(('127.0.0.1', 0), GridOrigin) as site, signed_browser(exe, tmp) as (win, addr):
        site.hits = Counter()
        worker = Thread(target=site.serve_forever, daemon=True)
        worker.start()
        try:
            nav(win, addr, f'http://127.0.0.1:{site.server_port}/grid-reader.html')

            def read(marker):
                for h, kind in children(win):
                    if h != addr and kind == b'edit' and ui.IsWindowVisible(h):
                        buf = ct.create_unicode_buffer(4096)
                        ui.SendMessageW(h, 13, len(buf), ct.cast(buf, ct.c_void_p))
                        if marker in buf.value:
                            return h, buf.value

            edit, text = until(lambda: read('End of Grid sample.'))

            def xy(index):
                packed = send(edit, 0xd6, index, 0)
                assert packed != -1, index
                return packed & 65535, ct.c_short(packed >> 16).value

            def pos(marker):
                return xy(text.index(marker))

            left, top = pos('Repository files')
            assert pos('Repository sidebar') == (left+328, top), (pos('Repository sidebar'), left, top)
            assert pos('Nested notes') == (left+11, top+25)
            picture_x, picture_y = xy(text.index('Nested notes')+len('Nested notes\r\n'))
            assert (picture_x, picture_y) == (left+68, top+50)
            assert pos('Read project notes') == (left+11, picture_y+57)
            assert pos('After repository grid')[1] == picture_y+82
            assert site.hits['/local-half.png'] == 1

            for first, second, shift in (('Fraction left', 'Fraction right', 339),
                                         ('Fixed left', 'Fixed right', 167),
                                         ('Repeat first', 'Repeat second', 259)):
                x, y = pos(first)
                assert pos(second) == (x+shift, y), (first, pos(second), x, y)
            for first, second in (('Narrow first', 'Narrow second'), ('Placed first', 'Placed second'), ('Unsupported first', 'Unsupported second')):
                x, y = pos(first)
                xx, yy = pos(second)
                assert xx == x and yy > y, (first, (x, y), (xx, yy))

            def painted():
                image = ImageGrab.grab(window=edit).convert('RGB')
                rect = picture_x, picture_y, picture_x+114, picture_y+57
                return image.crop(rect).getcolors(1) == [(114*57, COLOR)]

            until(painted)
            if 'PinkGreen' in exe:
                ImageGrab.grab(window=win).save(root / 'output/grid-reader-desktop.png')

            x, y = pos('Read project notes')
            point = (x+4) | ((y+8) << 16)
            send(edit, 0x201, 1, point)
            send(edit, 0x202, 0, point)
            until(lambda: read('\u53e6\u4e00\u7bc7\u6587\u7ae0'))
            click(win, 193, 23)
            edit, text = until(lambda: read('End of Grid sample.'))
            assert pos('Read project notes') == (x,y)
            print('PASS', exe, 'Grid tracks, gap, nested image, source-order fallbacks, link and Back')
        finally:
            site.shutdown()
            worker.join()


if __name__ == '__main__':
    for name in sys.argv[1:]:
        check(name)
