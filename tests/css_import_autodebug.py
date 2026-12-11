"""Local CSS import graph: exact GETs, cascade, quotas, and native replay pixels."""
import argparse
from collections import Counter
from contextlib import ExitStack
import gzip
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
from threading import Event, Thread
import time

from PIL import Image, ImageChops

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools/auto_debug'))
from server import Coordinator, Handler, PUBLISHER, atomic_text, queue, register

MAIN = b"""@charset "UTF-8";
@layer base, accents;
@IMPORT 'base/./display.css#ignored';
@import url( base/palette.css ) screen and (prefers-color-scheme: light);
@import url("dark.css") (prefers-color-scheme: dark);
@import "unsupported-layer.css" layer(accents), screen;
@import "unsupported-supports.css" supports(display:grid), screen;
@import "cross.css";
@import "{foreign}";
@import "redirect.css";
@import "too-big.css";
.kept{display:block}
@media screen{@import "nested-illegal.css";}
@import "late-illegal.css";
"""
DISPLAY = b"""@import url("../main.css#cycle");
@import "../nest/box.css?version=1";
.kept{display:none}.repeated{display:block}.from-parent{display:none}
@layer base{.frame{display:block}}
"""
PALETTE = b"""@import '../nest/./box.css?version=1#repeat';
@layer accents{.frame{display:grid}}
"""
BOX = b""".from-import,.repeated,.after-art{display:none}
.frame{width:501px;margin:auto;grid-template-columns:304px 180px;gap:17px;background:#19537d}
.frame p{color:white}
.proof{display:none}details[open]+.proof{display:block}
"""
PAGE = b"""<!doctype html><meta charset=utf-8><title>Import notebook</title>
<link rel=stylesheet href=/s/main.css><link rel=stylesheet href=/s/after.css>
<style>@import "inline-skipped.css";</style>
<h1>Import notebook</h1><div class=frame><main><p>Origin journal</p></main><aside><p>Imported sidebar</p></aside></div>
<p class=kept>Parent cascade preserved</p><p class=after-art>Next sheet wins</p>
<p class=from-import>Import missing</p><p class=from-parent>Parent sheet missing</p>
<p class=repeated>Repeated reference was dropped</p>
<p class=limit>Oversized import ignored</p>
<div><details><summary>Open imported controls</summary><p>Expanded import content</p></details>
<p class=proof>Imported disclosure style</p></div><p><a href=/next>Leave import notebook</a></p>
"""
CASES = {path: ('text/css', data) for path, data in {
    '/s/main.css': MAIN, '/s/base/display.css': DISPLAY, '/s/base/palette.css': PALETTE,
    '/s/nest/box.css?version=1': BOX, '/s/after.css': b'.after-art{display:block}',
    '/s/cross.css': b'@import "{foreign}";',
    '/s/redirect.css': b'', '/s/too-big.css': b'.limit{display:none}',
    '/stall/root.css': b'@import "slow.css";', '/stall/slow.css': b'.partial{display:none}/*',
    '/stall/tail.css': b'.tail{display:none}',
    '/edge/main.css': b'@import "cached.css";' * 32 + b'@import "no-edge.css";',
    '/edge/cached.css': b'.allowed{display:none}', '/edge/finish.css': b'.tail{display:none}',
    '/slot/main.css': b''.join(f'@import "{i}.css";'.encode() for i in range(1, 25)),
    **{f'/slot/{i}.css': b'.allowed{display:none}' for i in range(1, 25)},
    **{f'/deep/{i}.css': f'@import "{i+1}.css";'.encode() + (b'.allowed{display:none}' if i == 4 else b'') for i in range(5)},
}.items()}
CASES['/page'] = 'text/html', PAGE
CASES['/blocked'] = 'text/html', b'<link rel=stylesheet href=/s/main.css><p>Policy blocks the import graph</p>'
CASES['/next'] = 'text/html', b'<h1>Another notebook entry</h1>'
CASES['/stall'] = 'text/html', (b'<link rel=stylesheet href=/stall/root.css>'
                           b'<link rel=stylesheet href=/stall/tail.css>'
                           b'<p class=partial>Uncommitted import ignored</p><p class=tail>Time reserve was lost</p>')
for mode, root, tail in (('deep', '/deep/0.css', ''), ('edge', '/edge/main.css', '/edge/finish.css'),
                         ('slot', '/slot/main.css', '/slot/no-slot.css')):
    links = f'<link rel=stylesheet href="{root}">' + (f'<link rel=stylesheet href="{tail}">' if tail else '')
    CASES[f'/{mode}'] = 'text/html', (links + f'<p>{mode} graph</p><p class=allowed>Quota style missing</p>'
                                           '<p class=tail>Tail sheet missing</p>').encode()

SCRIPT = """TBDEBUG 1
ON_FAILURE_SHOT unavailable
OPEN {base}/page
WAIT FIRST_PAINT 18000
LOG import-first-paint
WAIT COMPLETE 16000
ASSERT_VISIBLE "Parent cascade preserved"
ASSERT_VISIBLE "Next sheet wins"
ASSERT_VISIBLE "Oversized import ignored"
ASSERT_ABSENT "Parent sheet missing"
ASSERT_ABSENT "Import missing"
ASSERT_ABSENT "Repeated reference was dropped"
ASSERT_ABSENT "Imported disclosure style"
CLICK_TEXT "Open imported controls"
WAIT COMPLETE 12000
ASSERT_VISIBLE "Imported disclosure style"
ASSERT_VISIBLE "Expanded import content"
ASSERT_VISIBLE "Origin journal"
ASSERT_VISIBLE "Imported sidebar"
SHOT opened
CLICK_TEXT "Leave import notebook"
WAIT COMPLETE 12000
ASSERT_VISIBLE "Another notebook entry"
BACK
WAIT COMPLETE 12000
ASSERT_VISIBLE "Imported disclosure style"
ASSERT_VISIBLE "Origin journal"
ASSERT_VISIBLE "Imported sidebar"
SHOT restored
OPEN {base}/deep
WAIT COMPLETE 15000
ASSERT_VISIBLE "deep graph"
ASSERT_ABSENT "Quota style missing"
OPEN {base}/edge
WAIT COMPLETE 15000
ASSERT_VISIBLE "edge graph"
ASSERT_ABSENT "Tail sheet missing"
ASSERT_ABSENT "Quota style missing"
OPEN {base}/slot
WAIT COMPLETE 15000
ASSERT_VISIBLE "slot graph"
ASSERT_ABSENT "Quota style missing"
ASSERT_VISIBLE "Tail sheet missing"
OPEN {base}/stall
WAIT COMPLETE 15000
LOG import-stall
ASSERT_VISIBLE "Uncommitted import ignored"
ASSERT_ABSENT "Time reserve was lost"
OPEN {base}/blocked
WAIT COMPLETE 15000
ASSERT_VISIBLE "Policy blocks the import graph"
EXIT
"""


class Origin(BaseHTTPRequestHandler):
    protocol_version = 'HTTP/1.1'

    def log_message(self, *_):
        pass

    def do_GET(self):
        site = self.server
        site.hits[self.path] += 1
        if self.path not in CASES:
            self.send_error(404)
            return
        mime, data = CASES[self.path]
        self.send_response(302 if self.path == '/s/redirect.css' else 200)
        self.send_header('Content-Type', mime)
        length = len(data)
        if self.path in ('/s/main.css', '/s/cross.css'):
            data = data.replace(b'{foreign}', site.foreign.encode('ascii'))
            length = len(data)
        if self.path == '/s/nest/box.css?version=1':
            data = gzip.compress(data, mtime=0)
            self.send_header('Content-Encoding', 'gzip')
            length = len(data)
        if self.path == '/s/too-big.css':
            self.send_header('Connection', 'close')
            self.close_connection = True
            length = 768 * 1024 + 1
        if self.path == '/stall/slow.css':
            self.send_header('Connection', 'close')
            self.close_connection = True
            length = 512
        if self.path == '/s/redirect.css':
            self.send_header('Location', '/redirect-target.css')
        if self.path == '/blocked':
            self.send_header('Content-Security-Policy', "style-src 'none'")
        self.send_header('Content-Length', str(length))
        self.end_headers()
        self.wfile.write(data)
        if self.path == '/stall/slow.css':
            for _ in range(12):
                if site.stop.wait(.8):
                    return
                try:
                    self.wfile.write(b'12345678')
                except (BrokenPipeError, ConnectionResetError, ConnectionAbortedError):
                    return


def run(exe, guest):
    bind, device = ('192.168.64.1', 'win98-vm') if guest else ('127.0.0.1', 'desktop')
    with ExitStack() as stack:
        stage = Path(stack.enter_context(tempfile.TemporaryDirectory(prefix='tb-css-import-')))
        home = ROOT / 'build/auto-debug-vm-acceptance' if guest else stage / 'jobs'
        site = stack.enter_context(ThreadingHTTPServer((bind, 0), Origin))
        foreign = stack.enter_context(ThreadingHTTPServer((bind, 0), Origin))
        coord = stack.enter_context(Coordinator((bind, 8089 if guest else 0), home))
        site.hits, foreign.hits = Counter(), Counter()
        site.stop = Event()
        foreign.stop = site.stop
        site.foreign = f'http://{bind}:{foreign.server_port}/different-port.css'
        for service in (site, foreign, coord):
            Thread(target=service.serve_forever, daemon=True).start()
            stack.callback(service.shutdown)
        stack.callback(site.stop.set)
        script = stage / 'import.tbs'
        commands = SCRIPT.format(base=f'http://{bind}:{site.server_port}')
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
            deadline = time.monotonic() + 100
            while not (result / 'AGENT.LOG').is_file():
                if time.monotonic() >= deadline:
                    raise TimeoutError(job)
                if agent is not None and agent.poll() is not None:
                    raise RuntimeError(f'Desktop agent exited {agent.returncode}')
                time.sleep(.15)
            if not guest:
                archive = ROOT / 'build/css-import-acceptance' / job.name
                shutil.copytree(result, archive)
                print(archive)
            log = (result / 'DEBUG.LOG').read_text(encoding='ascii', errors='replace')
            print(log, end='')
            state = (result / 'RESULT.TXT').read_text().splitlines()
            assert state == ['status=ok', f'line={len(commands.splitlines())}', 'screenshots=2'], state
            assert (result / 'AGENT.LOG').read_text().splitlines() == ['state=exited', 'exit=0']
            expected = Counter(path for path in CASES if path != '/slot/24.css')
            assert site.hits == expected and not foreign.hits, (site.hits, expected, foreign.hits)
            assert re.search(r'resource CSS too-big\.css: Response exceeds size limit', log), log
            assert 'resource CSS slow.css: stylesheet time slice exhausted' in log, log
            positions = re.findall(r'layout-probe (?:Origin journal|Imported sidebar) rows=\d+ pending=0 top=\d+ line=\d+ x=(\d+) y=(\d+) visible=1', log)
            assert len(positions) == 4 and positions[:2] == positions[2:], positions
            assert positions[0][1] == positions[1][1] and int(positions[1][0])-int(positions[0][0]) == 321, positions
            frames = []
            for name in ('opened', 'restored'):
                shot, = result.glob(f'*-{name}.bmp')
                with Image.open(shot) as im:
                    frame = im.convert('RGB').crop((24, 100, 1000, 718))
                assert any(rgb == (25, 83, 125) and n >= 1000 for n, rgb in frame.getcolors(frame.width * frame.height))
                frames.append(frame)
            assert ImageChops.difference(*frames).getbbox() is None
            print('PASS: shared GET quota, ordered/deduplicated imports, bounds, policy and native replay pixels')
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
    args = parser.parse_args()
    run(args.exe, args.guest)
