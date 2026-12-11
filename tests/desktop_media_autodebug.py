"""Controlled HTTP: media selects both requests and the Win98 page layout."""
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

PAGE = b"""<!doctype html><head><meta charset=utf-8><title>Field journal</title>
<link rel=stylesheet href=/night.css media="(prefers-color-scheme: dark)">
<link rel=stylesheet href=/touch.css media="(hover: none), (pointer: coarse)">
<link rel=stylesheet href=/wide-light.css
 media="screen and (width &gt;= 800px) and (prefers-color-scheme: LIGHT) and (hover)">
<link rel=stylesheet href=/pointers.css media="(any-pointer: fine) and (any-hover)">
<style media="(prefers-color-scheme: dark)">.kept{display:none}</style>
<style media="(pointer: fine)">.embedded{display:none}</style>
</head><body><h1>Field journal</h1>
<div class=frame><main><p>Journal text</p></main><aside><p>Field notes</p></aside></div>
<p class=kept>Kept for daytime reading</p><p class=fromlink>Unstyled rendition</p>
<p class=fromrule>Inactive conditional layout</p><p class=embedded>Inactive embedded layout</p>
<p><a href=/next>Open next entry</a></p></body>"""
LIGHT = b""".fromlink{display:none}
@media (prefers-color-scheme: dark){.kept{display:none}}
@media screen and (min-width: 800px) and (prefers-color-scheme: light){
 .frame{display:grid;grid-template-columns:304px 180px;width:501px;gap:17px;margin:auto;background:#19537d}
 .frame p{color:white}
}"""
POINTER = b"@media (any-hover: hover) and (pointer: fine){.fromrule{display:none}}"
NEXT = b'<!doctype html><meta charset=utf-8><h1>Next field entry</h1>'
RESPONSES = {'/page': ('text/html', PAGE), '/next': ('text/html', NEXT),
             '/wide-light.css': ('text/css', LIGHT), '/pointers.css': ('text/css', POINTER),
             '/night.css': ('text/css', b'.kept{display:none}'),
             '/touch.css': ('text/css', b'.kept{display:none}')}
SCRIPT = """TBDEBUG 1
ON_FAILURE_SHOT failed
OPEN {origin}/page
WAIT FIRST_PAINT 20000
LOG media-first
WAIT COMPLETE 20000
ASSERT_VISIBLE "Kept for daytime reading"
ASSERT_ABSENT "Unstyled rendition"
ASSERT_ABSENT "Inactive conditional layout"
ASSERT_ABSENT "Inactive embedded layout"
ASSERT_VISIBLE "Journal text"
ASSERT_VISIBLE "Field notes"
SHOT first
CLICK_TEXT "Open next entry"
WAIT COMPLETE 15000
ASSERT_VISIBLE "Next field entry"
BACK
WAIT COMPLETE 15000
ASSERT_VISIBLE "Kept for daytime reading"
ASSERT_VISIBLE "Journal text"
ASSERT_VISIBLE "Field notes"
SHOT restored
EXIT
"""
PROBE = re.compile(r'layout-probe (Journal text|Field notes) rows=\d+ pending=0 top=\d+ line=\d+ x=(\d+) y=(\d+) visible=1')


class Origin(BaseHTTPRequestHandler):
    protocol_version = 'HTTP/1.1'

    def log_message(self, *_):
        pass

    def do_GET(self):
        self.server.hits[self.path] += 1
        if self.path not in RESPONSES:
            self.send_error(404)
            return
        mime, data = RESPONSES[self.path]
        self.send_response(200)
        self.send_header('Content-Type', mime)
        self.send_header('Content-Length', str(len(data)))
        if self.path == '/page' and self.server.neutral_csp:
            self.send_header('Content-Security-Policy', "frame-ancestors 'none'; script-src 'none'")
        self.end_headers()
        self.wfile.write(data)


def check(exe, guest, neutral_csp):
    bind, device = ('192.168.64.1', 'win98-vm') if guest else ('127.0.0.1', 'desktop')
    with ExitStack() as stack:
        stage = Path(stack.enter_context(tempfile.TemporaryDirectory(prefix='tb-desktop-media-')))
        home = ROOT / 'build/auto-debug-vm-acceptance' if guest else stage / 'jobs'
        site = stack.enter_context(ThreadingHTTPServer((bind, 0), Origin))
        coord = stack.enter_context(Coordinator((bind, 8089 if guest else 0), home))
        site.hits, site.neutral_csp = Counter(), neutral_csp
        for service in (site, coord):
            Thread(target=service.serve_forever, daemon=True).start()
            stack.callback(service.shutdown)
        script = stage / 'media.tbs'
        commands = SCRIPT.format(origin=f'http://{bind}:{site.server_port}')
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
            deadline = time.monotonic() + 85
            while not (result / 'AGENT.LOG').is_file():
                if time.monotonic() >= deadline:
                    raise TimeoutError(job)
                if agent is not None and agent.poll() is not None:
                    raise RuntimeError(f'Desktop agent exited {agent.returncode}')
                time.sleep(.15)
            if not guest:
                archive = ROOT / 'build/desktop-media-acceptance' / job.name
                shutil.copytree(result, archive)
                print(archive)
            log = (result / 'DEBUG.LOG').read_text(encoding='ascii', errors='replace')
            print(log, end='')
            state = (result / 'RESULT.TXT').read_text().splitlines()
            assert state == ['status=ok', f'line={len(commands.splitlines())}', 'screenshots=2'], state
            assert (result / 'AGENT.LOG').read_text().splitlines() == ['state=exited', 'exit=0']
            expected = Counter(dict.fromkeys(('/page', '/wide-light.css', '/pointers.css', '/next'), 1))
            assert site.hits == expected, site.hits
            positions = PROBE.findall(log)
            assert len(positions) == 4 and positions[:2] == positions[2:], positions
            left, right = positions[:2]
            assert left[2] == right[2] and int(right[1])-int(left[1]) == 321, positions
            timing = re.findall(r'resource CSS ([^:]+): OK \(\d+ bytes\) wait=(\d+)/(\d+)/(\d+) ms', log)
            assert [m[0] for m in timing] == ['wide-light.css', 'pointers.css'], timing
            assert int(timing[1][2]) <= 8000, timing
            frames = []
            for name in ('first', 'restored'):
                shot, = result.glob(f'*-{name}.bmp')
                with Image.open(shot) as im:
                    frame = im.convert('RGB').crop((24, 100, 1000, 718))
                # The painted block is independent of text and coordinates.
                colors = frame.getcolors(frame.width * frame.height)
                assert any(rgb == (25, 83, 125) and count >= 1000 for count, rgb in colors)
                frames.append(frame)
            assert ImageChops.difference(*frames).getbbox() is None
            print('PASS: matching sheets only, light desktop @media, two lanes and identical Back pixels')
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
    parser.add_argument('--neutral-csp', action='store_true')
    args = parser.parse_args()
    check(args.exe, args.guest, args.neutral_csp)
