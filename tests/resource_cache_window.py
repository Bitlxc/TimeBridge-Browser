"""Exercise cache validation and recovery through the signed application's network path."""
from contextlib import ExitStack
import ctypes as ct
import gzip
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from io import BytesIO
from pathlib import Path
import sys
import tempfile
from threading import Thread

from PIL import Image, ImageGrab

from search_home_window import children, nav, signed_browser, ui, until


def png(color):
    with BytesIO() as output:
        Image.new('RGB', (96, 32), color).save(output, format='PNG')
        return output.getvalue()


IMAGES = {1: ((218, 52, 118), png((218, 52, 118))), 2: ((29, 171, 80), png((29, 171, 80)))}
PROTECTED = ('/private.css', '/no-store.css', '/vary.css')
PAGE = b'''<head><link rel="stylesheet" href="/public.css">
<link rel="stylesheet" href="/private.css"><link rel="stylesheet" href="/no-store.css">
<link rel="stylesheet" href="/vary.css"></head><body><p>Static cache specimen</p>
<p class="version1">First revision</p><p class="version2">Second revision</p>
<img src="/public.png"></body>'''


class Origin(BaseHTTPRequestHandler):
    def do_GET(self):
        stage = self.server.version
        validator = self.headers.get('If-None-Match')
        headers = {}
        kind = 'text/css'
        result = 200
        if self.path == '/page':
            kind, data = 'text/html', PAGE
        elif self.path == '/public.css':
            tail = b'.version2{display:none}' if stage == 1 else b'.version1{display:none}'
            data = b'/*'+b'z'*(384*1024-len(tail)-4)+b'*/'+tail
            headers = {'ETag': f'"css-{stage}"', 'Cache-Control': 'public, no-cache'}
            if self.server.forget_css:
                headers['Cache-Control'] = 'max-age=600, No-Store'
        elif self.path == '/public.png':
            kind, data = 'image/png', IMAGES[stage][1]
            headers = {'ETag': f'W/"png-{stage}"'}
        elif self.path in PROTECTED:
            data = b'/* cache policy test */'
            headers = {'ETag': '"protected"'}
            if self.path == '/private.css':
                headers['Cache-Control'] = 'max-age=100, private="x,z"'
            elif self.path == '/no-store.css':
                headers['Cache-Control'] = 'extension="quoted, value", no-store, public'
            else:
                headers['Vary'] = 'Accept'
        else:
            self.send_error(404)
            return
        if validator and validator == headers.get('ETag'):
            result, data = 304, b''
        compressed = result == 200 and self.path == '/public.css' and stage == 1
        if compressed:
            data = gzip.compress(data, mtime=0)
            headers['Content-Encoding'] = 'gzip'
        self.server.events.append((self.path, validator, result, len(data)))
        self.send_response(result)
        if result == 200:
            self.send_header('Content-Type', kind)
            if self.path == '/public.css' and stage == 1:
                self.send_header('Transfer-Encoding', 'chunked')
            else:
                self.send_header('Content-Length', str(len(data)))
        for key, value in headers.items():
            self.send_header(key, value)
        self.end_headers()
        if compressed:
            for start in range(0,len(data),13):
                part = data[start:start+13]
                self.wfile.write(f'{len(part):x}\r\n'.encode()+part+b'\r\n')
            self.wfile.write(b'0\r\n\r\n')
        else:
            self.wfile.write(data)

    def log_message(self, *args):
        pass


def check(name):
    # The browser must be able to write here when the test runner confines its subprocess.
    scratch = Path(__file__).resolve().parents[1] / 'build'
    with ExitStack() as stack:
        temp = stack.enter_context(tempfile.TemporaryDirectory(dir=scratch))
        site = stack.enter_context(ThreadingHTTPServer(('127.0.0.1', 0), Origin))
        site.version, site.forget_css, site.events = 1, False, []
        worker = Thread(target=site.serve_forever, daemon=True)
        worker.start()
        stack.callback(worker.join)
        stack.callback(site.shutdown)
        base = f'http://127.0.0.1:{site.server_port}'
        directory = Path(temp) / 'TimeBridge-Resources-v1'

        def restart(css, image, *, css_retry=False):
            start = len(site.events)
            with signed_browser(name, temp) as (window, address):
                nav(window, address, base + '/page')

                def reader():
                    for handle, kind in children(window):
                        if kind != b'edit' or handle == address or not ui.IsWindowVisible(handle):
                            continue
                        text = ct.create_unicode_buffer(2048)
                        ui.SendMessageW(handle, 13, len(text), ct.cast(text, ct.c_void_p))
                        if 'Static cache specimen' in text.value:
                            return handle, text.value

                handle, text = until(reader)
                assert ('First revision' in text) == (site.version == 1), text
                assert ('Second revision' in text) == (site.version == 2), text
                pixel = IMAGES[site.version][0]
                until(lambda: pixel in ImageGrab.grab(window=handle).convert('RGB').getdata())
            log = site.events[start:]
            resources = {path: [(tag, code) for url, tag, code, _ in log if url == path]
                         for path in ('/public.css', '/public.png')}
            expected_css = [css, (None, 200)] if css_retry else [css]
            assert list(resources.values()) == [expected_css, [image]], log
            for protected in PROTECTED:
                assert [(tag, code) for url, tag, code, _ in log if url == protected] == [(None, 200)], log
            assert all(size == 0 for _, _, code, size in log if code == 304), log

        restart((None, 200), (None, 200))
        entries = list(directory.glob('*.bin'))
        assert len(entries) == 2, (directory, entries, site.events)
        restart(('"css-1"', 304), ('W/"png-1"', 304))
        site.version = 2
        restart(('"css-1"', 200), ('W/"png-1"', 200))

        css_file, = directory.glob('c*.bin')
        damaged = bytearray(css_file.read_bytes())
        damaged[-1] ^= 1
        css_file.write_bytes(damaged)
        restart((None, 200), ('W/"png-2"', 304))

        site.forget_css = True
        restart(('"css-2"', 304), ('W/"png-2"', 304), css_retry=True)
        assert not list(directory.glob('c*.bin'))
        restart((None, 200), ('W/"png-2"', 304))
        print('PASS', name, 'gzip 384 KiB CSS/PNG 304 across restarts, new bytes, corrupt cache recovery and cache policy')


if __name__ == '__main__':
    for executable in sys.argv[1:]:
        check(executable)
