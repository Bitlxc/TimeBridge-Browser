"""Win98 HTTPS article-image connection batches with per-handshake delay."""
import argparse
from collections import Counter
from contextlib import ExitStack
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
import re
import shutil
import socket
import subprocess
import tempfile
from threading import Thread
import time

from PIL import Image, ImageChops
from packed_gallery_autodebug import asset, LARGE, SMALL
from content_link_autodebug import ROOT, Coordinator, Handler, PUBLISHER, atomic_text, queue, register
from tls_fixture import certs

SMALL_N = 12
SLOW_HANDSHAKE_SECONDS = .44
URLS = {'/gallery', '/prime', '/validate', '/frames'}
STALL_IMAGES = {
    '/idle': ('/a.png', '/idle.png', '/partial.png', '/after.png'),
    '/budget': ('/a.png', '/drip.png', '/skip.png'),
}
CROP = (209, 108, 800, 696)
SPECIAL = {'/cached.png': 14, '/poison.png': 15, '/a.png': 16, '/b.png': 17,
           '/cut.png': 18, '/after.png': 19}


def tag(name, w, h):
    return f'<img src="{name}" width="{w}" height="{h}" alt="Alt {name}">'


class Origin(BaseHTTPRequestHandler):
    protocol_version = 'HTTP/1.1'

    def log_message(self, *_):
        pass

    def do_GET(self):
        site, path = self.server, self.path
        if path in URLS or path in STALL_IMAGES:
            site.phase = path
        port = self.client_address[1]
        etag = self.headers.get('If-None-Match')
        phase = site.phase
        status, head, body = 200, {}, b''
        mime = 'image/png'
        if path in URLS or path in STALL_IMAGES:
            mime = 'text/html'
            before = '<h1>Session ' + path[1:] + '</h1>'
            if path == '/gallery':
                before += ''.join(tag(f'/s{i}.png', 32, 32) for i in range(SMALL_N))
                before += '<h2>Large gallery</h2>' + ''.join(tag(f'/l{i}.png', 80, 64) for i in range(4))
            elif path in STALL_IMAGES:
                before += ''.join(tag(p, 32, 32) for p in STALL_IMAGES[path])
            elif path == '/frames':
                before += ''.join(tag(p, 32, 32) for p in ('/a.png', '/b.png', '/cut.png', '/after.png'))
            else:
                before += tag('/cached.png', 32, 32) + tag('/poison.png', 32, 32) + tag('/a.png', 32, 32)
            body = (before + '<p>Visible footer</p>').encode('ascii')
        elif path in site.assets:
            body = site.assets[path]
            if path in ('/cached.png', '/poison.png'):
                head['ETag'] = '"tag-' + path[1:-4] + '"'
                if etag == head['ETag']:
                    status = 304
                    if path == '/poison.png':
                        head['ETag'] = '"wrong-tag"'
        else:
            status = 404
        site.hits.append((phase, path, port, etag, status, self.headers.get('Connection'),
                          tuple(self.headers.get(k) for k in ('Cookie', 'Authorization', 'Referer', 'Origin')),
                          time.perf_counter_ns()))
        if path == '/idle.png' and any(p == '/a.png' and n == port for _, p, n, *_ in site.hits):
            time.sleep(8)
            self.close_connection = True
            return
        self.send_response(status)
        self.send_header('Content-Type', mime)
        chunked = phase == '/frames' and path == '/a.png'
        cut = phase == '/frames' and path == '/cut.png'
        if phase == '/frames' and path == '/b.png':
            self.send_header('Connection', 'keep-alive, Close')
            self.close_connection = True
        if path == '/drip.png':
            self.send_header('Content-Length', '1024')
        elif chunked:
            self.send_header('Transfer-Encoding', 'chunked')
        else:
            self.send_header('Content-Length', str(len(body)+(23 if cut else 0)))
        for k, v in head.items():
            self.send_header(k, v)
        self.end_headers()
        if path in ('/partial.png', '/drip.png'):
            try:
                self.wfile.write(body[:8])
                if path == '/partial.png':
                    time.sleep(8)
                else:
                    for _ in range(27):
                        time.sleep(1)
                        self.wfile.write(b'\0')
            except OSError:
                pass
            self.close_connection = True
            return
        if chunked:
            for part in (body[:17], body[17:]):
                self.wfile.write(f'{len(part):x}\r\n'.encode() + part + b'\r\n')
            self.wfile.write(b'0\r\n\r\n')
        elif status == 200:
            self.wfile.write(body if not cut else body[:len(body)//2])
        if cut:
            self.close_connection = True
            try:
                self.connection.shutdown(socket.SHUT_WR)
            except OSError:
                pass

    def finish(self):
        try:
            super().finish()
        finally:
            self.server.closed[self.client_address[1]] = time.perf_counter_ns()


class Site(ThreadingHTTPServer):
    def __init__(self, bind, context):
        super().__init__((bind, 0), Origin)
        self.context, self.phase = context, ''
        self.hits, self.closed = [], {}
        self.assets = {f'/s{i}.png': asset(c, (32,32))[0] for i, c in enumerate(SMALL[:SMALL_N])}
        self.assets.update({f'/l{i}.png': asset(c, (80,64))[0] for i,c in enumerate(LARGE)})
        self.assets.update({p: asset(SMALL[i], (32,32))[0] for p,i in SPECIAL.items()})
        self.assets.update({p: asset(SMALL[i], (32, 32))[0] for i, p in enumerate(
            ('/idle.png', '/partial.png', '/drip.png', '/skip.png'))})

    def process_request_thread(self, sock, address):
        try:
            sock.settimeout(12)
            time.sleep(SLOW_HANDSHAKE_SECONDS)
            conn = self.context.wrap_socket(sock, server_side=True)
        except OSError:
            sock.close()  # A budget-expired handshake never becomes a GET.
            return
        super().process_request_thread(conn, address)


SCRIPT = '''TBDEBUG 1
ON_FAILURE_SHOT failed
OPEN {base}/gallery
WAIT COMPLETE 16000
LOG gallery
ASSERT_VISIBLE "Session gallery"
SHOT gallery
OPEN {base}/prime
WAIT COMPLETE 14000
ASSERT_VISIBLE "Visible footer"
SHOT prime
OPEN {base}/validate
WAIT COMPLETE 14000
ASSERT_VISIBLE "Visible footer"
SHOT validate
OPEN {base}/frames
WAIT COMPLETE 14000
ASSERT_VISIBLE "Alt /cut.png"
ASSERT_VISIBLE "Visible footer"
SHOT frames
OPEN about:blank
BACK
WAIT COMPLETE 14000
ASSERT_VISIBLE "Session frames"
SHOT returned
EXIT
'''


def verify(site, result, baseline, log):
    group = {phase: [h for h in site.hits if h[0] == phase] for phase in URLS}
    ports = {}
    for phase, (doc, *requests) in group.items():
        assert doc[1] == phase and doc[5] == 'close', group[phase]
        assert doc[2] not in [r[2] for r in requests]
        assert all(r[5:7] == ('close' if baseline else 'keep-alive', (None,)*4) for r in requests), requests
        ports[phase] = [r[2] for r in requests]
        assert not baseline or len(set(ports[phase])) == len(requests), requests
        print(f'{phase}: {len(requests)} image GETs / {len(set(ports[phase]))} TLS sockets', flush=True)
    for before, after in zip(('/gallery', '/prime', '/validate'), ('/prime', '/validate', '/frames')):
        assert all(site.closed[p] < group[after][0][-1] for p in ports[before]), (before, site.closed)
    expected = {'/prime': [('/cached.png', 200), ('/poison.png', 200), ('/a.png', 200)],
                '/validate': [('/cached.png', 304), ('/poison.png', 304), ('/poison.png', 200), ('/a.png', 200)],
                '/frames': [('/a.png', 200), ('/b.png', 200), ('/cut.png', 200), ('/after.png', 200)]}
    for phase, want in expected.items():
        assert [(r[1], r[4]) for r in group[phase][1:]] == want, group[phase]
        assert all((r[3] is not None) == (r[4] == 304) for r in group[phase][1:])
    if not baseline:
        a,b,c,d = ports['/validate']; assert a == b != c == d, ports
        a,b,c,d = ports['/frames']; assert a == b and len({b,c,d}) == 3, ports
        assert len(set(ports['/prime'])) == len(set(ports['/gallery'])) == 1, ports
    gallery = [r[1] for r in group['/gallery'][1:]]
    assert gallery[:4] == [f'/l{i}.png' for i in range(4)]
    small = len(gallery)-4
    assert gallery[4:] == [f'/s{i}.png' for i in range(small)]
    assert (0 < small < SMALL_N) if baseline else (small == SMALL_N), small

    def crop(name):
        with Image.open(next(result.glob(f'*-{name}.bmp'))) as im:
            return im.convert('RGB').crop(CROP)

    def pixels(img, c):
        return list(img.getdata()).count(c)

    a,b,c,d,e = map(crop, ('gallery','prime','validate','frames','returned'))
    assert [pixels(a, color) for color in SMALL[:SMALL_N]] == [1024]*small+[0]*(SMALL_N-small)
    for im in (b,c):
        assert all(pixels(im, SMALL[i]) == 1024 for i in (14,15,16))
    assert all(pixels(d, SMALL[i]) == 1024 for i in (16,17,19)) and not pixels(d, SMALL[18])
    assert not ImageChops.difference(d,e).getbbox()
    assert f'decoded={small} visible={small}' in log, log
    print('PASS: exact gallery pixels, valid/invalid 304, chunking, close, truncated body, batch teardown and Back')


STALL_SCRIPT = """TBDEBUG 1
ON_FAILURE_SHOT fail-stalls
LOG before-idle
OPEN {base}/idle
WAIT FIRST_PAINT 18000
LOG after-idle
ASSERT_VISIBLE "Visible footer"
ASSERT_ABSENT "Alt /idle.png"
ASSERT_TEXT "Alt /partial.png"
ASSERT_ABSENT "Alt /after.png"
SHOT idle
LOG before-budget
OPEN {base}/budget
WAIT FIRST_PAINT 24000
LOG after-budget
ASSERT_VISIBLE "Visible footer"
ASSERT_TEXT "Alt /drip.png"
ASSERT_TEXT "Alt /skip.png"
SHOT budget
BACK
WAIT COMPLETE 10000
ASSERT_VISIBLE "Session idle"
SHOT idle-back
EXIT
"""


def verify_stalls(site, result, log):
    idle = [(p, port) for phase, p, port, *_ in site.hits if phase == '/idle']
    budget = [p for phase, p, *_ in site.hits if phase == '/budget']
    assert [p for p, _ in idle] == ['/idle', '/a.png', '/idle.png', '/idle.png', '/partial.png', '/after.png'], idle
    a, b, c, d, e = [port for _, port in idle[1:]]
    assert a == b and c == d and len({a, c, e}) == 3, idle
    assert budget == ['/budget', '/a.png', '/drip.png'], budget
    assert 'IMG batch: first-screen budget exhausted' in log, log

    def elapsed(name):
        a, b = [int(re.search(rf'(\d+) ms step \d+ {mark}-{name} ', log).group(1))
                for mark in ('before', 'after')]
        return b - a

    idle_ms, budget_ms = elapsed('idle'), elapsed('budget')
    assert 9500 <= idle_ms < 18000 and 19000 <= budget_ms < 24000, (idle_ms, budget_ms)

    def crop(name):
        with Image.open(next(result.glob(f'*-{name}.bmp'))) as image:
            return image.convert('RGB').crop(CROP)

    before, back, limited = map(crop, ('idle', 'idle-back', 'budget'))
    assert not ImageChops.difference(before, back).getbbox()
    idle_pixels, limited_pixels = Counter(before.getdata()), Counter(limited.getdata())
    assert [idle_pixels[SMALL[i]] for i in (16, 0, 1, 19)] == [1024, 1024, 0, 1024]
    assert [limited_pixels[SMALL[i]] for i in (16, 2, 3)] == [1024, 0, 0]
    print(f'PASS: idle/reconnect and partial fallback at {idle_ms} ms, shared budget at {budget_ms} ms, Back pixels')


def check(args):
    bind, device = ('192.168.64.1', 'win98-vm') if args.guest else ('127.0.0.1', 'desktop')
    commands = STALL_SCRIPT if args.stalls else SCRIPT
    with ExitStack() as stack:
        stage = Path(stack.enter_context(tempfile.TemporaryDirectory(prefix='tb-image-tls-')))
        tls, = certs(stage, args.openssl, bind)
        subprocess.run(['pwsh','-NoProfile','-File','win32/build.ps1','-Mode','Win98','-Theme','PinkGreen',
                        '-Variant','PictureTlsFixture','-AutoDebug','-ImageTraceSummary',
                        '-WssFixtureCa',str(stage/'root.pem')], cwd=ROOT, check=True)
        exe = ROOT / 'build/TimeBridge-Interactive-PinkGreen-Win98-MMX-PictureTlsFixture-AutoDebug.exe'
        home = ROOT / 'build/auto-debug-vm-acceptance' if args.guest else stage / 'host'
        site = stack.enter_context(Site(bind, tls))
        coord = stack.enter_context(Coordinator((bind, 8089 if args.guest else 0), home))
        for service in (site, coord):
            Thread(target=service.serve_forever, daemon=True).start()
            stack.callback(service.shutdown)
        script = stage / 'picture-tls.tbs'
        script.write_text(commands.format(base=f'https://{bind}:{site.server_port}'), encoding='ascii')
        if not args.guest:
            runner = stage/'runner'; runner.mkdir()
            shutil.copyfile(ROOT/'build/tbagent.exe', runner/'tbagent.exe')
            register(home, device, bind, coord.server_port, runner/'AGENT.INI')
            with (runner/'AGENT.INI').open('a', encoding='ascii') as f:
                f.write('Once=1\n')
        job = Handler.find_job(home/device, queue(home, device, exe, script, PUBLISHER, 8))
        print(job, flush=True)
        agent = None if args.guest else subprocess.Popen([str(runner/'tbagent.exe')], cwd=runner)
        result = job/'result'
        try:
            deadline = time.monotonic()+100
            while not (result/'AGENT.LOG').is_file():
                if time.monotonic() >= deadline or (agent and agent.poll() is not None):
                    raise RuntimeError(f'No result from {job}')
                time.sleep(.1)
            if not args.guest:
                dest = ROOT/'build/image-tls-desktop'/job.name
                shutil.copytree(result, dest)
                print(dest, flush=True)
            log = (result/'DEBUG.LOG').read_text()
            print(log, end='')
            print(Counter(path for _,path,*_ in site.hits), flush=True)
            assert (result/'RESULT.TXT').read_text().splitlines() == ['status=ok',f'line={len(commands.splitlines())}',f'screenshots={3 if args.stalls else 5}']
            assert (result/'AGENT.LOG').read_text().splitlines() == ['state=exited','exit=0']
            if args.stalls:
                verify_stalls(site, result, log)
            else:
                verify(site, result, args.baseline, log)
        finally:
            if not (result/'AGENT.LOG').is_file():
                atomic_text(job/'cancel', 'cancel\n')
            if agent:
                agent.wait(timeout=8)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--openssl', required=True)
    parser.add_argument('--guest', action='store_true')
    parser.add_argument('--baseline', action='store_true', help='Expect per-request TLS and incomplete small gallery')
    parser.add_argument('--stalls', action='store_true', help='Check idle retry, partial body and first-screen budget')
    args = parser.parse_args()
    if args.stalls and args.baseline:
        parser.error('--stalls requires the image deadlines')
    check(args)
