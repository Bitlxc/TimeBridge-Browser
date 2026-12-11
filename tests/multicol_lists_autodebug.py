"""Win98/desktop real-reader coverage for CSS multi-column lists and fallback."""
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

FIXTURE = ROOT / 'tests/fixtures/multicol-reference-list.html'
MARKERS = ('Wide alpha entry', 'Wide beta entry', 'Wide gamma entry', 'Wide delta entry',
           'Narrow first entry', 'Narrow second entry', 'After the first list')
SCRIPT = '''TBDEBUG 1
ON_FAILURE_SHOT unavailable
OPEN {base}/list
WAIT COMPLETE 15000
LOG list-ready
''' + ''.join(f'ASSERT_VISIBLE "{marker}"\n' for marker in MARKERS) + '''{selection}SHOT before
CLICK_TEXT "Wide gamma entry"
WAIT COMPLETE 10000
ASSERT_VISIBLE "Opened the right-column link"
BACK
WAIT COMPLETE 10000
ASSERT_VISIBLE "Wide gamma entry"
SHOT returned
EXIT
'''


ADVANCED = ROOT / 'tests/fixtures/multicol-advanced-list.html'
ADVANCED_MARKERS = ('Three one', 'Three two', 'Three three',
                    'Three four', 'Three five', 'After three tracks',
                    'Pad one', 'Pad two', 'Pad three',
                    'Long first entry', 'Long second entry', 'Long third entry',
                    'Nested first entry', 'Child of first entry', 'Nested second entry', 'Nested third entry',
                    'Fragmented first entry', 'Fragmented second entry', 'Fragmented third entry')


def advanced_geometry(points):
    a, b, c, d, e, after, first, second, third, *fallbacks = points
    assert (a[0], a[0]+178, a[0]+356) == (b[0], c[0], e[0]), points
    assert a[1] == c[1] == e[1] < b[1] == d[1] < after[1] < first[1], points
    assert d[0] == c[0], points
    assert (first[0], second[0], third[0]) == (a[0]+12, c[0]+12, e[0]+12), points
    assert first[1] == second[1] == third[1], points
    for start, count in ((0, 3), (3, 4), (7, 3)):
        group = fallbacks[start:start+count]
        assert len(set(x for i, (x, _) in enumerate(group) if count != 4 or i != 1)) == 1, group
        assert all(p[1] < q[1] for p, q in zip(group, group[1:])), group


LONG_MARKERS = ('API item 001', 'API item 154')


def long_list():
    rows = []
    for i in range(1, 307):
        # The last third alone exceeds one 4 KiB conversion buffer. Narrow
        # Latin glyphs keep every source line within the 250-pixel track.
        label = ('i' * 42 + ' 目录') if i > 204 else f'API item {i:03} cache 目录'
        rows.append('<li>' + (f'<a href="/exit">{label}</a>' if i == 154 else label) + '</li>')
    return ('<!doctype html><meta charset="utf-8"><h1>Long list planner</h1>'
            '<ul style="width:520px;columns:2;column-gap:20px;font-size:16px">'
            + ''.join(rows) + '</ul><p>After the catalogue</p>').encode('utf-8')


def run(exe, guest, baseline, advanced=False, long=False):
    bind, device = ('192.168.64.1', 'win98-vm') if guest else ('127.0.0.1', 'desktop')
    with ExitStack() as stack:
        stage = Path(stack.enter_context(tempfile.TemporaryDirectory(prefix='tb-multicol-')))
        home = ROOT / 'build/auto-debug-vm-acceptance' if guest else stage / 'jobs'
        site = stack.enter_context(ThreadingHTTPServer((bind, 0), Origin))
        coord = stack.enter_context(Coordinator((bind, 8089 if guest else 0), home))
        site.hits = Counter()
        site.pages = {'/list': FIXTURE.read_bytes().replace(b'href="#gamma"', b'href="/exit"'),
                      '/exit': b'<h1>Opened the right-column link</h1>'}
        if advanced:
            site.pages = {'/advanced': ADVANCED.read_bytes()}
        if long:
            site.pages = {'/long-list': long_list(), '/exit': site.pages['/exit']}
        for service in (site, coord):
            Thread(target=service.serve_forever, daemon=True).start()
            stack.callback(service.shutdown)
        script = stage / 'list.tbs'
        selection = '' if baseline else ('CLICK_READER 260 100\nASSERT_VISIBLE "Wide gamma entry"\n'
                                          'DRAG_READER 11 124 460 100\nASSERT_SELECTED "Wide beta entry"\n'
                                          'ASSERT_SELECTED "Wide gamma entry"\nCLICK_READER 260 100\n')
        base = f'http://{bind}:{site.server_port}'
        if advanced:
            commands = f'TBDEBUG 1\nON_FAILURE_SHOT unavailable\nOPEN {base}/advanced\nWAIT COMPLETE 15000\n'
            commands += ''.join(f'ASSERT_VISIBLE "{marker}"\n' for marker in ADVANCED_MARKERS)
            commands += 'SHOT advanced\nEXIT\n'
        elif long:
            seek = 'JUMP "API item 154"\n' if baseline else ''
            commands = f'''TBDEBUG 1
ON_FAILURE_SHOT unavailable
OPEN {base}/long-list
WAIT COMPLETE 15000
JUMP "API item 001"
ASSERT_VISIBLE "API item 001"
{seek}ASSERT_VISIBLE "API item 154"
SHOT before
CLICK_TEXT "API item 154"
WAIT COMPLETE 10000
ASSERT_VISIBLE "Opened the right-column link"
BACK
WAIT COMPLETE 10000
ASSERT_VISIBLE "API item 154"
SHOT returned
EXIT
'''
        else:
            commands = SCRIPT.format(base=base, selection=selection)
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
                archive = ROOT / 'build/multicol-acceptance' / job.name
                shutil.copytree(result, archive)
                print(archive)
            log = (result / 'DEBUG.LOG').read_text(encoding='ascii', errors='replace')
            print(log, end='')
            state = (result / 'RESULT.TXT').read_text().splitlines()
            print(f'GETs: {site.hits}', flush=True)
            assert state == ['status=ok', f'line={len(commands.splitlines())}',
                             f'screenshots={1 if advanced else 2}'], state
            assert (result / 'AGENT.LOG').read_text().splitlines() == ['state=exited', 'exit=0']
            coords = []
            markers = ADVANCED_MARKERS if advanced else LONG_MARKERS if long else MARKERS
            for marker in markers:
                matches = re.findall(rf'layout-probe {marker} rows=\d+ pending=0 top=\d+ line=\d+ x=(\d+) y=(\d+) visible=1', log)
                assert matches and len(set(matches)) == 1, (marker, matches)
                coords.append(tuple(map(int, matches[0])))
            if advanced:
                assert site.hits == Counter({'/advanced': 1}), site.hits
                advanced_geometry(coords)
                print('PASS: balanced odd count, default gap, padding, and linear fallback')
                return
            if long:
                left, right = coords
                assert right[0] == left[0] + (0 if baseline else 270), coords
                if not baseline:
                    assert left[1] == right[1], coords
                assert len(re.findall(r'layout-probe API item .* rows=312 ', log)) >= 2, log
                assert site.hits == Counter({'/long-list': 1, '/exit': 1}), site.hits
            else:
                a, b, c, d, first, second, after = coords
                if baseline:
                    assert a[0] == b[0] == c[0] == d[0] and a[1] < b[1] < c[1] < d[1], coords
                else:
                    assert a[0] == b[0] and a[1] < b[1] and c[0] == d[0] == a[0]+270, coords
                    assert (c[1], d[1]) == (a[1], b[1]), coords
                assert first[0] == second[0] and first[1] < second[1] and d[1] < after[1] < first[1]
                assert site.hits == Counter({'/list': 1, '/exit': 1}), site.hits
            frames = []
            for name in ('before', 'returned'):
                shot, = result.glob(f'*-{name}.bmp')
                with Image.open(shot) as im:
                    frames.append(im.convert('RGB').crop((24, 100, 980, 690)))
            assert ImageChops.difference(*frames).getbbox() is None
            print('PASS: 306-item geometry, visible link and Back pixels' if long else
                  'PASS: controlled list geometry, visible link, negative cases and Back pixels')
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
    parser.add_argument('--baseline', action='store_true')
    mode.add_argument('--long-list', action='store_true')
    mode.add_argument('--advanced', action='store_true')
    args = parser.parse_args()
    run(args.exe, args.guest, args.baseline, args.advanced, args.long_list)
