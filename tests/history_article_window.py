"""A history visit survives an unavailable origin; an explicit refresh does not bypass it."""
import ctypes as ct
from collections import Counter
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import sys
from tempfile import TemporaryDirectory
from threading import Thread

from search_home_window import children, click, nav, send, signed_browser, ui, until


class Origin(BaseHTTPRequestHandler):
    def do_GET(self):
        self.server.hits[self.path] += 1
        if self.server.offline and self.path != '/next':
            self.send_error(503)
            return
        if self.path == '/next':
            body = b'<body><h1>Next document</h1></body>'
        else:
            body = (b'<body><h1>Saved article</h1>' + b'<p>Source paragraph</p>' * 80
                    + b'<a href="/next">End link</a></body>')
        self.send_response(200)
        self.send_header('Content-Type', 'text/html; charset=utf-8')
        if self.path == '/private':
            self.send_header('Cache-Control', 'private, NO-STORE')
        self.send_header('Content-Length', str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def log_message(self, *args):
        pass


def check(name):
    with ThreadingHTTPServer(('127.0.0.1', 0), Origin) as site, TemporaryDirectory() as tmp, signed_browser(name, tmp) as (win, addr):
        site.hits, site.offline = Counter(), False
        Thread(target=site.serve_forever, daemon=True).start()
        base = f'http://127.0.0.1:{site.server_port}'

        def read(marker):
            for h, cls in children(win):
                if cls == b'edit' and h != addr and ui.IsWindowVisible(h):
                    buf = ct.create_unicode_buffer(4096)
                    ui.SendMessageW(h, 13, len(buf), ct.cast(buf, ct.c_void_p))
                    if marker in buf.value:
                        return h, buf.value

        for path in ('/article', '/private'):
            site.offline = False
            nav(win, addr, base + path)
            h, text = until(lambda: read('End link'))
            send(win, 0x100, 0x23, 0)  # VK_END is routed by the browser shell.
            before = until(lambda: send(h, 0xce, 0, 0))
            pos = send(h, 0xd6, text.index('End link'), 0)
            point = pos + (4 << 16) + 3
            send(h, 0x201, 1, point)
            send(h, 0x202, 0, point)
            until(lambda: read('Next document'))
            site.offline = True
            click(win, 193, 23)
            if path == '/article':
                h, restored = until(lambda: read('End link'))
                assert restored == text and send(h, 0xce, 0, 0) == before
                assert send(h, 0xd6, text.index('End link'), 0) == pos
                assert site.hits[path] == 1, site.hits
                send(h, 0x201, 1, point)
                send(h, 0x202, 0, point)
                until(lambda: read('Next document'))
                click(win, 193, 23)
                until(lambda: read('End link'))
                click(win, 273, 23)  # Refresh
            until(lambda: read('HTTP 503'))
            assert site.hits[path] == 2, site.hits
        site.shutdown()
        print('PASS', name, 'offline Back, exact scroll and link, explicit Refresh, no-store')


if __name__ == '__main__':
    for exe in sys.argv[1:]:
        check(exe)
