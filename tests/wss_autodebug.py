"""Signed Win98 browser WSS acceptance against a private, ephemeral TLS origin."""
import argparse
from collections import Counter
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
from pathlib import Path
import secrets
import shutil
import socket
import ssl
import subprocess
import sys
import tempfile
from threading import Event, Lock, Thread
import time

from wsproto.events import CloseConnection, Ping, Pong, TextMessage

from tls_fixture import certs

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools/auto_debug'))
sys.path.insert(0, str(ROOT / 'demo/folio'))
from server import Coordinator, Handler, PUBLISHER, atomic_text, queue, register
from local_ws_server import accept

SCRIPT = '''TBDEBUG 1
ON_FAILURE_SHOT failure
OPEN {base}/live
WAIT COMPLETE 20000
WAIT TEXT 20000 "Proof {word}"
WAIT TEXT 20000 "Open 1 Error 3 Close 3"
ASSERT_TEXT "Ordered burst 17"
WAIT TEXT 10000 "TLS timer after ordered burst"
ASSERT_TEXT "Retained article after push"
SHOT disconnected
OPEN {base}/clean
WAIT TEXT 20000 "Open 1 Close 3"
ASSERT_ABSENT "Error 3"
OPEN {base}/idle
WAIT TEXT 20000 "Open 1"
OPEN {base}/next
WAIT COMPLETE 20000
ASSERT_TEXT "Fresh document after leaving WSS"
ASSERT_ABSENT "Open 1"
SHOT destination
OPEN {base}/csp
WAIT COMPLETE 20000
ASSERT_TEXT "Fallback not connected"
ASSERT_ABSENT "Open 1"
OPEN {base}/mixed
WAIT TEXT 20000 "Endpoint declined"
OPEN {base}/mismatch
WAIT TEXT 20000 "Error 3 Close 3"
ASSERT_ABSENT "Open 1"
ASSERT_TEXT "Proof not received"
ASSERT_TEXT "Retained article after push"
SHOT rejected
EXIT
'''


def document(ref):
    # The proof and sequence values come exclusively from the WSS endpoint.
    return ('''<!doctype html><meta charset="utf-8"><title>Native WSS fixture</title>
<h1>Native WSS acceptance</h1><p id="proof">Proof not received</p>
<p id="state">Fallback not connected</p><p id="ordering">Awaiting events</p>
<p>Retained article after push</p><p id="timer">TLS timer waiting</p><script>
var proof=document.getElementById('proof'), statusLine=document.getElementById('state');
var ordering=document.getElementById('ordering'), n=0, valid=true, trail='';
try {
  var ws=new WebSocket(''' + json.dumps(ref) + ''');
  statusLine.textContent='Waiting for handshake';
  ws.onopen=function() { trail='Open '+ws.readyState; statusLine.textContent=trail; };
  ws.onmessage=function(ev) {
    var row=JSON.parse(ev.data);
    if (row.word) proof.textContent='Proof '+row.word;
    if (row.seq) {
      n=n+1; valid=valid && n===row.seq;
      ordering.textContent=(valid?'Ordered burst ':'Wrong order ')+n;
      if(n===17 && valid) setTimeout(function(){
        document.getElementById('timer').textContent='TLS timer after ordered burst';
      },300);
    }
  };
  ws.onerror=function() { trail+=(trail?' ':'')+'Error '+ws.readyState; statusLine.textContent=trail; };
  ws.onclose=function() { trail+=(trail?' ':'')+'Close '+ws.readyState; statusLine.textContent=trail; };
} catch(e) { statusLine.textContent='Endpoint declined'; }
</script>''').encode('ascii')


class SiteHandler(BaseHTTPRequestHandler):
    def log_message(self, *_):
        pass

    def do_GET(self):
        srv, route = self.server, self.path
        with srv.lock:
            srv.hits[route] += 1
        if route in ('/wire', '/clean-wire', '/idle-wire'):
            self.websocket(route)
            return
        routes = {'/live': f'wss://{srv.authority}/wire', '/clean': '/clean-wire',
                  '/idle': '/idle-wire', '/csp': '/forbidden-csp',
                  '/mixed': f'ws://{srv.authority}/forbidden-mixed', '/mismatch': '/wrong-wire'}
        if route == '/next':
            data = b'<!doctype html><h1>Fresh document after leaving WSS</h1>'
        elif route in routes:
            data = document(routes[route])
        else:
            self.send_error(404)
            return
        self.send_response(200)
        self.send_header('Content-Type', 'text/html; charset=utf-8')
        self.send_header('Content-Length', str(len(data)))
        self.send_header('Cache-Control', 'no-store')
        if route == '/csp':
            self.send_header('Content-Security-Policy', "script-src 'none'; connect-src 'none'")
        self.end_headers()
        self.wfile.write(data)

    def websocket(self, route):
        s = self.server
        self.connection.settimeout(15)
        try:
            assert self.connection.version() == 'TLSv1.2'
            assert self.headers['Origin'] == f'https://{s.authority}'
            assert self.headers['Host'] == s.authority
            assert self.headers.get('Cookie') is None and self.headers.get('Authorization') is None
            ws = accept(self)

            def receive(expected):
                while True:
                    chunk = self.connection.recv(2048)
                    assert chunk, f'EOF before {expected.__name__}'
                    ws.receive_data(chunk)
                    for e in ws.events():
                        if isinstance(e, expected):
                            return e

            if route == '/idle-wire':
                assert not self.connection.recv(2048), 'Read-only idle socket sent application data'
                s.left.set()
            elif route == '/clean-wire':
                self.connection.sendall(ws.send(CloseConnection(code=1000, reason='done')))
                assert receive(CloseConnection).code == 1000
                s.clean.set()
            else:
                data = json.dumps({'word': s.word})
                half = len(data)//2
                self.connection.sendall(ws.send(TextMessage(data=data[:half], message_finished=False)) +
                                        ws.send(Ping(payload=b'win98-tls')) +
                                        ws.send(TextMessage(data=data[half:])))
                assert receive(Pong).payload == b'win98-tls'
                s.pong.set()
                data = b''.join(ws.send(TextMessage(data=json.dumps({'seq': n}))) for n in range(1, 18))
                self.connection.sendall(data)
                self.connection.shutdown(socket.SHUT_WR)  # abrupt WebSocket EOF, not a Close frame
        except Exception as exc:
            s.errors.append(repr(exc))


class Site(ThreadingHTTPServer):
    def __init__(self, bind, contexts):
        super().__init__((bind, 0), SiteHandler)
        self.authority = f'{bind}:{self.server_port}'
        self.contexts = contexts
        self.hits = Counter()
        self.lock = Lock()
        self.left, self.pong, self.clean, self.wrong_leaf = [Event() for _ in range(4)]
        self.errors = []
        self.word = 'R' + secrets.token_hex(4)

    def get_request(self):
        sock, address = super().get_request()
        sock.settimeout(15)
        with self.lock:
            wrong = bool(self.hits['/mismatch'])
        if wrong:
            self.wrong_leaf.set()  # only the second TLS connection for that page
        try:
            return self.contexts[wrong].wrap_socket(sock, server_side=True), address
        except OSError:
            sock.close()
            raise


def check(args):
    bind = '192.168.64.1' if args.guest else '127.0.0.1'
    with tempfile.TemporaryDirectory(prefix='tb-wss-fixture-') as path:
        tmp = Path(path)
        contexts = certs(tmp, args.openssl, bind, mismatched=True)
        name = 'TimeBridge-Interactive-PinkGreen-Win98-MMX-WssFixture-AutoDebug.exe'
        exe = ROOT / 'build' / name
        subprocess.run(['pwsh', '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', 'win32/build.ps1',
                        '-Mode', 'Win98', '-Theme', 'PinkGreen', '-Variant', 'WssFixture', '-AutoDebug',
                        '-WssFixtureCa', str(tmp / 'root.pem')], cwd=ROOT, check=True)
        jobs = ROOT / 'build/auto-debug-vm-acceptance' if args.guest else tmp / 'jobs'
        device = 'win98-vm' if args.guest else 'desktop'
        with Site(bind, contexts) as site, Coordinator((bind, 8089 if args.guest else 0), jobs) as coordinator:
            for srv in (site, coordinator):
                Thread(target=srv.serve_forever, daemon=True).start()
            process = job = None
            try:
                script = tmp / 'wss.tbs'
                script.write_text(SCRIPT.format(base=f'https://{site.authority}', word=site.word), encoding='ascii')
                if not args.guest:
                    runner = tmp / 'runner'
                    runner.mkdir()
                    shutil.copyfile(ROOT / 'build/tbagent.exe', runner / 'tbagent.exe')
                    register(jobs, device, bind, coordinator.server_port, runner / 'AGENT.INI')
                    with (runner / 'AGENT.INI').open('a', encoding='ascii') as config:
                        config.write('Once=1\n')
                job = Handler.find_job(jobs / device, queue(jobs, device, exe, script, PUBLISHER, 8))
                print(job, flush=True)
                if not args.guest:
                    process = subprocess.Popen([str(runner / 'tbagent.exe')], cwd=runner)
                result = job / 'result'
                deadline = time.monotonic() + 100
                while not (result / 'AGENT.LOG').is_file():
                    if time.monotonic() >= deadline:
                        raise TimeoutError(f'No result for {job.name}')
                    if process is not None and process.poll() is not None:
                        raise RuntimeError(f'Desktop runner exited {process.returncode}')
                    time.sleep(.15)
                if not args.guest:
                    archive = ROOT / 'build/wss-autodebug-desktop' / job.name
                    shutil.copytree(job, archive, ignore=shutil.ignore_patterns('TB98.EXE'))
                print((result / 'DEBUG.LOG').read_text(encoding='utf-8', errors='replace'), end='')
                report = (result / 'RESULT.TXT').read_text(encoding='ascii').splitlines()
                assert report == ['status=ok', f'line={len(SCRIPT.splitlines())}', 'screenshots=3'], report
                assert (result / 'AGENT.LOG').read_text().splitlines() == ['state=exited', 'exit=0']
                assert site.pong.wait(1) and site.clean.wait(1) and site.left.wait(1) and site.wrong_leaf.is_set(), site.errors
                assert not site.errors, site.errors
                expected = dict.fromkeys(('/live', '/wire', '/clean', '/clean-wire', '/idle', '/idle-wire',
                                          '/next', '/csp', '/mixed', '/mismatch'), 1)
                assert site.hits == expected, (site.hits, expected)
                print('PASS: WSS TLS1.2, split JSON/pong, 17 ordered messages, abnormal/clean close, navigation EOF, CSP, mixed scheme and wrong certificate')
            finally:
                if job and not (job / 'result/AGENT.LOG').is_file():
                    atomic_text(job / 'cancel', 'cancel\n')
                if process is not None:
                    try:
                        process.wait(timeout=4)
                    except subprocess.TimeoutExpired:
                        process.terminate()
                        process.wait(timeout=4)
                coordinator.shutdown()
                site.shutdown()


if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--guest', action='store_true')
    p.add_argument('--openssl', required=True, help='Path to OpenSSL executable')
    check(p.parse_args())
