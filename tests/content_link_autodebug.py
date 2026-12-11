"""Exercise the sidebar link budgets through actual reader clicks and Back."""
import argparse
from collections import Counter
from contextlib import ExitStack
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
from threading import Thread
import time

from PIL import Image, ImageChops

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools/auto_debug'))
from server import Coordinator, Handler, PUBLISHER, atomic_text, queue, register


def article(count):
    items = ''.join(f'<p><a href="/nav{i}">Menu entry {i:03d}</a></p>' for i in range(count))
    return ('<!doctype html><div role="navigation">' + items + '</div>'
            '<main><h1>Reading room</h1><p><a href="/chapter?lang=en#details">Open main chapter</a></p>'
            '<p><a href="#notes">Jump to the notes</a></p>' + '<p>More chapter notes.</p>' * 37 +
            '<h2 id="notes">Local notes section</h2>' + '<p>Reference text.</p>' * 36 + '</main>').encode('ascii')


SCRIPT = '''TBDEBUG 1
ON_FAILURE_SHOT unavailable
OPEN {base}/page
WAIT COMPLETE 20000
LOG sidebar-loaded
CLICK_TEXT "Menu entry 000"
WAIT COMPLETE 10000
ASSERT_TEXT "First sidebar page"
BACK
WAIT COMPLETE 10000
JUMP "Open main chapter"
ASSERT_VISIBLE "Open main chapter"
CLICK_READER 420 5
ASSERT_VISIBLE "Open main chapter"
DRAG_READER 2 5 195 5
ASSERT_SELECTED "Open main"
ASSERT_VISIBLE "Open main chapter"
CLICK_READER 420 5
SHOT before
CLICK_TEXT "Open main chapter"
WAIT COMPLETE 10000
ASSERT_VISIBLE "Visited the main chapter"
BACK
WAIT COMPLETE 10000
ASSERT_VISIBLE "Open main chapter"
SHOT returned
CLICK_TEXT "Jump to the notes"
WAIT COMPLETE 10000
ASSERT_VISIBLE "Local notes section"
BACK
WAIT COMPLETE 10000
ASSERT_VISIBLE "Open main chapter"
EXIT
'''
DETAILS = """OPEN {base}/control
WAIT COMPLETE 15000
CLICK_TEXT "Show optional reference"
WAIT COMPLETE 10000
ASSERT_VISIBLE "Extra section heading"
CLICK_TEXT "Show optional reference"
WAIT COMPLETE 10000
ASSERT_ABSENT "Extra section heading"
CLICK_TEXT "Leave disclosure article"
WAIT COMPLETE 10000
ASSERT_VISIBLE "Disclosure navigation target"
EXIT
"""


class Origin(BaseHTTPRequestHandler):
    def log_message(self, *_):
        pass

    def do_GET(self):
        self.server.hits[self.path] += 1
        if self.path not in self.server.pages:
            self.send_error(404)
            return
        page = self.server.pages[self.path]
        page, mime = page if isinstance(page, tuple) else (page, 'text/html')
        self.send_response(200)
        self.send_header('Content-Type', mime)
        self.send_header('Content-Length', str(len(page)))
        self.end_headers()
        self.wfile.write(page)


def run(exe, guest, small, details):
    bind, device = ('192.168.64.1', 'win98-vm') if guest else ('127.0.0.1', 'desktop')
    with ExitStack() as stack:
        stage = Path(stack.enter_context(tempfile.TemporaryDirectory(prefix='tb-content-link-')))
        home = ROOT / 'build/auto-debug-vm-acceptance' if guest else stage / 'jobs'
        site = stack.enter_context(ThreadingHTTPServer((bind, 0), Origin))
        coord = stack.enter_context(Coordinator((bind, 8089 if guest else 0), home))
        site.hits = Counter()
        site.pages = {'/page': article(12 if small else 140), '/nav0': b'<h1>First sidebar page</h1>',
                      '/chapter?lang=en': b'<h1 id="details">Visited the main chapter</h1>'}
        for service in (site, coord):
            Thread(target=service.serve_forever, daemon=True).start()
            stack.callback(service.shutdown)
        script = stage / 'link.tbs'
        if details:
            site.pages.update({
                '/control': (b'<details><summary>Show optional reference</summary>'
                             b'<h2 id="new-heading">Extra section heading</h2></details>'
                             b'<p><a href="/control-target">Leave disclosure article</a></p>'),
                '/control-target': b'<h1>Disclosure navigation target</h1>',
            })
        commands = (SCRIPT.removesuffix('EXIT\n') + DETAILS if details else SCRIPT).format(
            base=f'http://{bind}:{site.server_port}')
        script.write_text(commands, encoding='ascii')
        if not guest:
            shutil.copyfile(ROOT / 'build/tbagent.exe', stage / 'tbagent.exe')
            config = stage / 'AGENT.INI'
            register(home, device, bind, coord.server_port, config)
            with config.open('a', encoding='ascii') as stream:
                stream.write('Once=1\n')
        job = Handler.find_job(home / device, queue(home, device, exe.resolve(), script, PUBLISHER, 8))
        print(job, flush=True)
        result = job / 'result'
        agent = None if guest else subprocess.Popen([str(stage / 'tbagent.exe')], cwd=stage)
        try:
            deadline = time.monotonic() + 65
            while not (result / 'AGENT.LOG').is_file():
                if time.monotonic() >= deadline:
                    raise TimeoutError(job)
                if agent is not None and agent.poll() is not None:
                    raise RuntimeError(f'Desktop agent exited {agent.returncode}')
                time.sleep(.15)
            if not guest:
                archive = ROOT / 'build/content-link-acceptance' / job.name
                shutil.copytree(result, archive)
                print(archive)
            log = (result / 'DEBUG.LOG').read_text(encoding='ascii', errors='replace')
            print(log, end='')
            state = (result / 'RESULT.TXT').read_text().splitlines()
            print(f'GETs: {site.hits}', flush=True)
            assert state == ['status=ok', f'line={len(commands.splitlines())}', 'screenshots=2'], state
            assert (result / 'AGENT.LOG').read_text().splitlines() == ['state=exited', 'exit=0']
            assert site.hits == Counter(site.pages.keys()), site.hits
            positions = re.findall(r'layout-probe Open main chapter (.+) visible=1', log)
            assert len(positions) == 6 and len(set(positions)) == 1, positions
            frames = []
            for name in ('before', 'returned'):
                shot, = result.glob(f'*-{name}.bmp')
                with Image.open(shot) as im:
                    frames.append(im.convert('RGB').crop((24, 100, 1000, 718)))
            assert ImageChops.difference(*frames).getbbox() is None
            print('PASS: sidebar and main links, section jump, selection, miss, exact GETs and Back pixels')
        finally:
            if not (result / 'AGENT.LOG').is_file():
                atomic_text(job / 'cancel', 'cancel\n')
            if agent is not None:
                try:
                    agent.wait(timeout=4)
                except subprocess.TimeoutExpired:
                    agent.terminate()
                    agent.wait(timeout=4)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('exe', type=Path)
    parser.add_argument('--guest', action='store_true')
    parser.add_argument('--small', action='store_true', help='same workflow below the link caps for comparison')
    parser.add_argument('--details', action='store_true', help='also regress a link after closing a heading')
    args = parser.parse_args()
    run(args.exe, args.guest, args.small, args.details)
