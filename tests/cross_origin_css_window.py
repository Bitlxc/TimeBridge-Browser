"""Signed browser regression for passive and anonymous cross-origin HTTPS stylesheets."""
from collections import Counter
from contextlib import contextmanager
import ctypes as ct
import gzip
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
import os
import shutil
import ssl
import subprocess
import sys
import tempfile
from threading import Event, Thread
from time import monotonic
from unittest.mock import patch

from page_packages import browser
from resource_cache_window import IMAGES, ImageGrab
from search_home_window import children, nav, root, send, ui, until


CSS = b'.repo{width:501px;margin:auto;display:grid;grid-template-columns:304px 180px;gap:17px}.visible-test{display:none}'


class Site(BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def log_message(self, *args):
        pass

    def do_GET(self):
        site = self.server
        site.hits[self.path] += 1
        if self.path in ('/direct-allowed','/direct-denied'):
            policy = 'img-src ' + (site.cdn_url if self.path.endswith('allowed') else "'self'")
            self.reply(f'<body><p>{self.path}</p><img src="{site.cdn_url}/end.png"></body>'.encode(), 'text/html',
                       [('Content-Security-Policy',policy)])
            return
        if self.path == '/direct-no-policy':
            self.reply(f'<body><p>{self.path}</p><img src="{site.cdn_url}/end.png"></body>'.encode(), 'text/html', [])
            return
        if self.path in ('/picture-allowed', '/picture-blocked'):
            policy = "img-src 'self'" + (' ' + site.cdn_url if self.path.endswith('allowed') else '')
            self.reply(f'<body><p>{self.path}</p><img src="/start.png"></body>'.encode(), 'text/html',
                       [('Content-Security-Policy', policy)])
            return
        if self.path == '/start.png':
            self.reply(b'', 'text/plain', [('Location',site.cdn_url+'/end.png')], 302)
            return
        if self.path == '/end.png':
            assert not any(self.headers.get(k) for k in ('Cookie','Authorization','If-None-Match','Referer'))
            self.reply(IMAGES[1][1], 'image/png', [])
            return
        if not site.cdn and self.path in ('/from-document.css', '/from-document-child.css'):
            css = (b'@import "from-document-child.css";'
                   + f'@import "{site.cdn_url}/foreign-child.css";'.encode()
                   if self.path.endswith('document.css') else b'.local-import-proof{display:none}')
            self.reply(css, 'text/css', [])
            return
        if site.cdn:
            site.requests.append((self.path, dict(self.headers), self.client_address[1]))
            case = self.path[1:].removesuffix('.css')
            if case == 'chunk-first':
                self.send_response(200)
                self.send_header('Content-Type', 'text/css')
                self.send_header('Access-Control-Allow-Origin', '*')
                self.send_header('Transfer-Encoding', 'chunked')
                self.send_header('Content-Encoding', 'gzip')
                self.end_headers()
                data = gzip.compress(b'/*x*/', mtime=0)
                for part in (data[:3], data[3:-6], data[-6:]):
                    self.wfile.write(f'{len(part):x}\r\n'.encode() + part + b'\r\n')
                self.wfile.write(b'0\r\n\r\n')
                return
            if case == 'close-middle':
                self.reply(b'/* deliberately closed */', 'text/css',
                           [('Access-Control-Allow-Origin', '*'), ('Connection', 'keep-alive, Close')])
                self.close_connection = True
                return
            if case == 'stall':
                self.close_connection = True
                site.release_stall.wait(30)
                return
            origin = site.page_origin if case == 'exact' else '*'
            headers = [] if case in ('missing', 'no-cors') else [('Access-Control-Allow-Origin', origin)]
            if case == 'wrong':
                headers = [('Access-Control-Allow-Origin', site.url)]
            if case == 'duplicate':
                headers.append(('Access-Control-Allow-Origin', origin))
            if case == 'redirect':
                headers.append(('Location', '/must-not-follow.css'))
            headers.append(('ETag', '"fixture"'))
            css = CSS if case != 'after-stall' else b'.marker-after-stall{display:none}'
            if case.startswith('theme-'):
                # Over 512 irrelevant selectors before the seventh response.
                css = b''.join(f'.unrelated-{case}-{i}{{--noise:red;color:red}}'.encode()
                               for i in range(100))
                css += b'.repo{display:block}.visible-test{display:block}'
            if case == 'mixed-mode':
                anonymous = self.headers.get('Origin') == site.page_origin
                marker = b'.anonymous-proof' if anonymous else b'.passive-proof'
                css = CSS + marker + b'{display:none}'
            if case == 'wildcard':
                css = (b'@import "cdn-only.css";' * 32 +
                       f'@import "{site.page_origin}/foreign-root-to-document.css";'.encode() + css)
                css = gzip.compress(css, mtime=0)
                headers.append(('Content-Encoding', 'gzip'))
            self.reply(css, 'text/plain' if case == 'mime' else 'text/css', headers, 302 if case == 'redirect' else 200)
            return

        case = self.path[1:]
        cdn = site.cdn_url
        authority = cdn.removeprefix('https://')
        attrs = '' if case in ('no-attribute', 'no-cors') else 'crossorigin="anonymous"'
        policies = [f"default-src 'none'; style-src {authority}"]
        if case == 'exact':
            policies = [f"style-src 'none'; style-src-elem {cdn}", f'default-src {cdn}']
        elif case == 'no-policy':
            policies = []
        elif case == 'no-attribute':
            attrs = ''
        elif case == 'credentials':
            attrs = 'crossorigin="use-credentials"'
        elif case == 'integrity':
            attrs += ' integrity="sha256-fixture"'
        elif case == 'ancestors-only':
            policies = ["frame-ancestors 'none'"]
        elif case == 'passive-directives':
            policies = ["object-src 'none'; base-uri 'none'; script-src 'none'"]
        elif case == 'self':
            policies = ["style-src 'self'"]
        elif case == 'port':
            policies = ["style-src https://localhost"]
        elif case == 'intersection':
            policies.append("default-src 'none'")
        elif case == 'sandbox':
            policies[0] += '; sandbox'
        elif case == 'overflow':
            policies.extend(['report-uri /' + 'x' * 4030] * 3)
        elif case == 'downgrade':
            cdn = cdn.replace('https:', 'http:')
            policies = [f'style-src {cdn}']
        url = f'{cdn}/{case}.css'
        preceding = []
        following = []
        if case == 'many':
            preceding = [f'{cdn}/theme-{index}.css' for index in range(6)]
        if case == 'reconnect':
            preceding = [f'{cdn}/chunk-first.css', f'{cdn}/close-middle.css']
        if case == 'stall':
            preceding = [f'{cdn}/before-stall.css']
            following = [f'{cdn}/after-stall.css']
        before = ''.join(f'<link rel=stylesheet {attrs} href="{link}">' for link in preceding)
        after = ''.join(f'<link rel=stylesheet {attrs} href="{link}">' for link in following)
        if case == 'mixed-mode':
            before = f'<link rel=stylesheet href="{url}">'
            after = f'<link rel=stylesheet href="{url}#passive-repeat">'
        if case == 'wildcard':
            after += '<link rel=stylesheet href=/from-document.css>'
            policies[0] += " 'self'"
        pragma = 'content-security-policy' if case == 'meta-policy' else 'x-test-revision'
        doc = f'''<!doctype html><html><head><title>Repository</title>
            {before}<link rel=stylesheet {attrs} href="{url}">
            <link rel=stylesheet {attrs} href="{url}#repeat">{after}
            <meta http-equiv="{pragma}" content="default-src 'none'">
            </head><body><div class=repo><main>Source listing</main><aside>Package details</aside></div>
            <div class=visible-test>Visible without stylesheet</div>
            <div class=local-import-proof>Visible without local import</div>
            <div class=passive-proof>Visible without passive response</div>
            <div class=anonymous-proof>Visible without anonymous response</div>
            <div class=marker-after-stall>Marker after stalled sheet</div><footer>End {case}.</footer></body></html>'''
        self.reply(doc.encode(), 'text/html', [('Content-Security-Policy', p) for p in policies])

    def reply(self, data, content_type, headers, status=200):
        self.send_response(status)
        self.send_header('Content-Type', content_type)
        self.send_header('Content-Length', str(len(data)))
        for name, value in headers:
            self.send_header(name, value)
        self.end_headers()
        self.wfile.write(data)


@contextmanager
def https_server(tls, cdn):
    with ThreadingHTTPServer(('127.0.0.1', 0), Site) as site:
        site.socket = tls.wrap_socket(site.socket, server_side=True)
        site.url = f'https://localhost:{site.server_port}'
        site.cdn = cdn
        site.hits = Counter()
        site.requests = []
        site.release_stall = Event()
        thread = Thread(target=site.serve_forever, daemon=True)
        thread.start()
        try:
            yield site
        finally:
            site.release_stall.set()
            site.shutdown()
            thread.join()


def check(exe, openssl):
    with tempfile.TemporaryDirectory() as tmp:
        executable = Path(tmp) / exe
        shutil.copyfile(root / 'build' / exe, executable)
        # The transport discovers its CA next to the executable. Verify the
        # actual copy running with the test CA, using the project's publisher.
        subprocess.run(['pwsh', '-NoProfile', '-Command',
                        "$sig = Get-AuthenticodeSignature -LiteralPath $env:TB_TEST_EXE; "
                        "if ($sig.Status -ne 'Valid' -or $sig.SignerCertificate.Thumbprint -ne "
                        "'67965D98433A334F46A689C0E1EFFB4740985257') { exit 1 }"],
                       env={**os.environ, 'TB_TEST_EXE': str(executable)}, check=True)
        (Path(tmp) / 'timebridge.ini').write_text('[Prerender]\nMode=Local\n', encoding='ascii')
        subprocess.run([openssl, 'req', '-x509', '-newkey', 'rsa:2048', '-nodes', '-subj', '/CN=localhost',
                        '-days', '2', '-keyout', 'key.pem', '-out', 'cacert.pem', '-addext',
                        'subjectAltName=DNS:localhost', '-addext', 'basicConstraints=critical,CA:TRUE'],
                       cwd=tmp, check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        tls = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
        tls.maximum_version = ssl.TLSVersion.TLSv1_2
        tls.load_cert_chain(Path(tmp) / 'cacert.pem', Path(tmp) / 'key.pem')
        with (https_server(tls, True) as cdn, https_server(tls, False) as page,
              patch.dict(os.environ, TIMEBRIDGE_RENDER_URL=''), browser(executable, tmp) as (win, addr)):
            cdn.page_origin = page.url
            page.cdn_url = cdn.url

            def read(marker):
                for handle, kind in children(win):
                    if handle == addr or kind != b'edit' or not ui.IsWindowVisible(handle):
                        continue
                    text = ct.create_unicode_buffer(2048)
                    ui.SendMessageW(handle, 13, len(text), ct.cast(text, ct.c_void_p))
                    if marker in text.value:
                        return handle, text.value

            accepted = ('wildcard', 'exact', 'no-policy', 'no-attribute', 'no-cors', 'mixed-mode', 'many', 'reconnect', 'stall')
            denied = ('wrong', 'missing', 'duplicate', 'redirect', 'mime')
            blocked = ('ancestors-only', 'passive-directives', 'self', 'port', 'intersection', 'sandbox', 'overflow', 'credentials', 'integrity', 'downgrade', 'meta-policy')
            for case in (*accepted, *denied, *blocked, 'wildcard'):
                started = monotonic()
                nav(win, addr, f'{page.url}/{case}')
                try:
                    edit, body = until(lambda: read(f'End {case}.'), 14 if case == 'stall' else 10)
                except AssertionError as error:
                    raise AssertionError((case, page.hits, cdn.hits)) from error
                assert ('Visible without stylesheet' not in body) == (case in accepted), (case, body)
                if case == 'wildcard':
                    assert 'Visible without local import' not in body, (case, body)
                if case == 'mixed-mode':
                    assert 'Visible without passive response' not in body, body
                    assert 'Visible without anonymous response' not in body, body
                if case == 'stall':
                    assert 2.2 <= monotonic() - started < 7.5
                    assert 'Marker after stalled sheet' not in body
                if case in accepted:
                    left = send(edit, 0xd6, body.index('Source listing'), 0)
                    right = send(edit, 0xd6, body.index('Package details'), 0)
                    assert left != -1 and right == left + 321, (case, left, right)
            expected = Counter(f'/{case}.css' for case in (*accepted, *denied, 'wildcard'))
            expected.update([*(f'/theme-{index}.css' for index in range(6)), '/before-stall.css', '/after-stall.css', '/chunk-first.css', '/close-middle.css'])
            expected['/mixed-mode.css'] = 2
            assert cdn.hits == expected, (cdn.hits, expected)
            assert not page.hits['/foreign-root-to-document.css'], page.hits
            assert page.hits['/from-document.css'] == page.hits['/from-document-child.css'] == 2, page.hits
            ports = {path: port for path, _, port in cdn.requests}
            assert len({ports[f'/theme-{i}.css'] for i in range(6)} | {ports['/many.css']}) == 1, ports
            assert ports['/before-stall.css'] == ports['/stall.css'] != ports['/after-stall.css'], ports
            assert ports['/chunk-first.css'] == ports['/close-middle.css'] != ports['/reconnect.css'], ports
            wildcard_ports = [port for path, _, port in cdn.requests if path == '/wildcard.css']
            assert len(set(wildcard_ports)) == 2, wildcard_ports
            mixed_origins = [headers.get('Origin') for path, headers, _ in cdn.requests
                             if path == '/mixed-mode.css']
            assert mixed_origins == [None, page.url], mixed_origins
            for path, headers, _ in cdn.requests:
                if path in ('/no-attribute.css', '/no-cors.css'):
                    assert 'Origin' not in headers, (path, headers)
                elif path != '/mixed-mode.css':
                    assert headers['Origin'] == page.url, (path, headers)
                assert not {'authorization', 'cookie', 'referer', 'if-none-match'} & {key.lower() for key in headers}, (path, headers)
            for path, allowed in (('/picture-allowed', True), ('/picture-blocked', False)):
                nav(win, addr, page.url + path)
                edit, _ = until(lambda: read(path))
                until(lambda: (IMAGES[1][0] in ImageGrab.grab(window=edit).convert('RGB').getdata()) == allowed)
                assert cdn.hits['/end.png'] == 1
            assert page.hits['/start.png'] == 2
            for path in ('/direct-allowed','/direct-denied'):
                nav(win,addr,page.url+path)
                edit,_=until(lambda: read(path))
                until(lambda: (IMAGES[1][0] in ImageGrab.grab(window=edit).convert('RGB').getdata()) == path.endswith('allowed'))
                assert cdn.hits['/end.png']==2
            nav(win,addr,page.url+'/direct-no-policy')
            edit,_=until(lambda: read('/direct-no-policy'))
            until(lambda: IMAGES[1][0] in ImageGrab.grab(window=edit).convert('RGB').getdata())
            assert cdn.hits['/end.png']==3
            print('PASS', exe, 'TLS CSS, CSP, grid geometry and image redirect (GET and pixels)')


if __name__ == '__main__':
    for name in sys.argv[2:]:
        check(name, sys.argv[1])
