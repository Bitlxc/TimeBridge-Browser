"""Check bounded CSS float menus with real Win32 input, geometry and history."""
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

from PIL import ImageChops
from image_fallback_autodebug import ROOT, bitmap

sys.path.insert(0, str(ROOT / 'tools/auto_debug'))
from server import Coordinator, Handler, PUBLISHER, atomic_text, queue, register

WORDS = ('Menu Alpha', 'Menu Beta', 'Menu Gamma', 'Menu Delta', 'Menu Epsilon', 'Menu Lookup')
ITEMS = ''.join(f'<li class={"last" if i == len(WORDS)-1 else "link"}><a href=/hit{i}>{word}</a>'
                for i, word in enumerate(WORDS))
CSS = (b'.menu { margin:0;padding:0;list-style-type:none;overflow:hidden; } '
       b'.menu>li {float:left;font-size:12px} .menu>li.last {float:right} .menu>li.off {display:none} '
       b'.menu>li>a {display:block;padding:0 7px;background-color:#20445f;color:white} '
       b'.mixed .menu>li.last {float:none} .over .menu>li.link {float:left} '
       b'.logical .menu>li.last {float:inline-start} .clear .menu>li.last {clear:both} '
       b'.axis .menu {overflow-y:clip} .allleft .menu>li.last {float:left} '
       b'.selector ul a {padding:0} '
       b'.selector > ul > li > a {padding:0 7px}')
CHECK = '''TBDEBUG 1
ON_FAILURE_SHOT failure
OPEN {url}
WAIT FIRST_PAINT 18000
LOG float-first
WAIT COMPLETE 18000
LOG float-ready
{probes}
ASSERT_VISIBLE "After the menu"
ASSERT_ABSENT "Hidden unlabeled item"
SHOT initial
{interaction}
EXIT
'''
INTERACTION = '''CLICK_READER 475 9
ASSERT_VISIBLE "After the menu"
DRAG_READER 14 9 176 9
ASSERT_SELECTED "Menu Beta"
ASSERT_VISIBLE "After the menu"
SHOT selected
CLICK_READER 7 9
WAIT TEXT 16000 "Opened item 0"
BACK
WAIT COMPLETE 18000
ASSERT_VISIBLE "Menu Lookup"
SHOT restored
CLICK_TEXT "Menu Lookup"
WAIT TEXT 16000 "Opened item 5"
'''
SQLITE = '''TBDEBUG 1
ON_FAILURE_SHOT failure
OPEN https://www.sqlite.org/lang.html
WAIT COMPLETE 85000
LOG sqlite-menu
ASSERT_VISIBLE "Home"
ASSERT_VISIBLE "Documentation"
ASSERT_VISIBLE "Download"
ASSERT_VISIBLE "Search"
SHOT initial
EXIT
'''

TCL = """TBDEBUG 1
ON_FAILURE_SHOT failure
OPEN https://www.tcl-lang.org/about/
WAIT COMPLETE 85000
LOG tcl-menu
ASSERT_VISIBLE "ABOUT TCL/TK"
ASSERT_VISIBLE "CORE DEVELOPMENT"
ASSERT_VISIBLE "DOCUMENTATION"
ASSERT_TEXT "What kinds of things can I use Tcl/Tk for?"
SHOT initial
EXIT
"""
TIMING = """TBDEBUG 1
OPEN {url}
WAIT FIRST_PAINT 18000
LOG float-first
WAIT COMPLETE 18000
LOG float-ready
ASSERT_VISIBLE "Menu Alpha"
ASSERT_VISIBLE "Menu Lookup"
LOG menu-click
CLICK_TEXT "Menu Lookup"
WAIT TEXT 16000 "Opened item 5"
EXIT
"""


class Origin(BaseHTTPRequestHandler):
    def log_message(self, *_):
        pass

    def do_GET(self):
        self.server.hits.append(self.path)
        mime = 'text/html; charset=utf-8'
        if self.path == '/menu.css':
            payload, mime = CSS, 'text/css'
        elif self.path in ('/selector', '/wide', '/narrow', '/wrap', '/mixed', '/complex', '/over', '/axis', '/logical', '/clear', '/allleft'):
            items = ITEMS
            if self.path == '/complex':
                items = ITEMS.replace('Menu Gamma', 'Menu Gamma<br>Continued')
            if self.path == '/over':
                items = ITEMS.replace('<li class=last>', '<li>Extra I<li>Extra II<li>Extra III<li class=last>')
            width = {'/narrow': 'style="width:105px"', '/wrap': 'style="width:180px"'}.get(self.path, '')
            payload = (f'<!doctype html><link rel=stylesheet href=/menu.css><body><div class="{self.path[1:]}" {width}>'
                       f'<ul class=menu>{items}<li class=off>Hidden unlabeled item</ul></div><p>After the menu</p>').encode()
        elif re.fullmatch('/hit[0-5]', self.path):
            payload = f'<p>Opened item {self.path[-1]}</p>'.encode()
        else:
            self.send_error(404)
            return
        self.send_response(200)
        self.send_header('Content-Type', mime)
        self.send_header('Content-Length', str(len(payload)))
        self.end_headers()
        self.wfile.write(payload)


def coords(log, word):
    match = re.search(re.escape(word) + r' rows=(\d+) .*? x=(\d+) y=(\d+) visible=1', log)
    assert match, (word, log)
    rows, x, y = map(int, match.groups())
    return x, y, rows


def run(a):
    bind, device = ('192.168.64.1', 'win98-vm') if a.guest else ('127.0.0.1', 'desktop')
    with ExitStack() as stack:
        stage = Path(stack.enter_context(tempfile.TemporaryDirectory(prefix='tb-float-menu-')))
        home = ROOT / 'build/auto-debug-vm-acceptance' if a.guest else stage / 'host'
        origin = stack.enter_context(ThreadingHTTPServer((bind, 0), Origin))
        origin.hits = []
        service = stack.enter_context(Coordinator((bind, 8089 if a.guest else 0), home))
        for server in (origin, service):
            Thread(target=server.serve_forever, daemon=True).start()
            stack.callback(server.shutdown)
        process = job = None
        try:
            if not a.guest:
                runner = stage / 'runner'
                runner.mkdir()
                shutil.copyfile(ROOT / 'build/tbagent.exe', runner / 'tbagent.exe')
                register(home, device, bind, service.server_port, runner / 'AGENT.INI')
                process = subprocess.Popen([str(runner / 'tbagent.exe')], cwd=runner)
            base = f'http://{bind}:{origin.server_port}'
            jobs = [(kind, a.exe) for kind in a.cases.split(',') if kind]
            if a.baseline:
                jobs += [('timing-old', a.baseline), ('timing-new', a.exe)]
            for kind, exe in jobs:
                origin.hits.clear()
                path = stage / f'{kind}.tbs'
                action = INTERACTION if kind in ('wide','selector') and not a.old else ''
                body = CHECK.format(url=f'{base}/{kind}', interaction=action,
                                    probes='\n'.join(f'ASSERT_VISIBLE "{word}"' for word in WORDS))
                if kind.startswith('timing-'):
                    body = TIMING.format(url=base+('/selector' if a.pool_timing else '/wide'))
                elif kind in ('sqlite','sqlite-pool','tcl'):
                    body = TCL if kind=='tcl' else SQLITE
                path.write_text(body, encoding='ascii')
                job = Handler.find_job(home / device, queue(home, device, exe.resolve(), path, PUBLISHER, 8))
                print(kind, job, flush=True)
                result = job / 'result'
                deadline = time.monotonic() + 125
                while not (result / 'AGENT.LOG').is_file():
                    if time.monotonic() >= deadline:
                        raise TimeoutError(job)
                    time.sleep(.25)
                log = (result / 'DEBUG.LOG').read_text()
                print(log, end='')
                if a.output:
                    a.output.mkdir(parents=True, exist_ok=True)
                    for name in ('initial', 'selected', 'restored', 'failure'):
                        if list(result.glob(f'*-{name}.bmp')):
                            bitmap(result,name).save(a.output / f'{device}-{kind}-{name}.png')
                assert (result / 'RESULT.TXT').read_text().splitlines()[0] == 'status=ok', origin.hits
                if kind in ('sqlite','sqlite-pool'):
                    pos = [coords(log, word) for word in ('Home', 'Documentation', 'Download', 'Search')]
                    assert 'items=8 lines=' in log and pos[-1][0] > 480 and pos[0][1] == pos[1][1] == pos[2][1], pos
                    if kind == 'sqlite-pool':
                        assert pos[0][0] >= 15 and pos[1][0] >= 150, (pos, 'author link padding missing')
                elif kind == 'tcl':
                    y = [coords(log, word)[1] for word in ('ABOUT TCL/TK','CORE DEVELOPMENT','DOCUMENTATION')]
                    assert len(set(y))==3 and y==sorted(y) and 'float-menu items=' not in log, y
                elif kind.startswith('timing-'):
                    route = '/selector' if a.pool_timing else '/wide'
                    assert Counter(origin.hits)==Counter([route,'/menu.css','/hit5']), origin.hits
                    first, last = [coords(log, word) for word in (WORDS[0],WORDS[-1])]
                    if a.pool_timing:
                        assert first[1]==last[1] and first[0]==(1 if a.guest else 6)+(7 if kind=='timing-new' else 0), first
                    else:
                        assert (first[1] == last[1]) == (kind=='timing-new'), (first,last)
                else:
                    paths = [f'/{kind}', '/menu.css'] + (['/hit0', '/hit5'] if action else [])
                    assert Counter(origin.hits) == Counter(paths), origin.hits
                    x, y, rows = zip(*(coords(log, word) for word in WORDS))
                    assert all(rows)
                    if kind in ('wide', 'allleft', 'selector') and (not a.old or kind=='selector'):
                        assert len(set(y)) == 1 and list(x) == sorted(set(x)), (x, y)
                        assert (x[-1] > 500) == (kind != 'allleft'), x
                        if kind == 'selector':
                            assert x[0] == (1 if a.guest else 6)+(0 if a.old else 7), x
                        assert coords(log, 'After the menu')[1] > y[-1]
                    elif kind == 'wrap':
                        assert y[0] == y[1] < y[2] == y[3] < y[4] <= y[5], (x,y)
                        assert x[0] == x[2] == x[4] and max(x) < x[0]+180, x
                    else:
                        assert list(y) == sorted(set(y)), (x,y)
                    if action:
                        zone = (24,104,999,696)
                        before = bitmap(result,'initial').crop(zone)
                        restored = bitmap(result,'restored').crop(zone)
                        assert not ImageChops.difference(before,restored).getbbox(), 'history changed pixels'
                        assert ImageChops.difference(before,bitmap(result,'selected').crop(zone)).getbbox(), 'no visible selection'
                print('PASS', kind, flush=True)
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
    p.add_argument('--old', action='store_true')
    p.add_argument('--output', type=Path)
    p.add_argument('--pool-timing', action='store_true', help='Compare the four-step fixture before and after the selector pool')
    p.add_argument('--baseline', type=Path, help='Also measure the same clean menu visit in both builds')
    p.add_argument('--cases', default='wide,narrow,wrap,mixed,complex,over,axis,logical,clear,allleft')
    run(p.parse_args())
