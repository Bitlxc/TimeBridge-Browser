"""Exercise replacement text, image hit geometry, drag selection and history on Win98."""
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

import numpy as np
from PIL import Image, ImageChops

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools/auto_debug'))
from server import Coordinator, Handler, PUBLISHER, atomic_text, queue, register

PAGE = ("<a href='/picture-target'><img src='/paint.svg' alt='Successful image &amp; hidden label'></a>"
        "<p>After figure text</p><a href='/broken-target'><img src='/broken.svg' "
        "alt='  Broken   &amp; readable   label '></a><p>After both figures</p>"
        "<p><a href='/text-target'>Open the text target</a></p>")
FILL = ''.join(f'<p style="font-size:{16+i%2}px">Native overflow filler {i:03d}</p>' for i in range(410))
PREVIEW = ("<section style='background:#173c70'><a href='/picture-target'>"
           "<img src='/paint.svg' alt='Early figure alternative'></a></section>"
           "<p>Early preview paragraph</p><p>" + "A bounded reading sample. " * 1250 +
           "tail</p><blockquote style='font-size:32px'>Beyond the preview limit</blockquote>")
IMAGE = (b'<svg xmlns="http://www.w3.org/2000/svg" width="96" height="48">'
         b'<rect width="96" height="48" fill="#C73568"/></svg>')
CHECK = '''TBDEBUG 1
ON_FAILURE_SHOT failure
OPEN {url}
WAIT FIRST_PAINT 18000
LOG image-first
WAIT COMPLETE 18000
LOG image-ready
ASSERT_ABSENT "Successful image"
ASSERT_VISIBLE "Broken & readable label"
ASSERT_ABSENT "&amp;"
SHOT ready
CLICK_READER 8 12
ASSERT_VISIBLE "After figure text"
DRAG_READER 300 12 350 156
ASSERT_SELECTED "After figure text"
ASSERT_VISIBLE "Broken & readable label"
SHOT selected
CLICK_READER 300 12
WAIT TEXT 16000 "Reached the picture target"
BACK
WAIT COMPLETE 18000
ASSERT_ABSENT "Successful image"
SHOT restored
CLICK_TEXT "Broken & readable label"
WAIT TEXT 16000 "Reached the fallback target"
EXIT
'''
PREVIEW_TEST = '''TBDEBUG 1
ON_FAILURE_SHOT failure
OPEN {url}
WAIT FIRST_PAINT 18000
LOG preview-first
ASSERT_VISIBLE "Early preview paragraph"
WAIT COMPLETE 18000
LOG preview-ready
ASSERT_TEXT "[End of reading preview]"
ASSERT_ABSENT "Beyond the preview limit"
{check}
SHOT ready
{leave}
BACK
WAIT COMPLETE 18000
ASSERT_VISIBLE "Early preview paragraph"
{check}
SHOT restored
EXIT
'''
SQLITE = '''TBDEBUG 1
ON_FAILURE_SHOT failure
OPEN https://www.sqlite.org/lang.html
WAIT COMPLETE 85000
LOG sqlite-img
ASSERT_VISIBLE "Small. Fast. Reliable."
SHOT sqlite
EXIT
'''
PUBLIC = '''TBDEBUG 1
ON_FAILURE_SHOT failure
OPEN https://www.libpng.org/pub/png/
WAIT COMPLETE 100000
LOG external-img
ASSERT_TEXT "General Information"
ASSERT_ABSENT "[PNG: 800x600 colored-balls logo]"
ASSERT_TEXT "[primary site hosted by SourceForge]"
SHOT original
EXIT
'''
TIMING = '''TBDEBUG 1
ON_FAILURE_SHOT failure
OPEN {url}
WAIT FIRST_PAINT 18000
LOG image-first
WAIT COMPLETE 18000
LOG image-ready
ASSERT_TEXT "After both figures"
LOG image-text-click
CLICK_TEXT "Open the text target"
WAIT TEXT 16000 "Reached the text target"
EXIT
'''


class Origin(BaseHTTPRequestHandler):
    def log_message(self, *_):
        pass

    def do_GET(self):
        self.server.hits.append(self.path)
        mime = 'text/html; charset=utf-8'
        if self.path in ('/flow', '/native'):
            content = (f'<!doctype html><html><body>{PAGE}' + (FILL if self.path=='/native' else '') + '</body></html>').encode()
        elif self.path == '/preview':
            content = ('<!doctype html><html><body>' + PREVIEW + '</body></html>').encode()
        elif self.path == '/paint.svg':
            content, mime = IMAGE, 'image/svg+xml'
        elif self.path == '/broken.svg':
            content, mime = b'<svg not-valid>', 'image/svg+xml'
        elif self.path == '/picture-target':
            content = b'<p>Reached the picture target</p>'
        elif self.path == '/broken-target':
            content = b'<p>Reached the fallback target</p>'
        elif self.path == '/text-target':
            content = b'<p>Reached the text target</p>'
        else:
            return self.send_error(404)
        self.send_response(200)
        self.send_header('Content-Type', mime)
        self.send_header('Content-Length', str(len(content)))
        self.end_headers()
        self.wfile.write(content)


def bitmap(result, label):
    return Image.open(next(result.glob(f'*-{label}.bmp'))).convert('RGB')


def run(a):
    bind, device = ('192.168.64.1', 'win98-vm') if a.guest else ('127.0.0.1', 'desktop')
    with ExitStack() as stack:
        stage = Path(stack.enter_context(tempfile.TemporaryDirectory(prefix='tb-image-fallback-')))
        home = ROOT / 'build/auto-debug-vm-acceptance' if a.guest else stage / 'host'
        origin = stack.enter_context(ThreadingHTTPServer((bind, 0), Origin))
        origin.hits = []
        service = stack.enter_context(Coordinator((bind, 8089 if a.guest else 0), home))
        for server in (origin, service):
            Thread(target=server.serve_forever, daemon=True).start()
            stack.callback(server.shutdown)
        process, job = None, None
        try:
            if not a.guest:
                runner = stage / 'runner'
                runner.mkdir()
                shutil.copyfile(ROOT / 'build/tbagent.exe', runner / 'tbagent.exe')
                register(home, device, bind, service.server_port, runner / 'AGENT.INI')
                process = subprocess.Popen([str(runner / 'tbagent.exe')], cwd=runner)
            base = f'http://{bind}:{origin.server_port}'
            cases = [(kind, CHECK, a.exe, f'{base}/{kind}') for kind in ('flow','native')]
            if a.public:
                cases += [('libpng', PUBLIC, a.exe, ''), ('sqlite', SQLITE, a.exe, '')]
            preview = [('preview', a.exe, 'ASSERT_ABSENT',
                        'CLICK_READER 300 12\nWAIT TEXT 16000 "Reached the picture target"')]
            if a.baseline:
                preview.insert(0, ('preview-old', a.baseline, 'ASSERT_VISIBLE',
                                   f'OPEN {base}/picture-target\nWAIT TEXT 16000 "Reached the picture target"'))
                cases += [(label,TIMING,exe,base+'/flow') for label,exe in [('timing-old',a.baseline),('timing-new',a.exe)]]
            for label, exe, check, leave in preview:
                script = PREVIEW_TEST.replace('{check}', check+' "Early figure alternative"').replace('{leave}', leave)
                cases.append((label, script, exe, base+'/preview'))
            for kind, script, exe, url in cases:
                origin.hits.clear()
                path = stage / f'{kind}.tbs'
                path.write_text(script.format(url=url), encoding='ascii')
                job = Handler.find_job(home / device, queue(home, device, exe.resolve(), path, PUBLISHER, 8))
                print(kind, job, flush=True)
                result = job / 'result'
                deadline = time.monotonic() + 130
                while not (result / 'AGENT.LOG').is_file():
                    if time.monotonic() >= deadline:
                        raise TimeoutError(job)
                    time.sleep(.25)
                report = (result / 'RESULT.TXT').read_text().splitlines()
                log = (result / 'DEBUG.LOG').read_text()
                print(log, end='')
                if a.output:
                    a.output.mkdir(parents=True,exist_ok=True)
                    for bmp in result.glob('*.bmp'):
                        Image.open(bmp).save(a.output / f'{device}-{kind}-{bmp.stem[4:]}.png')
                assert report[0]=='status=ok', (report,origin.hits)
                if kind in ('flow','native'):
                    assert Counter(origin.hits)==Counter([f'/{kind}','/paint.svg','/broken.svg','/picture-target','/broken-target']), origin.hits
                    assert 'IMG paint.svg: decoded' in log and 'IMG broken.svg: decode failed' in log
                    m = re.search(r'Broken & readable label rows=(\d+) ',log)
                    assert m and (int(m[1])>0)==(kind=='flow'), log
                    assert 'selection After figure text' in log
                    ready, back = bitmap(result, 'ready'), bitmap(result, 'restored')
                    content = (25,104,1000,696)
                    assert not ImageChops.difference(ready.crop(content),back.crop(content)).getbbox(), 'history changed pixels'
                    a0, a1 = np.array(ready), np.array(bitmap(result,'selected'))
                    assert ((a0==[199,53,104]).all(axis=2)).sum()==96*48
                    assert not np.array_equal(a0[105:480],a1[105:480]), 'no visible selection'
                if kind in ('preview','preview-old'):
                    assert Counter(origin.hits)==Counter(['/preview','/paint.svg','/picture-target']), origin.hits
                    assert 'IMG paint.svg: decoded' in log
                    assert re.search(r'NAV parsed elapsed=\d+ ms bytes=28000 ',log), log
                    m = re.search(r'Early preview paragraph rows=(\d+) ',log)
                    assert m and (int(m[1])>0)==(kind=='preview'), log
                    ready, back = bitmap(result, 'ready'), bitmap(result, 'restored')
                    content=(25,104,1000,696)
                    assert not ImageChops.difference(ready.crop(content),back.crop(content)).getbbox(), 'history changed preview pixels'
                    pixels=np.array(ready.crop(content))
                    ink=((pixels==[199,53,104]).all(axis=2)).sum()
                    surface=((pixels==[23,60,112]).all(axis=2)).sum()
                    assert (ink==96*48 and surface>2000) if kind=='preview' else (ink==0 and surface==0), (ink,surface)
                    print('Preview figure pixels:',ink,'author surface pixels:',surface,flush=True)
                if kind=='libpng':
                    assert re.search(r'IMG pnglogo--povray-3\.7--black826--800x600\.png: decoded \(',log), log
                    colors = np.array(bitmap(result,'original'))[106:696,0:1000].astype(np.int16)
                    assert ((colors.max(2)-colors.min(2))>120).sum()>800, 'no colored logo pixels in view'
                if kind=='sqlite':
                    assert 'IMG sqlite370_banner.svg: decoded' in log
                    frame = np.array(bitmap(result,'sqlite'))
                    label = frame[210:242, 208:292]
                    assert (label>=220).all(), 'original duplicate alt position still has ink'
                    figure = frame[114:200, 414:470]
                    assert (figure[:,:,0]<55).sum()>400, 'SQLite logo did not paint'
                if kind.startswith('timing-'):
                    assert Counter(origin.hits)==Counter(['/flow','/paint.svg','/broken.svg','/text-target']),origin.hits
                print('PASS', kind, flush=True)
        finally:
            if job is not None and not (job / 'result/AGENT.LOG').is_file():
                atomic_text(job / 'cancel', 'cancel\n')
            if process is not None and process.poll() is None:
                process.terminate()
                process.wait(timeout=8)


if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('exe',type=Path)
    p.add_argument('--guest',action='store_true')
    p.add_argument('--public',action='store_true')
    p.add_argument('--baseline',type=Path)
    p.add_argument('--output',type=Path)
    run(p.parse_args())
