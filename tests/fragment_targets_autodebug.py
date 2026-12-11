"""Real fragment clicks in the reader, with local replay and an optional public sample."""
import argparse
from collections import Counter
from contextlib import ExitStack
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
import re
import shutil
import subprocess
from tempfile import TemporaryDirectory
from threading import Thread
import time

from document_gzip_autodebug import ROOT, Coordinator, Handler, PUBLISHER, atomic_text, queue, register

FILL = '<p>Ordinary paragraph separating two positions in this document.</p>' * 32
PAGE = ("<head><style>.ghost { display: none }</style></head><body>"
        "<p><a href='#late'>Jump forward to legacy</a></p>"
        "<p><a href='#prefer'>Choose ID before NAME</a></p>"
        "<p><a href='#Spaced%20place'>Jump using URL escapes</a></p>"
        "<p><a href='#exact%20literal'>Keep literal spelling first</a></p>"
        "<p><a href='#missing'>Click a mismatched name</a></p>"
        "<p><a href='#Ghost'>Click a CSS hidden target</a></p>"
        "<a name=early></a><h2>Earlier landmark</h2>"
        "<a name=prefer></a><h2>Wrong NAME here</h2>"
        "<a name=Missing></a><a name=Ghost class=ghost></a>" + FILL +
        "<a name=late></a><h2>Later legacy heading</h2>"
        "<p><a href='#early'>Go to earlier landmark</a></p>" + FILL +
        "<p id=prefer>Preferred inline target</p>" + FILL +
        "<a name='Spaced place'></a><h2>Decoded target here</h2>" + FILL +
        "<a name='exact literal'></a><h2>Do not pick this decoded spelling</h2>" + FILL +
        "<a name='exact%20literal'></a><h2>Literal target wins here</h2>"
        "<p><a href='/other'>Leave from this reading position</a></p>" + FILL +
        "</body>").encode('ascii')
LOCAL = '''TBDEBUG 1
ON_FAILURE_SHOT failures
OPEN {url}
WAIT COMPLETE 22000
LOG original
CLICK_TEXT "Click a mismatched name"
ASSERT_VISIBLE "Jump forward to legacy"
CLICK_TEXT "Click a CSS hidden target"
ASSERT_VISIBLE "Jump forward to legacy"
CLICK_TEXT "Jump forward to legacy"
ASSERT_VISIBLE "Later legacy heading"
SHOT jumped
CLICK_TEXT "Go to earlier landmark"
ASSERT_VISIBLE "Earlier landmark"
SCROLL -60000
CLICK_TEXT "Choose ID before NAME"
ASSERT_VISIBLE "Preferred inline target"
SCROLL -60000
CLICK_TEXT "Jump using URL escapes"
ASSERT_VISIBLE "Decoded target here"
SCROLL -60000
CLICK_TEXT "Keep literal spelling first"
ASSERT_VISIBLE "Literal target wins here"
SHOT before-leaving
CLICK_TEXT "Leave from this reading position"
WAIT COMPLETE 15000
ASSERT_TEXT "Auxiliary destination"
BACK
WAIT COMPLETE 15000
ASSERT_VISIBLE "Literal target wins here"
SHOT after-back
EXIT
'''
TIMING = """TBDEBUG 1
OPEN {url}
WAIT FIRST_PAINT 20000
LOG timing-first
WAIT COMPLETE 20000
LOG timing-complete
EXIT
"""
PUBLIC_URL = 'https://www.w3.org/TR/html401/struct/links.html'
PUBLIC = '''TBDEBUG 1
ON_FAILURE_SHOT failures
OPEN {url}
WAIT COMPLETE 40000
JUMP "Nested links are illegal"
WAIT PAINT 5000
LOG before-legacy-click
CLICK_TEXT "Nested links are illegal"
ASSERT_VISIBLE "12.2.2 Nested links are illegal"
SHOT named-section
EXIT
'''


class Origin(BaseHTTPRequestHandler):
    def log_message(self, *_):
        pass

    def do_GET(self):
        self.server.hits.append(self.path)
        if self.path not in ('/legacy', '/other'):
            self.send_error(404)
            return
        data = PAGE if self.path=='/legacy' else b'<p>Auxiliary destination</p>'
        self.send_response(200)
        self.send_header('Content-Type', 'text/html; charset=utf-8')
        self.send_header('Content-Length', str(len(data)))
        self.end_headers()
        self.wfile.write(data)


def check(args):
    bind, device = ('192.168.64.1', 'win98-vm') if args.guest else ('127.0.0.1', 'desktop')
    with ExitStack() as stack:
        stage = Path(stack.enter_context(TemporaryDirectory(prefix='tb-fragment-targets-')))
        home = ROOT / 'build/auto-debug-vm-acceptance' if args.guest else stage / 'host'
        origin = stack.enter_context(ThreadingHTTPServer((bind, 0), Origin))
        origin.hits = []
        service = stack.enter_context(Coordinator((bind, 8089 if args.guest else 0), home))
        for server in (origin, service):
            Thread(target=server.serve_forever, daemon=True).start()
            stack.callback(server.shutdown)
        process, job = None, None
        try:
            if not args.guest:
                runner = stage / 'runner'
                runner.mkdir()
                shutil.copyfile(ROOT / 'build/tbagent.exe', runner / 'tbagent.exe')
                register(home, device, bind, service.server_port, runner / 'AGENT.INI')
                process = subprocess.Popen([str(runner / 'tbagent.exe')], cwd=runner)
            base = f'http://{bind}:{origin.server_port}'
            cases = [('local', base + '/legacy', LOCAL, args.exe)]
            if args.public:
                cases.append(('public', PUBLIC_URL, PUBLIC, args.exe))
            if args.baseline:
                cases += [('timing-old', base + '/legacy', TIMING, args.baseline),
                          ('timing-new', base + '/legacy', TIMING, args.exe)]
            for label, url, template, exe in cases:
                hits_before = len(origin.hits)
                test = stage / f'{label}.tbs'
                test.write_text(template.format(url=url), encoding='ascii')
                job = Handler.find_job(home / device, queue(home, device, exe.resolve(), test, PUBLISHER, 8))
                print(label, job, flush=True)
                result = job / 'result'
                deadline = time.monotonic() + 100
                while not (result / 'AGENT.LOG').is_file():
                    if time.monotonic() >= deadline:
                        raise TimeoutError(job)
                    time.sleep(.25)
                report = (result / 'RESULT.TXT').read_text().splitlines()
                log = (result / 'DEBUG.LOG').read_text()
                print(log, end='')
                assert report[0]=='status=ok', (report, origin.hits)
                if label=='local':
                    # A jump never starts a navigation request. The one real
                    # departure is followed by an in-memory history restore.
                    assert Counter(origin.hits)=={'/legacy': 1, '/other': 1}, origin.hits
                    from PIL import Image, ImageChops
                    with Image.open(next(result.glob('*before-leaving.bmp'))) as before, Image.open(next(result.glob('*after-back.bmp'))) as after:
                        area = (24, 100, 1000, 695)
                        assert not ImageChops.difference(before.convert('RGB').crop(area), after.convert('RGB').crop(area)).getbbox()
                if label.startswith('timing-'):
                    assert origin.hits[hits_before:]==['/legacy'], origin.hits
                    assert re.search(r'NAV parsed elapsed=[0-9]+ ms', log), log
                    for phase in ('first', 'complete'):
                        assert re.search(rf'^[0-9]+ ms step [0-9]+ timing-{phase} line', log, re.M), log
                print('PASS', label, flush=True)
        finally:
            if job is not None and not (job / 'result/AGENT.LOG').is_file():
                atomic_text(job / 'cancel', 'cancel\n')
            if process is not None and process.poll() is None:
                process.terminate()
                process.wait(timeout=8)


if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('exe', type=Path)
    p.add_argument('--guest', action='store_true')
    p.add_argument('--public', action='store_true')
    p.add_argument('--baseline', type=Path, help='also compare first paint and complete on the same cold local sample')
    check(p.parse_args())
