"""Verify same-document HTML aliases by exact origin GETs, view coordinates and pixels."""
import argparse
from collections import Counter
from contextlib import ExitStack
from http.server import ThreadingHTTPServer
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
from threading import Thread
import time

from PIL import Image, ImageChops

from content_link_autodebug import ROOT, Origin, Coordinator, Handler, PUBLISHER, queue, register, atomic_text

PAGE = '/guide/current.html?mode=plain&lang=en'


class Site(Origin):
    def end_headers(self):
        self.send_header('Cache-Control', 'no-store')
        super().end_headers()


def fixture(host, other):
    return (f'''<meta charset=utf-8><h1>Alias reference index</h1>
<p><a href="current.html?mode=plain&amp;lang=en#inline">Relative chapter</a></p>
<p><a href="http://{host}/guide/current.html?mode=plain&amp;lang=en#old%20name">Absolute encoded chapter</a></p>
<p><a href="?mode=plain&amp;lang=en&num;entity">Entity hash chapter</a></p>
<p><a href="/guide/./discard/../current.html?mode=plain&amp;lang=en#caf&#233;">Literal dot chapter</a></p>
<p><a href="//{host}/guide/current.html?mode=plain&amp;lang=en#inline">Authority chapter</a></p>
<p><a href="?mode=loud#target">Different query</a> / <a href="?lang=en&amp;mode=plain#target">Different query order</a></p>
<p><a href="current.html#target">Dropped query</a> / <a href="current.html?#target">Empty query</a></p>
<p><a href="/guide//current.html?mode=plain&amp;lang=en#target">Double slash</a> / <a href="/guide/current.html/?mode=plain&amp;lang=en#target">Trailing slash</a></p>
<p><a href="/guide/%63urrent.html?mode=plain&amp;lang=en#target">Escape spelling</a> / <a href="http://{other}/guide/current.html?mode=plain&amp;lang=en#target">Different port</a></p>
<p><a href="/base">Document with base</a></p>
<p><a href="?mode=plain&amp;lang=en#reserveone">First reserve</a>
<a href="?mode=plain&amp;lang=en#reservetwo">Second reserve</a>
<a href="?mode=plain&amp;lang=en#reservefull">Last reserve</a></p>
<p><a href="?mode=plain&amp;lang=en#over">Over budget chapter</a></p>
''' + '<p>Padding ahead of the first anchor.</p>' * 41 +
        '<div id=inline>First inline bookmark</div><p><a href="#">Literal empty fragment</a></p>' +
        '<p>Padding between the anchors.</p>' * 38 +
        '<a name="old name"></a><p>Legacy named bookmark</p><p><a href="?mode=plain&amp;lang=en#TOP">Alias top fragment</a></p>' +
        '<p>Padding between the anchors.</p>' * 39 +
        '<span id=entity>Entity bookmark</span><p><a href="?mode=plain&amp;lang=en#">Alias empty fragment</a></p>' +
        '<p>Padding between the anchors.</p>' * 39 +
        '<div id="caf&#233;">Unicode bookmark</div>' + '<p>Padding after the final anchor.</p>' * 36 +
        '<span id=reserveone>Reserve one</span><span id=reservetwo>Reserve two</span>'
        '<span id=reservefull>Reserve full</span><p id=over>Fallback bookmark reached</p>').encode('utf-8')


def commands(base, baseline, aliases_only=False):
    start = f'''TBDEBUG 1
ON_FAILURE_SHOT failure
OPEN {base}{PAGE}
WAIT COMPLETE 15000
ASSERT_VISIBLE "Alias reference index"
SHOT before
CLICK_TEXT "Relative chapter"
'''
    if baseline:
        return start + '''WAIT COMPLETE 15000
ASSERT_VISIBLE "First inline bookmark"
BACK
WAIT COMPLETE 15000
ASSERT_VISIBLE "Alias reference index"
SHOT returned
EXIT
'''
    result = start + '''ASSERT_VISIBLE "First inline bookmark"
SHOT inline
CLICK_TEXT "Literal empty fragment"
ASSERT_VISIBLE "Alias reference index"
BACK
ASSERT_VISIBLE "First inline bookmark"
SHOT inline-back
BACK
ASSERT_VISIBLE "Alias reference index"
SHOT returned
'''
    for link, marker, top in [('Absolute encoded chapter', 'Legacy named bookmark', 'Alias top fragment'),
                              ('Entity hash chapter', 'Entity bookmark', 'Alias empty fragment'),
                              ('Literal dot chapter', 'Unicode bookmark', None),
                              ('Authority chapter', 'First inline bookmark', None)]:
        result += f'CLICK_TEXT "{link}"\nASSERT_VISIBLE "{marker}"\n'
        if top:
            result += f'CLICK_TEXT "{top}"\nASSERT_VISIBLE "Alias reference index"\nBACK\nASSERT_VISIBLE "{marker}"\n'
        result += 'BACK\nASSERT_VISIBLE "Alias reference index"\n'
    if aliases_only:
        return result + 'EXIT\n'
    for link in OTHERS:
        result += f'CLICK_TEXT "{link}"\nWAIT COMPLETE 10000\nASSERT_VISIBLE "Reached {link.lower()}"\nBACK\nWAIT COMPLETE 10000\nASSERT_VISIBLE "Alias reference index"\n'
    return result + '''JUMP "Over budget chapter"
CLICK_TEXT "Over budget chapter"
WAIT COMPLETE 15000
ASSERT_VISIBLE "Fallback bookmark reached"
BACK
WAIT COMPLETE 15000
ASSERT_VISIBLE "Over budget chapter"
JUMP "Document with base"
CLICK_TEXT "Document with base"
WAIT COMPLETE 10000
ASSERT_VISIBLE "Base reference index"
CLICK_TEXT "Explicit document address"
WAIT COMPLETE 10000
ASSERT_VISIBLE "Base destination bookmark"
EXIT
'''


OTHERS = {
    'Different query': '/guide/current.html?mode=loud',
    'Different query order': '/guide/current.html?lang=en&mode=plain',
    'Dropped query': '/guide/current.html',
    'Empty query': '/guide/current.html?',
    'Double slash': '/guide//current.html?mode=plain&lang=en',
    'Trailing slash': '/guide/current.html/?mode=plain&lang=en',
    'Escape spelling': '/guide/%63urrent.html?mode=plain&lang=en',
    'Different port': PAGE,
}


def run(exe, guest, baseline, aliases_only):
    bind, device = ('192.168.64.1', 'win98-vm') if guest else ('127.0.0.1', 'desktop')
    with ExitStack() as stack:
        stage = Path(stack.enter_context(tempfile.TemporaryDirectory(prefix='tb-alias-')))
        home = ROOT / 'build/auto-debug-vm-acceptance' if guest else stage / 'jobs'
        primary = stack.enter_context(ThreadingHTTPServer((bind, 0), Site))
        secondary = stack.enter_context(ThreadingHTTPServer((bind, 0), Site))
        coord = stack.enter_context(Coordinator((bind, 8089 if guest else 0), home))
        host, other = (f'{bind}:{s.server_port}' for s in (primary, secondary))
        primary.hits, secondary.hits = Counter(), Counter()
        primary.pages = {PAGE: fixture(host, other), '/base': (f'<base href="http://{host}/not-used/">'
                         f'<h1>Base reference index</h1><a href="http://{host}/base#target">Explicit document address</a>'
                         + '<p>Base offset padding.</p>' * 38 + '<h2 id=target>Base destination bookmark</h2>').encode()}
        for label, path in OTHERS.items():
            if label != 'Different port':
                primary.pages[path] = (f'<p>Distinct address entry</p><h2 id=target>Reached {label.lower()}</h2>').encode()
        secondary.pages = {PAGE: b'<h2 id=target>Reached different port</h2>'}
        for service in (primary, secondary, coord):
            Thread(target=service.serve_forever, daemon=True).start()
            stack.callback(service.shutdown)
        script = stage / 'aliases.tbs'
        source = commands(f'http://{host}', baseline, aliases_only)
        script.write_text(source, encoding='ascii')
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
            deadline = time.monotonic() + 90
            while not (result / 'AGENT.LOG').is_file():
                if time.monotonic() >= deadline:
                    raise TimeoutError(job)
                if agent is not None and agent.poll() is not None:
                    raise RuntimeError(f'Desktop agent exited {agent.returncode}')
                time.sleep(.15)
            if not guest:
                archive = ROOT / 'build/same-doc-acceptance' / job.name
                shutil.copytree(result, archive)
                print(archive)
            log = (result / 'DEBUG.LOG').read_text(encoding='ascii', errors='replace')
            print(log, end='')
            print(f'GETs: primary={primary.hits}, secondary={secondary.hits}', flush=True)
            state = (result / 'RESULT.TXT').read_text().splitlines()
            assert state == ['status=ok', f'line={len(source.splitlines())}', f'screenshots={2 if baseline else 4}'], state
            assert (result / 'AGENT.LOG').read_text().splitlines() == ['state=exited', 'exit=0']
            if baseline:
                assert primary.hits == Counter({PAGE: 3}) and not secondary.hits
            else:
                if aliases_only:
                    assert primary.hits == Counter({PAGE: 1}) and not secondary.hits
                else:
                    # Each Back from a distinct document reloads this no-store origin;
                    # Bound aliases use no GET. Beyond the cap, follow and Back each GET.
                    expected = Counter({PAGE: 3 + len(OTHERS), '/base': 2,
                                        **{path: 1 for path in OTHERS.values() if path != PAGE}})
                    assert primary.hits == expected and secondary.hits == Counter({PAGE: 1}), (primary.hits, secondary.hits, expected)
            def crop(name):
                shot, = result.glob(f'*-{name}.bmp')
                with Image.open(shot) as im:
                    return im.convert('RGB').crop((24, 100, 985, 700))
            assert ImageChops.difference(crop('before'), crop('returned')).getbbox() is None
            if not baseline:
                assert ImageChops.difference(crop('inline'), crop('inline-back')).getbbox() is None
                for marker in ('Alias reference index', 'First inline bookmark', 'Entity bookmark', 'Legacy named bookmark'):
                    positions = re.findall(rf'layout-probe {marker} rows=\d+ pending=0 (top=\d+ line=\d+ x=\d+ y=\d+) visible=1', log)
                    assert len(positions) >= 2 and len(set(positions)) == 1, (marker, positions)
            print('PASS: ' + ('old build re-fetches the same document' if baseline else
                  'bound aliases avoid GETs, distinct and over-budget URLs navigate, Back coordinates and pixels identical'))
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
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument('--baseline', action='store_true')
    mode.add_argument('--aliases-only', action='store_true')
    args = parser.parse_args()
    run(args.exe, args.guest, args.baseline, args.aliases_only)

