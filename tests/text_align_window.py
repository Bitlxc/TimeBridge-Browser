"""A local article: inherited centering, wrapped rows, reset, and real link hits."""
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import ctypes as ct
import sys
import tempfile
from threading import Thread
from search_home_window import signed_browser, children, nav, send, until, ui


class Site(BaseHTTPRequestHandler):
    def do_GET(self):
        if self.path == '/next':
            self.server.followed += 1
        body = (b'<body><section style="text-align:center"><p>Heading</p>'
                b'<p style="width:160px"><a href="/next">Alpha beta gamma delta epsilon zeta FIN</a></p>'
                b'<p style="text-align:left">Left</p><p style="text-align:right">Right</p>'
                b'</section><p>Tail</p></body>' if self.path == '/' else b'<body>Destination</body>')
        self.send_response(200)
        self.send_header('Content-Type', 'text/html')
        self.send_header('Content-Length', str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def log_message(self, *args): pass


def check(exe):
    with tempfile.TemporaryDirectory() as tmp, ThreadingHTTPServer(('127.0.0.1', 0), Site) as site, signed_browser(exe, tmp) as (win, addr):
        site.followed = 0
        Thread(target=site.serve_forever, daemon=True).start()
        nav(win, addr, f'http://127.0.0.1:{site.server_port}/')
        def content():
            for h,c in children(win):
                if h != addr and c == b'edit' and ui.IsWindowVisible(h):
                    b = ct.create_unicode_buffer(1024)
                    ui.SendMessageW(h, 13, len(b), ct.cast(b,ct.c_void_p))
                    if 'Tail' in b.value: return h, b.value
        edit, text = until(content)
        def pos(word):
            xy = send(edit, 0xd6, text.index(word), 0)
            return xy & 65535, (xy >> 16) & 65535
        left = pos('Left')[0]
        assert left == pos('Tail')[0] < pos('Heading')[0] < pos('Right')[0]
        x, y = pos('FIN'); ax, ay = pos('Alpha'); assert y > ay and x > left
        def mouse(msg, x, y): send(edit, msg, int(msg != 0x202), x | ((y+5) << 16))
        mouse(0x201,left,y); mouse(0x202,left,y)
        mouse(0x201,ax+1,ay); mouse(0x200,x+2,y); mouse(0x202,x+2,y)
        sel = send(edit,0xb0,0,0); assert (sel & 65535) < ((sel >> 16) & 65535) and not site.followed
        mouse(0x201,x+2,y); mouse(0x202,x+2,y); until(lambda:site.followed == 1)
        site.shutdown(); print('PASS', exe, 'wrapped aligned link, drag, whitespace, inheritance and reset')


if __name__ == '__main__':
    for name in sys.argv[1:]: check(name)
