"""Bounded JS timers: run the same reader/WS scenario in desktop and Win98."""
import argparse
from collections import Counter
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import ipaddress
from pathlib import Path
import secrets
import shutil
import subprocess
import sys
import tempfile
from threading import Thread
import time

from PIL import Image, ImageChops
from wsproto.events import CloseConnection, TextMessage

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools/auto_debug'))
sys.path.insert(0, str(ROOT / 'demo/folio'))
from server import Coordinator, Handler, PUBLISHER, atomic_text, queue, register
from local_ws_server import accept


def page(heading, body, js='', footer=False):
    tail = '<p>Fixed reader line</p>' * 45 + '<p>Reading tail landmark</p>' if footer else ''
    script = f'<script>{js}</script>' if js else ''
    return (f'<!doctype html><meta charset="utf-8"><title>Timers</title>'
            f'<h1>{heading}</h1>{body}{tail}{script}').encode('ascii')


SCHEDULE = '''
var v=document.getElementById('v'), a=document.querySelector('#a');
var order='', count=0, ids=[], full=false, rejected=false, chain='';
var unexpected=false;
var expect=function(message, ok) {if(!ok) throw Error(message);};
var bad=function(){unexpected=true; v.textContent='Cancelled callback ran';};
for (var i=0;i<8;i++) ids.push(setInterval(bad,250));
try {setTimeout(bad,250);} catch(e) {full=e instanceof RangeError;}
try {setTimeout('never executable',100);} catch(e) {rejected=e instanceof TypeError;}
expect('limits',full && rejected); expect('unique ids',ids[0]!==ids[1]);
for (i=0;i<8;i++) clearTimeout(ids[i]);
clearTimeout(0); clearInterval(ids[0]); clearTimeout();
var transient=setTimeout(bad,250); clearInterval(transient);
var failed=false;
try {setTimeout(bad,60001);} catch(e) {failed=e instanceof RangeError;}
expect('bounded delay',failed);
var once=setTimeout(function(x,y){
  expect('arguments and this',x===17 && y==='A' && this.document===document);
  order+=y; a.textContent='Order '+order;
},200,17,'A');
clearTimeout(transient); expect('no stale ID alias',once!==transient);
setTimeout(function(){order+='B'; a.textContent='Order '+order;},200);
var period=setInterval(function(){
  count++;
  if (count===2) {
    clearTimeout(period);
    setTimeout(function() { chain+=' nested'; },0);
    chain='Interval cleared';
    // Missed intervals are not replayed. Observe a full interval after the
    // cancellation, measured from this callback instead of page load.
    setTimeout(function(){
      expect('ordered exactly once',order==='AB' && count===2 && !unexpected);
      expect('nested callback',chain==='Interval cleared nested');
      v.textContent='Timer success';
    },600);
  }
  if(count>2) bad();
},300);
'''

REUSE = '''
var v=document.getElementById('v'), n=0;
function bad(){v.textContent='Retired holder ran';}
setTimeout(function(){
  setTimeout(function(label){v.textContent=label+(++n===1?' once':' repeated');}, 0, 'Reused timer');
  for(var i=0;i<keepers.length;i++) clearInterval(keepers[i]);
},100);
var keepers=[];
for(var i=0;i<7;i++) keepers.push(setInterval(bad,500));
'''

WS = '''
var v=document.getElementById('v');
var socket=new WebSocket('/wire');
socket.onopen=function(){v.textContent='Socket idle armed';};
socket.onmessage=function(event){
  var message=event.data;
  setTimeout(function(){v.textContent='Socket timer '+message;},250);
};
socket.onclose=function(){
  setTimeout(function(){v.textContent='Timer after socket close';},200);
};
'''

SCRIPT = '''TBDEBUG 1
ON_FAILURE_SHOT failure
OPEN {base}/schedule
WAIT COMPLETE 15000
JUMP "Reading tail landmark"
ASSERT_VISIBLE "Reading tail landmark"
ASSERT_TEXT "Pending"
SHOT tail-before
WAIT TEXT 9000 "Timer success"
ASSERT_TEXT "Order AB"
ASSERT_ABSENT "Cancelled callback ran"
ASSERT_VISIBLE "Reading tail landmark"
SHOT tail-after
OPEN {base}/reuse
WAIT TEXT 9000 "Reused timer once"
ASSERT_ABSENT "Retired holder ran"
OPEN {base}/socket
WAIT TEXT 9000 "Socket idle armed"
WAIT TEXT 10000 "Socket timer {word}"
SHOT socket
WAIT TEXT 10000 "Timer after socket close"
OPEN {base}/leave
WAIT TEXT 9000 "Previous timer armed"
OPEN {base}/next
WAIT TEXT 12000 "New page timer finished"
ASSERT_ABSENT "Previous timer ran"
ASSERT_ABSENT "Previous timer armed"
OPEN {base}/broken
WAIT COMPLETE 15000
WAIT TEXT 9000 "Last successful value"
ASSERT_TEXT "Keep readable output"
ASSERT_TEXT "Last successful value"
ASSERT_ABSENT "Uncommitted value"
EXIT
'''

BASELINE = '''TBDEBUG 1
ON_FAILURE_SHOT failure
OPEN {base}/baseline
WAIT FIRST_PAINT 15000
LOG compare-first
WAIT COMPLETE 15000
LOG compare-complete
WAIT TEXT 10000 "Legacy count 3"
LOG compare-third
SHOT legacy
EXIT
'''


class Site(BaseHTTPRequestHandler):
    def log_message(self, *_):
        pass

    def do_GET(self):
        server, route = self.server, self.path
        server.hits[route] += 1
        if route == '/wire':
            self.close_connection = True
            try:
                assert self.headers.get('Origin') == f'http://{self.headers.get("Host")}'
                conn = accept(self)
                # Keep the socket open and idle long enough for the browser to
                # disarm its scheduler. No heartbeat/polling drives the JS timer.
                time.sleep(1.5)
                self.connection.sendall(conn.send(TextMessage(data=server.word)))
                time.sleep(3)
                self.connection.sendall(conn.send(CloseConnection(code=1000)))
                self.connection.settimeout(4)
                while data := self.connection.recv(2048):
                    conn.receive_data(data)
                    if any(isinstance(event, CloseConnection) for event in conn.events()):
                        server.closed = True
                        return
            except (OSError, AssertionError) as err:
                server.errors.append(repr(err))
            return
        content = server.pages.get(route)
        if content is None:
            self.send_error(404)
            return
        self.send_response(200)
        self.send_header('Content-Type', 'text/html; charset=utf-8')
        self.send_header('Content-Length', str(len(content)))
        self.send_header('Cache-Control', 'no-store')
        self.end_headers()
        self.wfile.write(content)


def run(args):
    addr = ipaddress.ip_address(args.bind)
    if addr.version != 4 or (args.guest and (not addr.is_private or addr.is_loopback or addr.is_unspecified)):
        raise ValueError('Guest fixture must bind a private reachable IPv4 address')
    if not args.guest and not addr.is_loopback:
        raise ValueError('Desktop fixture must bind to loopback')
    pages = {
        '/schedule': page('Bounded timer queue', '<p id="v">Pending</p><p id="a">No order</p>', SCHEDULE, True),
        '/reuse': page('Slot reuse', '<p id="v">Pending</p>', REUSE),
        '/socket': page('Timer from a socket event', '<p id="v">Pending</p>', WS),
        '/leave': page('Leave pending timer behind', '<p id="v">Previous timer armed</p>',
                       "setTimeout(function(){document.getElementById('v').textContent='Previous timer ran';},2600);"),
        '/next': page('Fresh independent document', '<p id="v">New page pending</p>',
                      "setTimeout(function(){document.getElementById('v').textContent='New page timer finished';},3100);"),
        '/broken': page('Keep readable output', '<p id="v">Original value</p>',
                        "var v=document.getElementById('v'); v.textContent='Last successful value';"
                        "setTimeout(function(){v.textContent='Uncommitted value'; throw Error('fixture');},100);"),
        '/baseline': page('Existing interval compatibility', '<p id="v">Legacy count 0</p>',
                          "var n=0; setInterval(function(){if(n<3)document.getElementById('v').textContent='Legacy count '+(++n);},300);",
                          True),
    }
    with tempfile.TemporaryDirectory(prefix='tb-js-timers-') as d:
        tmp = Path(d)
        home = ROOT / 'build/auto-debug-vm-acceptance' if args.guest else tmp / 'jobs'
        device = 'win98-vm' if args.guest else 'desktop'
        with (ThreadingHTTPServer((args.bind, 0), Site) as site,
              Coordinator((args.bind, 8089 if args.guest else 0), home) as coordinator):
            site.pages, site.word = pages, secrets.token_hex(5)
            site.hits, site.errors, site.closed = Counter(), [], False
            for server in (site, coordinator):
                Thread(target=server.serve_forever, daemon=True).start()
            job = process = None
            try:
                script = tmp / 'timers.tbs'
                test = BASELINE if args.baseline else SCRIPT
                script.write_text(test.format(base=f'http://{args.bind}:{site.server_port}', word=site.word), encoding='ascii')
                if not args.guest:
                    runner = tmp / 'runner'
                    runner.mkdir()
                    shutil.copyfile(ROOT / 'build/tbagent.exe', runner / 'tbagent.exe')
                    register(home,device,args.bind,coordinator.server_port,runner / 'AGENT.INI')
                    with (runner / 'AGENT.INI').open('a', encoding='ascii') as config:
                        config.write('Once=1\n')
                job = Handler.find_job(home / device, queue(home, device, args.exe.resolve(), script, PUBLISHER, 8))
                print(job, flush=True)
                if not args.guest:
                    process = subprocess.Popen([str(runner / 'tbagent.exe')], cwd=runner)
                result = job / 'result'
                deadline = time.monotonic() + 100
                while not (result / 'AGENT.LOG').is_file():
                    if time.monotonic() >= deadline:
                        raise TimeoutError(job)
                    if process is not None and process.poll() is not None:
                        raise RuntimeError(f'Desktop runner exited {process.returncode}')
                    time.sleep(.15)
                if not args.guest:
                    saved = ROOT / 'build/js-timers-desktop' / f'{args.exe.stem}-{site.word}'
                    shutil.copytree(result, saved)
                    print('Evidence:', saved, flush=True)
                log = (result / 'DEBUG.LOG').read_text(errors='replace')
                print(log, end='')
                report = (result / 'RESULT.TXT').read_text().splitlines()
                assert report == ['status=ok', f'line={len(test.splitlines())}',
                                  f'screenshots={1 if args.baseline else 3}'], report
                assert (result / 'AGENT.LOG').read_text().splitlines() == ['state=exited', 'exit=0']
                expected = ('/baseline',) if args.baseline else ('/schedule', '/reuse', '/socket', '/wire',
                                                               '/leave', '/next', '/broken')
                assert site.hits == Counter(expected), (site.hits, expected)
                if not args.baseline:
                    assert site.closed and not site.errors, site.errors
                    assert log.count('js-timer callback failed') == 1, log
                    a, b = (next(result.glob(f'*-tail-{part}.bmp')) for part in ('before', 'after'))
                    with Image.open(a) as first, Image.open(b) as last:
                        crop = (24,100,1000,718)
                        diff = ImageChops.difference(first.convert('RGB').crop(crop), last.convert('RGB').crop(crop))
                        assert diff.getbbox() is None, diff.getbbox()
                    print('PASS: bounded timers, cancel/reuse, WS idle/close, navigation, error rollback, identical tail pixels', dict(site.hits))
                else:
                    print('PASS: existing interval, three updates and one GET', dict(site.hits))
            finally:
                if job and not (job / 'result/AGENT.LOG').is_file():
                    atomic_text(job / 'cancel', 'cancel\n')
                if process is not None:
                    try:
                        process.wait(timeout=4)
                    except subprocess.TimeoutExpired:
                        process.terminate()
                        process.wait(timeout=5)
                coordinator.shutdown()
                site.shutdown()


if __name__ == '__main__':
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('exe', type=Path)
    cli.add_argument('--guest', action='store_true')
    cli.add_argument('--bind', default='127.0.0.1')
    cli.add_argument('--baseline', action='store_true')
    run(cli.parse_args())
