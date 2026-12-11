"""Serve the original fixture bytes; assert Win98-artifact layout on a real window."""
from collections import Counter
from contextlib import ExitStack
import ctypes as ct
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import sys
import tempfile
from threading import Thread

from PIL import ImageGrab

from page_packages import click
from search_home_window import children, nav, root, sample, send, signed_browser, ui, until


class Origin(BaseHTTPRequestHandler):
    paths = {
        '/document-structure.html': 'text/html; charset=utf-8',
        '/document-structure.css': 'text/css',
        '/local-article-next.html': 'text/html; charset=utf-8',
    }

    def do_GET(self):
        self.server.hits[self.path] += 1
        if self.path not in self.paths:
            self.send_error(404)
            return
        data = (sample / self.path[1:]).read_bytes()
        self.send_response(200)
        self.send_header('Content-Type', self.paths[self.path])
        self.send_header('Content-Length', str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    def log_message(self, *_args):
        pass


def check(executable):
    with ExitStack() as stack:
        temp = stack.enter_context(tempfile.TemporaryDirectory(dir=root / 'build'))
        site = stack.enter_context(ThreadingHTTPServer(('127.0.0.1', 0), Origin))
        site.hits = Counter()
        worker = Thread(target=site.serve_forever, daemon=True)
        worker.start()
        stack.callback(worker.join)
        stack.callback(site.shutdown)
        window, address = stack.enter_context(signed_browser(executable, temp))

        def read(marker):
            for handle, kind in children(window):
                if handle == address or kind != b'edit' or not ui.IsWindowVisible(handle):
                    continue
                buf = ct.create_unicode_buffer(4096)
                ui.SendMessageW(handle, 13, len(buf), ct.cast(buf, ct.c_void_p))
                if marker in buf.value:
                    return handle, buf.value

        nav(window, address, f'http://127.0.0.1:{site.server_port}/document-structure.html')
        edit, text = until(lambda: read('Normal body text'))
        assert not any(word in text for word in ('Internal title', 'Inert template', 'Nested template')), text
        assert site.hits == Counter(['/document-structure.html', '/document-structure.css']), site.hits

        def pos(word):
            packed = send(edit, 0xd6, text.index(word), 0)
            assert packed != -1
            return packed & 65535, packed >> 16 & 65535

        words = ('Repository guide', 'Reading notes', 'Separate paragraph', 'Normal body text')
        positions = tuple(map(pos, words))
        link_position = pos('Open next article')
        lefts, _ = zip(*positions)
        assert lefts == (42,) * len(words), (positions, text)

        def ink_heights():
            picture = ImageGrab.grab(window=edit).convert('RGB')
            heights = []
            colors = ((39, 76, 101),) * 2 + ((155, 59, 76), (39, 76, 101))
            for (x, y), (_, next_y), color in zip(positions, positions[1:] + (link_position,), colors):
                band = picture.crop((x, y, x+270, min(y+48, next_y)))
                ys = [i // band.width for i, px in enumerate(band.getdata()) if px == color]
                heights.append(max(ys) - min(ys) + 1 if ys else 0)
            large, small, warning, body = heights
            return heights if large > body + 8 and body > small and warning else None

        ink = until(ink_heights, 5)
        if 'PinkGreen' in executable:
            ImageGrab.grab(window=window).save(root / 'output/document-structure-desktop.png')

        x, y = link_position
        point = (x+3) | ((y+5) << 16)
        send(edit, 0x201, 1, point)
        send(edit, 0x202, 0, point)
        until(lambda: read('\u53e6\u4e00\u7bc7\u6587\u7ae0'))
        assert site.hits['/local-article-next.html'] == 1, site.hits
        click(window, 193, 23)
        until(lambda: read('Normal body text'))
        print('PASS', executable, 'root offset', lefts[0], 'ink heights', ink, 'inert resources, navigation and Back')


if __name__ == '__main__':
    for name in sys.argv[1:]:
        check(name)
