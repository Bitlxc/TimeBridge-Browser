"""Check hard-row ownership and table-local fallback in desktop or Win98."""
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

from content_link_autodebug import ROOT, Origin, Coordinator, Handler, PUBLISHER, atomic_text, queue, register


def page(extra):
    rows = ('<tr style="padding:var(--inset,16px)"><td></td><td><a href="/target">Short module</a></td>'
            '<td>Description alpha</td></tr>'
            '<tr><td></td><td>Longer module name</td><td>Description beta</td></tr>')
    tail = f'<tr><td></td><td>Additional entry</td><td>Table note</td></tr>' * extra
    if extra:
        # The row after the ordinary record quota has a meaningful span.
        tail += '<tr><td></td><td colspan="2">Unsupported span survives</td></tr>'
    after_budget = ('<table style="width:475px;font-size:17px;margin-left:21px">'
                    '<tr><td></td><td>Second table entry</td><td>Separate table note</td></tr></table>') if extra else ''
    return ('<!doctype html><meta charset="UTF-8"><h1>Table border probe</h1>'
            '<p>Independently styled top caption</p>'
            '<table style="width:490px;font-size:16px;margin-left:18px"><tbody>' + rows + tail + '</tbody></table>' + after_budget
            + '<p>Below all table rows</p><h2>Second heading</h2>' + '<p>Tail sample</p>' * 55).encode('ascii')


SCRIPT = '''TBDEBUG 1
ON_FAILURE_SHOT unavailable
OPEN {base}/short
WAIT COMPLETE 15000
LOG short
ASSERT_VISIBLE "Short module"
ASSERT_VISIBLE "Description alpha"
ASSERT_VISIBLE "Longer module name"
ASSERT_VISIBLE "Description beta"
SHOT before
CLICK_TEXT "Short module"
WAIT COMPLETE 10000
ASSERT_VISIBLE "Linked reference"
BACK
WAIT COMPLETE 10000
ASSERT_VISIBLE "Short module"
ASSERT_VISIBLE "Description alpha"
ASSERT_VISIBLE "Longer module name"
ASSERT_VISIBLE "Description beta"
SHOT returned
OPEN {base}/long
WAIT COMPLETE 20000
LOG long
ASSERT_VISIBLE "Short module"
ASSERT_VISIBLE "Description alpha"
ASSERT_VISIBLE "Longer module name"
ASSERT_VISIBLE "Description beta"
ASSERT_TEXT "Unsupported span survives"
JUMP "Second table entry"
ASSERT_VISIBLE "Second table entry"
ASSERT_VISIBLE "Separate table note"
JUMP "Below all table rows"
ASSERT_VISIBLE "Below all table rows"
ASSERT_VISIBLE "Second heading"
SHOT tail
EXIT
'''


def shared_page():
    html = '<h1>Shared table stops</h1><table style="width:360px;font-size:16px;margin-left:18px"><tbody>'
    html += ('<tr><td></td><td>Short key</td><td>Early description</td></tr>'
             '<tr><td></td><td>Longer example key</td><td>Second description</td></tr>')
    html += '<tr><td></td><td>Another key</td><td>Small note</td></tr>' * 366
    html += ('<tr><td><img src="/unexpected.png" alt="Hidden icon" style="display:none"></td>'
             '<td><a href="/target">Late entry link</a></td><td>Late description '
             'and a rather lengthy explanation for bounded word wrapping. '
             'The words keep going until the last identifiable phrase. '
             'Wrapped marker</td></tr><tr><td></td><td>Final key</td><td>Final description</td></tr>')
    return (html + '</tbody></table><p>Below all table rows</p>'
            + '<p>Tail sample</p>' * 45).encode('ascii')


SHARED = '''TBDEBUG 1
ON_FAILURE_SHOT unavailable
OPEN {base}/shared
WAIT COMPLETE 15000
ASSERT_VISIBLE "Short key"
ASSERT_VISIBLE "Early description"
ASSERT_VISIBLE "Longer example key"
ASSERT_VISIBLE "Second description"
JUMP "Late entry link"
ASSERT_VISIBLE "Late entry link"
ASSERT_VISIBLE "Late description"
ASSERT_VISIBLE "Wrapped marker"
ASSERT_VISIBLE "Final description"
ASSERT_ABSENT "Hidden icon"
SHOT before
CLICK_TEXT "Late entry link"
WAIT COMPLETE 10000
ASSERT_VISIBLE "Linked reference"
BACK
WAIT COMPLETE 10000
ASSERT_VISIBLE "Late entry link"
ASSERT_VISIBLE "Late description"
ASSERT_VISIBLE "Wrapped marker"
ASSERT_VISIBLE "Final description"
SHOT returned
DRAG_READER 42 6 350 202
ASSERT_SELECTED "Late entry link"
ASSERT_SELECTED "Wrapped marker"
JUMP "Below all table rows"
ASSERT_VISIBLE "Below all table rows"
SHOT tail
EXIT
'''


def shared_assess(log, result):
    rows = re.findall(r'layout-probe (.*?) rows=(\d+) pending=0 top=(\d+) line=(\d+) x=(\d+) y=(\d+) visible=1', log)
    assert 'rows=370 cols=3' in log and 'fit=1' in log, log
    assert 'native-fallback' not in log and 'flow-fallback' not in log, log
    assert len(rows) == 15, rows
    early, before, click, linked, back = rows[:4], rows[4:8], rows[8], rows[9], rows[10:14]
    assert before == back and click == before[0] and linked[0] == 'Linked reference', rows
    early_x, late_x, final_x = [int(r[4]) for r in [early[1], before[1], before[3]]]
    assert int(early[0][4]) == int(early[2][4]) and int(early[1][4]) == int(early[3][4]), early
    assert early_x == late_x == final_x > int(before[0][4]), rows
    assert before[0][3] == before[1][3] and int(before[1][3]) < int(before[2][3]) < int(before[3][3]), before
    assert int(before[1][4]) <= int(before[2][4]) < 380, before
    frames = []
    for name in ('before', 'returned'):
        image, = result.glob(f'*-{name}.bmp')
        with Image.open(image) as img:
            frames.append(img.convert('RGB').crop((24, 100, 690, 650)))
    assert not ImageChops.difference(*frames).getbbox()
    print('PASS: 370-row shared stops, last-cell wrap, hidden image inert, late link and Back pixels')


def assess(log, path, baseline):
    short, long = log.split('long line ', 1)
    assert 'Second heading' in long
    rx = re.compile(r'layout-probe (Short module|Description alpha|Longer module name|Description beta) '
                    r'rows=(\d+) pending=0 top=\d+ line=\d+ x=(\d+) y=(\d+) visible=1')
    traces = [list(rx.finditer(phase)) for phase in (short, long)]
    assert [len(t) for t in traces] == [9, 4], log
    traces[0].pop(4)  # CLICK_TEXT logs a ninth coordinate probe.
    points = [[tuple(map(int, t.groups()[1:])) for t in group] for group in traces]
    assert points[0][:4] == points[0][4:]
    a, b, c, d = points[0][:4]
    if baseline:
        assert a[0] == 0 and a[2] == b[2] < c[2] == d[2] and b[1] != d[1], points[0]
        assert all(row[0] == 0 for row in points[1]), points[1]
    else:
        assert a[0] > 0 and a[1] == c[1] < b[1] == d[1] and a[2] == b[2] < c[2] == d[2], points[0]
        assert all(row[0] >= 260 for row in points[1]), points[1]
        assert 'native-fallback' not in log and 'flow-fallback' not in log
    frames = []
    for name in ('before', 'returned'):
        image, = path.glob(f'*-{name}.bmp')
        with Image.open(image) as img:
            frames.append(img.convert('RGB').crop((24, 100, 980, 690)))
    assert not ImageChops.difference(*frames).getbbox()
    print('PASS: short-table stops, budget fallback, real link and Back pixels' if not baseline else
          'Reproduced: leading empty cell sends short and long tables to native fallback')


def execute(exe, guest, pages, commands, expect, assess_case, artifact_dir, origin=None, tls=None, timeout=75):
    if origin is None:
        origin = Origin
    bind, device = ('192.168.64.1', 'win98-vm') if guest else ('127.0.0.1', 'desktop')
    with ExitStack() as stack:
        stage = Path(stack.enter_context(tempfile.TemporaryDirectory(prefix='tb-table-boundaries-')))
        home = ROOT / 'build/auto-debug-vm-acceptance' if guest else stage / 'jobs'
        site = stack.enter_context(ThreadingHTTPServer((bind, 0), origin))
        if tls:
            site.socket = tls.wrap_socket(site.socket, server_side=True)
        scheme = 'https' if tls else 'http'
        coordinator = stack.enter_context(Coordinator((bind, 8089 if guest else 0), home))
        site.hits = Counter()
        site.pages = pages
        for service in (site, coordinator):
            Thread(target=service.serve_forever, daemon=True).start()
            stack.callback(service.shutdown)
        script = stage / 'table.tbs'
        script.write_text(commands.format(base=f'{scheme}://{bind}:{site.server_port}'), encoding='ascii')
        if not guest:
            shutil.copyfile(ROOT / 'build/tbagent.exe', stage / 'tbagent.exe')
            cfg = stage / 'AGENT.INI'
            register(home, device, bind, coordinator.server_port, cfg)
            with cfg.open('a', encoding='ascii') as f:
                f.write('Once=1\n')
        job = Handler.find_job(home / device, queue(home, device, exe.resolve(), script, PUBLISHER, 8))
        print(job, flush=True)
        result = job / 'result'
        agent = None if guest else subprocess.Popen([str(stage / 'tbagent.exe')], cwd=stage)
        try:
            deadline = time.monotonic() + timeout
            while not (result / 'AGENT.LOG').is_file():
                if time.monotonic() >= deadline or (agent and agent.poll() is not None):
                    raise RuntimeError(f'No result from {job}')
                time.sleep(.15)
            if not guest:
                archive = ROOT / 'build' / artifact_dir / job.name
                shutil.copytree(result, archive)
                print(archive, flush=True)
            log = (result / 'DEBUG.LOG').read_text(encoding='ascii', errors='replace')
            print(log, end='')
            state = (result / 'RESULT.TXT').read_text().splitlines()
            print(site.hits, flush=True)
            assert state == ['status=ok', f'line={len(commands.splitlines())}', f'screenshots={sum(line.startswith(("SHOT ", "SHOT_VIDEO ")) for line in commands.splitlines())}'], state
            assert (result / 'AGENT.LOG').read_text().splitlines() == ['state=exited', 'exit=0']
            assert site.hits == Counter(expect), site.hits
            assess_case(log, result)
        finally:
            if not (result / 'AGENT.LOG').is_file():
                atomic_text(job / 'cancel', 'cancel\n')
            if agent is not None:
                try:
                    agent.wait(timeout=4)
                except subprocess.TimeoutExpired:
                    agent.terminate()
                    agent.wait(timeout=4)


def run(exe, guest, baseline, shared=False):
    target = b'<h1>Linked reference</h1>'
    if shared:
        execute(exe, guest, {'/shared': shared_page(), '/target': target}, SHARED,
                {'/shared': 1, '/target': 1}, shared_assess, 'table-row-boundaries')
    else:
        execute(exe, guest, {'/short': page(0), '/long': page(258), '/target': target}, SCRIPT,
                {'/short': 1, '/target': 1, '/long': 1}, lambda log, result: assess(log, result, baseline),
                'table-row-boundaries')


if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('exe', type=Path)
    p.add_argument('--guest', action='store_true')
    p.add_argument('--baseline', action='store_true')
    p.add_argument('--shared', action='store_true')
    a = p.parse_args()
    run(a.exe, a.guest, a.baseline, a.shared)
