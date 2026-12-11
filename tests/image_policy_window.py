"""Same-origin article images: check submitted requests and actual reader pixels."""
import argparse
import ctypes as ct
from collections import Counter
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from tempfile import TemporaryDirectory
from threading import Thread

from PIL import ImageGrab
from resource_cache_window import IMAGES
from search_home_window import children, nav, signed_browser, ui, until


CASES = {
    'allow': (["default-src 'none'; img-src 'self'"], True),
    'deny': (["default-src 'self'; img-src 'none'"], False),
    'fallback': (["default-src 'self'"], True),
    'star': (["default-src 'self'; img-src * data:"], True),
    'star-default': (["default-src *"], True),
    'star-override': (["default-src *; img-src 'none'"], False),
    'star-intersection': (["img-src *", "img-src 'none'"], False),
    'star-combined': (["img-src 'self', img-src * data:"], True),
    'star-duplicate': (["img-src 'none'; img-src *"], False),
    'star-sandbox': (["img-src *; sandbox"], False),
    'star-upgrade': (["img-src *; upgrade-insecure-requests"], False),
    'star-quoted': (["img-src '*'"], False),
    'intersection': (["img-src 'self'", "default-src 'none'"], False),
    'combined': (["img-src 'self', img-src 'none'"], False),
    'no-image-directive': (["script-src 'none'"], True),
    'duplicate': (["img-src 'none'; img-src 'self'"], False),
    'sandbox': (["sandbox; img-src 'self'"], False),
    'upgrade-http': (["upgrade-insecure-requests; img-src 'self'"], False),
    'meta': (["img-src 'self'"], False),
    'reset': ([], True),
}


class Origin(BaseHTTPRequestHandler):
    def do_GET(self):
        case = self.path.partition("?")[0][1:]
        if hasattr(self.server, 'hits'):
            self.server.hits[self.path] += 1
        policies = []
        if case in CASES:
            policies = CASES[case][0]
            head = ('<meta http-equiv="Content-Security-Policy" content="img-src \'none\'">'
                    if case == 'meta' else '')
            if case == 'star-default':
                head += '<link rel="stylesheet" href="/unexpected.css">'
            kind = 'text/html'
            data = (f'<head>{head}</head><body><p>Image policy [{case}]</p>'
                    f'<img src="/sample.png?case={case}" alt="Image fallback marker"></body>').encode()
        elif case == 'sample.png':
            self.server.images += 1
            kind, data = 'image/png', IMAGES[1][1]
        else:
            return self.send_error(404)
        self.send_response(200)
        self.send_header('Content-Type', kind)
        self.send_header('Content-Length', str(len(data)))
        for policy in policies:
            self.send_header('Content-Security-Policy', policy)
        self.end_headers()
        self.wfile.write(data)


def check(name, site):
    with TemporaryDirectory() as temp, signed_browser(name, temp) as (window, address):
        for case, (_, allowed) in CASES.items():
            before = site.images
            nav(window, address, f'http://127.0.0.1:{site.server_port}/{case}')

            def frame():
                for handle, kind in children(window):
                    if kind != b'edit' or handle == address or not ui.IsWindowVisible(handle):
                        continue
                    text = ct.create_unicode_buffer(256)
                    ui.SendMessageW(handle, 13, len(text), ct.cast(text, ct.c_void_p))
                    if f'Image policy [{case}]' in text.value:
                        return ImageGrab.grab(window=handle).convert('RGB')

            def painted():
                image = frame()
                return image is not None and (IMAGES[1][0] in image.getdata()) == allowed

            until(painted)
            assert site.images - before == int(allowed), (case, before, site.images)
    assert not site.hits['/unexpected.css'], site.hits
    print('PASS', name, len(CASES), 'article image policy cases (GET and pixels)')


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('--bind', default='127.0.0.1')
    parser.add_argument('--port', type=int, default=0)
    parser.add_argument('executables', nargs='*')
    args = parser.parse_args()
    with ThreadingHTTPServer((args.bind, args.port), Origin) as site:
        site.images = 0
        site.hits = Counter()
        if not args.executables:
            print(f'Image samples: http://{args.bind}:{site.server_port}/allow and /deny', flush=True)
            site.serve_forever()
        else:
            worker = Thread(target=site.serve_forever)
            worker.start()
            try:
                for exe in args.executables:
                    check(exe, site)
            finally:
                site.shutdown()
                worker.join()
