"""Regression on signed Win98 binaries: generic external CSS selector axes."""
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


class SelectorOrigin(Origin):
    paths = {**Origin.paths, '/selector-flow.html': 'text/html; charset=utf-8', '/selector-flow.css': 'text/css'}


def check(exe):
    with ExitStack() as stack:
        tmp = stack.enter_context(tempfile.TemporaryDirectory())
        site = stack.enter_context(ThreadingHTTPServer(('127.0.0.1', 0), SelectorOrigin))
        site.hits = Counter()
        worker = Thread(target=site.serve_forever, daemon=True)
        worker.start()
        stack.callback(worker.join)
        stack.callback(site.shutdown)
        win, addr = stack.enter_context(signed_browser(exe, tmp))
        url = f'http://127.0.0.1:{site.server_port}/selector-flow.html'

        def read(marker):
            for h, kind in children(win):
                if h == addr or kind != b'edit' or not ui.IsWindowVisible(h):
                    continue
                buf = ct.create_unicode_buffer(4096)
                ui.SendMessageW(h, 13, len(buf), ct.cast(buf, ct.c_void_p))
                if marker in buf.value:
                    return h, buf.value

        nav(win, addr, url)
        edit, text = until(lambda: read('Other repo stays flush'))
        assert 'Hidden marker' not in text

        def pos(word):
            p = send(edit, 0xd6, text.index(word), 0)
            assert p != -1
            return p & 65535, ct.c_short(p >> 16).value

        records = ('Adjacent readme', 'Not adjacent', 'Later docs entry', 'Nested stays flush', 'Other repo stays flush')
        base = pos('Project file index')[0]
        assert tuple(pos(word)[0]-base for word in records) == (48, 0, 72, 0, 0), text
        assert site.hits == Counter(('/selector-flow.html', '/selector-flow.css')), site.hits

        def painted():
            pic = ImageGrab.grab(window=edit).convert('RGB')
            for word, color in (('Adjacent readme', (33, 100, 145)), ('Later docs entry', (133, 65, 45))):
                x, y = pos(word)
                if color not in pic.crop((x, y, x+155, y+26)).getdata():
                    return False
            return True

        until(painted)
        if 'PinkGreen' in exe:
            ImageGrab.grab(window=win).save(root / 'output/selector-flow-desktop.png')
        x, y = pos('Adjacent readme')
        for px in (x-8, x+2):
            xy = px | ((y+4) << 16)
            send(edit, 0x201, 1, xy)
            send(edit, 0x202, 0, xy)
            if px < x:
                assert read('Other repo stays flush') and not site.hits['/local-article-next.html']
        until(lambda: read('\u53e6\u4e00\u7bc7\u6587\u7ae0'))
        assert site.hits['/local-article-next.html'] == 1
        click(win, 193, 23)
        edit, text = until(lambda: read('Other repo stays flush'))
        assert pos('Adjacent readme') == (x, y)
        print('PASS', exe, 'sibling scope, combined attributes, margins 48/72px, RGB, link hit and Back')


if __name__ == '__main__':
    for executable in sys.argv[1:]:
        check(executable)
