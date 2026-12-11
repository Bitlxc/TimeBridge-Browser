"""Run native details interaction and resource assertions on desktop or Win98."""
import argparse
from collections import Counter
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import io
from hashlib import sha256
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
from threading import Thread
import time

from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools/auto_debug'))
from server import Coordinator, Handler, PUBLISHER, atomic_text, queue, register

PAGE = '''<!doctype html><meta charset=utf-8><link rel=stylesheet href=/reader.css>
<h1>Disclosure test fixture</h1>
<details><summary>Keyboard control</summary><p>Keyboard content</p></details>
<details open=false><summary>Open by attribute</summary><p>Already visible</p></details>
<details><summary>Picture control</summary><p>Image paragraph revealed</p>
<img src=/{image}.png alt="Image placeholder" width=75 height=45>
<p><a href=/next>Follow inner article</a></p></details><p>Following text</p>'''
STYLE = '''<!doctype html><link rel=stylesheet href=/state.css><h1>Author style state</h1>
<details id=first data-keep=yes><summary>Style control</summary><p class=opened>Open descendant</p></details>
<p class=sibling>Open sibling</p><p class=opaque>Other attributes survived</p>
<details id=second OPEN=false open=ignored><summary>Authored control</summary><p>Boolean remains valid</p></details>
<p class=value>Original attribute value</p><p class=empty>Canonical empty value</p>
<p><a href=/next>Leave styled page</a></p>'''
STATE_CSS = b'''.opened,.sibling,.opaque,.value,.empty{display:none}
#first[open] > .opened{display:block}
#first[open][data-keep=yes] + .sibling{display:block}
#first[data-keep=yes] ~ .opaque{display:block}
#second[open=false] + .value{display:block}
#second[open=""] ~ .empty{display:block}
'''
GROUP = '''<!doctype html><style>.proof{display:none}details[open]+.proof{display:block}</style>
<h1>Named sections fixture</h1>
<div><details name=menu open><summary>First section</summary><p>First body</p></details><p class=proof>First CSS marker</p></div>
<div><details name=men&amp;u open><summary>Entity control</summary><p>Entity group body</p></details></div>
<div><details name=me&#110;u open=false><summary>Second section</summary><p>Second body</p></details><p class=proof>Second CSS marker</p></div>
<details name=Menu open><summary>Case control</summary><p>Case-sensitive body</p></details>
<details name="" open><summary>Unrelated control</summary><p>Ungrouped body</p></details>
<p><a href=/next>Leave named sections</a></p>'''
GROUP_SCRIPT = '''TBDEBUG 1
ON_FAILURE_SHOT group-failure
OPEN {base}/group
WAIT COMPLETE 15000
ASSERT_VISIBLE "First body"
ASSERT_VISIBLE "First CSS marker"
ASSERT_ABSENT "Second body"
ASSERT_ABSENT "Second CSS marker"
ASSERT_VISIBLE "Entity group body"
ASSERT_VISIBLE "Case-sensitive body"
ASSERT_VISIBLE "Ungrouped body"
CLICK_TEXT "Second section"
WAIT COMPLETE 15000
ASSERT_ABSENT "First body"
ASSERT_ABSENT "First CSS marker"
ASSERT_VISIBLE "Second body"
ASSERT_VISIBLE "Second CSS marker"
ASSERT_VISIBLE "Entity group body"
ASSERT_VISIBLE "Case-sensitive body"
ASSERT_VISIBLE "Ungrouped body"
SHOT group-opened
CLICK_TEXT "Leave named sections"
WAIT COMPLETE 15000
ASSERT_VISIBLE "Independent destination"
BACK
WAIT COMPLETE 15000
ASSERT_VISIBLE "Second body"
ASSERT_ABSENT "First body"
SHOT group-back
CLICK_TEXT "Second section"
WAIT COMPLETE 15000
ASSERT_ABSENT "Second body"
ASSERT_ABSENT "First body"
JUMP "First section"
CLICK_TEXT "First section"
WAIT COMPLETE 15000
ASSERT_VISIBLE "First body"
ASSERT_VISIBLE "First CSS marker"
ASSERT_ABSENT "Second body"
EXIT
'''
SCRIPT = '''TBDEBUG 1
ON_FAILURE_SHOT failure
OPEN {base}/initial
WAIT COMPLETE 15000
ASSERT_VISIBLE "Already visible"
ASSERT_ABSENT "Keyboard content"
ASSERT_ABSENT "Image paragraph revealed"
OPEN {base}/interactive
WAIT COMPLETE 15000
ASSERT_VISIBLE "Keyboard control"
ASSERT_ABSENT "Keyboard content"
DRAG_READER 37 82 143 82
WAIT COMPLETE 15000
ASSERT_ABSENT "Keyboard content"
READER_KEY TAB
SHOT key-focus
READER_KEY ENTER
WAIT COMPLETE 15000
ASSERT_VISIBLE "Keyboard content"
READER_KEY SPACE
WAIT COMPLETE 15000
ASSERT_ABSENT "Keyboard content"
CLICK_TEXT "Picture control"
WAIT COMPLETE 15000
ASSERT_VISIBLE "Image paragraph revealed"
SHOT opened
CLICK_TEXT "Follow inner article"
WAIT COMPLETE 15000
ASSERT_VISIBLE "Independent destination"
BACK
WAIT COMPLETE 15000
ASSERT_VISIBLE "Image paragraph revealed"
SHOT returned
OPEN {base}/no-store
WAIT COMPLETE 15000
ASSERT_VISIBLE "Non-retained prose"
ASSERT_ABSENT "[+] Non-retained"
OPEN {base}/style
WAIT COMPLETE 15000
ASSERT_ABSENT "Open descendant"
ASSERT_ABSENT "Open sibling"
ASSERT_VISIBLE "Other attributes survived"
ASSERT_VISIBLE "Original attribute value"
ASSERT_ABSENT "Canonical empty value"
CLICK_TEXT "Style control"
WAIT COMPLETE 15000
ASSERT_VISIBLE "Open descendant"
ASSERT_VISIBLE "Open sibling"
CLICK_TEXT "Style control"
WAIT COMPLETE 15000
ASSERT_ABSENT "Open descendant"
ASSERT_ABSENT "Open sibling"
CLICK_TEXT "Authored control"
WAIT COMPLETE 15000
ASSERT_ABSENT "Original attribute value"
ASSERT_ABSENT "Canonical empty value"
ASSERT_ABSENT "Boolean remains valid"
CLICK_TEXT "Authored control"
WAIT COMPLETE 15000
ASSERT_VISIBLE "Boolean remains valid"
ASSERT_VISIBLE "Canonical empty value"
ASSERT_ABSENT "Original attribute value"
SHOT style-before-back
CLICK_TEXT "Leave styled page"
WAIT COMPLETE 15000
ASSERT_VISIBLE "Independent destination"
BACK
WAIT COMPLETE 15000
ASSERT_VISIBLE "Canonical empty value"
ASSERT_ABSENT "Original attribute value"
SHOT style-after-back
EXIT
'''


class Site(BaseHTTPRequestHandler):
    def do_GET(self):
        self.server.hits[self.path] += 1
        mime = 'text/html; charset=utf-8'
        if self.path in ('/initial', '/interactive'):
            body = PAGE.format(image=self.path[1:]).encode('ascii')
        elif self.path == '/chrome' and self.server.replay is not None:
            body = self.server.replay
        elif self.path == '/group':
            body = self.server.group.encode('ascii')
        elif self.path == '/style':
            body = STYLE.encode('ascii')
        elif self.path == '/state.css':
            mime, body = 'text/css', STATE_CSS
        elif self.path == '/reader.css':
            mime, body = 'text/css', b'h1{font-size:28px} summary{color:#23547c} p{font-size:18px}'
        elif self.path == '/next':
            body = b'<h1>Independent destination</h1>'
        elif self.path == '/no-store':
            body = b'<details><summary>Non-retained</summary><p>Non-retained prose</p></details>'
        elif self.path in ('/initial.png', '/interactive.png'):
            mime = 'image/png'
            with io.BytesIO() as out:
                Image.new('RGB', (75, 45), (21, 167, 136)).save(out, format='PNG')
                body = out.getvalue()
        else:
            self.send_error(404)
            return
        self.send_response(200)
        if self.path == '/no-store':
            self.send_header('Cache-Control', 'no-store')
        self.send_header('Content-Type', mime)
        self.send_header('Content-Length', str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def log_message(self, *_):
        pass


def run(exe, guest, groups=False, replay=None, open_pseudo=False):
    bind = '192.168.64.1' if guest else '127.0.0.1'
    with tempfile.TemporaryDirectory(prefix='tb-native-details-') as directory:
        tmp = Path(directory)
        home = ROOT / 'build/auto-debug-vm-acceptance' if guest else tmp / 'host'
        with ThreadingHTTPServer((bind, 0), Site) as site, Coordinator((bind, 8089 if guest else 0), home) as coordinator:
            site.hits = Counter()
            site.group = GROUP.replace('details[open]', 'details:open') if open_pseudo else GROUP
            site.replay = replay.read_bytes() if replay else None
            if replay:
                print(f'Saved public response, no live HTTPS: {len(site.replay)} B SHA-256 {sha256(site.replay).hexdigest()}', flush=True)
            for service in (site, coordinator):
                Thread(target=service.serve_forever, daemon=True).start()
            process = job = None
            try:
                device = 'win98-vm' if guest else 'desktop'
                scenario = tmp / 'native-details.tbs'
                base = f'http://{bind}:{site.server_port}'
                if replay:
                    script = (ROOT / 'tests/auto-debug/chrome-named-details-origin.tbs').read_text(encoding='ascii')
                    script = script.replace('https://cdpn.io/pen/debug/BaMbKyM', base + '/chrome')
                else:
                    script = (GROUP_SCRIPT if groups else SCRIPT).format(base=base)
                scenario.write_text(script, encoding='ascii')
                if not guest:
                    runner = tmp / 'runner'
                    runner.mkdir()
                    shutil.copyfile(ROOT / 'build/tbagent.exe', runner / 'tbagent.exe')
                    register(home, device, bind, coordinator.server_port, runner / 'AGENT.INI')
                    with (runner / 'AGENT.INI').open('a', encoding='ascii') as ini:
                        ini.write('Once=1\n')
                job = Handler.find_job(home / device, queue(home, device, exe.resolve(), scenario, PUBLISHER, 8))
                if not guest:
                    process = subprocess.Popen([str(runner / 'tbagent.exe')], cwd=runner)
                else:
                    print(job, flush=True)
                result = job / 'result'
                deadline = time.monotonic() + 95
                while not (result / 'AGENT.LOG').is_file():
                    if time.monotonic() >= deadline:
                        raise TimeoutError(job)
                    if process is not None and process.poll() is not None:
                        raise RuntimeError(f'Desktop runner exited {process.returncode}')
                    time.sleep(.15)
                if not guest:
                    saved = ROOT / 'build/native-details-desktop' / f'{time.time_ns()}'
                    shutil.copytree(result, saved)
                    print(saved)
                print((result / 'DEBUG.LOG').read_text(errors='replace'), end='')
                report = (result / 'RESULT.TXT').read_text().splitlines()
                assert report == ['status=ok', f'line={len(script.splitlines())}', f'screenshots={2 if groups or replay else 5}'], report
                assert (result / 'AGENT.LOG').read_text().splitlines() == ['state=exited', 'exit=0']
                if replay:
                    assert site.hits == Counter({'/chrome': 1}), site.hits
                    pixels = []
                    for label in ('switched', 'returned'):
                        path, = result.glob(f'*-{label}.bmp')
                        with Image.open(path) as frame:
                            pixels.append(frame.convert('RGB').crop((24, 100, 1000, 718)).tobytes())
                    assert pixels[0] == pixels[1], 'Back changed the replayed demo'
                    print('PASS saved Chrome demo: native exclusive switch and Back, no JavaScript polyfill needed')
                    return
                if groups:
                    assert site.hits == Counter({'/group': 1, '/next': 1}), site.hits
                    pixels = []
                    for label in ('group-opened', 'group-back'):
                        path, = result.glob(f'*-{label}.bmp')
                        with Image.open(path) as frame:
                            pixels.append(frame.convert('RGB').crop((24, 100, 1000, 718)).tobytes())
                    assert pixels[0] == pixels[1], 'Back changed the named disclosure state'
                    print('PASS named disclosure initial order, switch, CSS, independent groups and Back', dict(site.hits))
                    return
                expected = Counter({'/reader.css': 2, '/initial': 1, '/interactive': 1, '/interactive.png': 1, '/next': 2, '/no-store': 1, '/style': 1, '/state.css': 1})
                assert site.hits == expected, (site.hits, expected)
                frames = []
                for label in ('opened', 'returned'):
                    path, = result.glob(f'*-{label}.bmp')
                    with Image.open(path) as shot:
                        frame = shot.convert('RGB').crop((24, 100, 1000, 718))
                        assert list(frame.getdata()).count((21, 167, 136)) == 75 * 45, path
                        frames.append(frame.tobytes())
                assert frames[0] == frames[1], 'Back changed the expanded reading frame'
                styled = []
                for label in ('style-before-back', 'style-after-back'):
                    path, = result.glob(f'*-{label}.bmp')
                    with Image.open(path) as shot:
                        styled.append(shot.convert('RGB').crop((24, 100, 1000, 718)).tobytes())
                assert styled[0] == styled[1], 'Back changed the CSS disclosure state'
                print('PASS click/keyboard, focus restoration, hidden resources, and identical expanded Back pixels', dict(site.hits))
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
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('exe', type=Path)
    parser.add_argument('--guest', action='store_true')
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument('--groups', action='store_true')
    mode.add_argument('--open-pseudo', action='store_true')
    mode.add_argument('--replay-chrome', type=Path, metavar='SAVED_HTML')
    options = parser.parse_args()
    run(options.exe, options.guest, options.groups or options.open_pseudo,
        options.replay_chrome, options.open_pseudo)
