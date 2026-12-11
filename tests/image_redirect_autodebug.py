"""Verify actual Win98 HTTPS image redirects without a public-network dependency."""
import argparse
from collections import Counter
from contextlib import ExitStack
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
import subprocess
import sys
import tempfile
from threading import Thread
from time import monotonic, sleep

from PIL import Image, ImageChops
from image_priority_window import png
from tls_fixture import certs

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools/auto_debug'))
from server import Coordinator, Handler, PUBLISHER, atomic_text, queue

BIND = '192.168.64.1'
PIXEL = (11, 153, 121)
IMAGE = png(PIXEL, (160, 80))
PAGES = ('allowed', 'denied', 'twice', 'unresolved', 'star-redirect', 'star-direct', 'star-explicit')
VISIBLE = ('allowed', 'star-explicit')
DIRECT = ('star-direct', 'star-explicit')
CROP = (32, 108, 992, 696)


class Site(BaseHTTPRequestHandler):
    def log_message(self, *_):
        pass

    def do_GET(self):
        site = self.server
        site.hits.append((self.path, tuple(self.headers.get(k) for k in
                          ('Authorization', 'Cookie', 'Referer', 'Origin', 'If-None-Match'))))
        case = self.path[1:]
        status, mime, body, fields = 200, 'text/plain', b'', {}
        if site.cdn:
            if case == 'final.png':
                mime, body = 'image/png', IMAGE
            elif case == 'hop.png':
                status = 302
                fields['Location'] = site.origin + '/final.png'
            else:
                status = 404
        elif case in PAGES:
            mime = 'text/html'
            src = site.other + '/final.png' if case in DIRECT else '/start-' + case + '.png'
            body = (f'<body><h1>Image {case}</h1><p>Before the illustration</p>'
                    f'<img src="{src}" alt="Readable image caption">'
                    '<p>After the illustration</p></body>').encode('ascii')
            target = {'denied': '', 'unresolved': ' https://0.0.0.0'}.get(case, ' ' + site.other)
            policy = "img-src 'self'" + target
            if case.startswith('star-'):
                policy = 'img-src * data:' + (' ' + site.other if case == 'star-explicit' else '')
            fields['Content-Security-Policy'] = policy
        elif case.startswith('start-'):
            status = 302
            if case == 'start-unresolved.png':
                fields['Location'] = 'https://0.0.0.0/final.png'
            else:
                fields['Location'] = site.other + ('/hop.png' if case == 'start-twice.png' else '/final.png')
            fields['ETag'] = '"origin-private"'
            fields['Set-Cookie'] = 'fixture=do-not-forward'
        else:
            status = 404
        self.send_response(status)
        self.send_header('Content-Type', mime)
        self.send_header('Content-Length', str(len(body)))
        for k, v in fields.items():
            self.send_header(k, v)
        self.end_headers()
        self.wfile.write(body)


def create_site(stack, tls, cdn):
    site = stack.enter_context(ThreadingHTTPServer((BIND, 0), Site))
    site.origin = f'https://{BIND}:{site.server_port}'
    site.socket = tls.wrap_socket(site.socket, server_side=True)
    site.cdn, site.hits = cdn, []
    return site


def check(openssl):
    with tempfile.TemporaryDirectory(prefix='tb-image-tls-') as temp, ExitStack() as stack:
        stage = Path(temp)
        tls, = certs(stage, openssl, BIND)
        subprocess.run(['pwsh', '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', 'win32/build.ps1',
                        '-Mode', 'Win98', '-Theme', 'PinkGreen', '-Variant', 'WssFixture', '-AutoDebug',
                        '-WssFixtureCa', str(stage / 'root.pem')], cwd=ROOT, check=True)
        exe = ROOT / 'build/TimeBridge-Interactive-PinkGreen-Win98-MMX-WssFixture-AutoDebug.exe'
        home = ROOT / 'build/auto-debug-vm-acceptance'
        origin, cdn = create_site(stack, tls, False), create_site(stack, tls, True)
        origin.other = cdn.origin
        coordinator = stack.enter_context(Coordinator((BIND, 8089), home))
        for service in (origin, cdn, coordinator):
            Thread(target=service.serve_forever, daemon=True).start()
            stack.callback(service.shutdown)
        job = None
        try:
            lines = ['TBDEBUG 1']  # All eight screenshot slots are asserted below.
            for case in PAGES:
                lines += [f'OPEN {origin.origin}/{case}', 'WAIT COMPLETE 45000', f'LOG {case}',
                          f'ASSERT_VISIBLE "Image {case}"',
                          ('ASSERT_ABSENT' if case in VISIBLE else 'ASSERT_VISIBLE') + ' "Readable image caption"',
                          f'SHOT {case}']
                if case == 'allowed':
                    lines += ['OPEN about:blank', 'BACK', 'WAIT COMPLETE 10000',
                              'ASSERT_VISIBLE "Image allowed"', 'SHOT restored']
            lines += ['EXIT']
            script = stage / 'img-redirect.tbs'
            script.write_text('\n'.join(lines) + '\n', encoding='ascii')
            device = 'win98-vm'
            job = Handler.find_job(home / device, queue(home, device, exe, script, PUBLISHER, 8))
            print(job, flush=True)
            result = job / 'result'
            deadline = monotonic() + 100
            while not (result / 'AGENT.LOG').is_file():
                if monotonic() >= deadline:
                    raise TimeoutError(job)
                sleep(.2)
            log = (result / 'DEBUG.LOG').read_text(encoding='ascii', errors='replace')
            print(log, end='')
            assert "start-unresolved.png: DNS for '0.0.0.0' returned 0.0.0.0; no TCP attempt" in log
            assert (result / 'AGENT.LOG').read_text().splitlines() == ['state=exited', 'exit=0']
            assert (result / 'RESULT.TXT').read_text().splitlines() == [
                'status=ok', f'line={len(lines)}', f'screenshots={len(PAGES) + 1}']
            expected_hits = Counter('/' + case for case in PAGES)
            expected_hits.update(f'/start-{case}.png' for case in PAGES if case not in DIRECT)
            assert Counter(path for path, _ in origin.hits) == expected_hits, origin.hits
            assert cdn.hits == [(path, (None,) * 5) for path in ('/final.png', '/hop.png', '/final.png')], cdn.hits
            frames = {}
            for name in (*PAGES, 'restored'):
                shot, = result.glob(f'*-{name}.bmp')
                with Image.open(shot) as im:
                    frames[name] = im.convert('RGB').crop(CROP)
                colors = frames[name].getcolors(CROP[2] * CROP[3])
                pixels = sum(count for count, rgb in colors if rgb == PIXEL)
                expected = pixels >= 6000 if name in (*VISIBLE, 'restored') else pixels == 0
                assert expected, (name, pixels)
            assert not ImageChops.difference(frames['allowed'], frames['restored']).getbbox()
            print('PASS: Win98 TLS redirect PNG and Back pixels; denied and unresolved targets not connected; wildcard cannot authorize a different port or redirect; no forwarded credentials')
        finally:
            if job is not None and not (job / 'result/AGENT.LOG').is_file():
                atomic_text(job / 'cancel', 'cancel\n')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--openssl', default='openssl')
    check(parser.parse_args().openssl)
