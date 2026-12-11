"""Controlled browser test for GIF content type, CSP, 304, matte, and Back."""
import argparse
from collections import Counter
from contextlib import ExitStack
from hashlib import sha256
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from io import BytesIO
from pathlib import Path
import shutil
import subprocess
import tempfile
from threading import Thread
from time import monotonic, sleep

from PIL import Image
from guest_public_pages import (BIND, ROOT, Coordinator, Handler, PUBLISHER, atomic_text,
                                exact_picture, queue)
from server import register

TAG = '"gif-first-test"'
COLOR = (21, 145, 183)
BG = (253, 252, 251)


def asset():
    frames = []
    for color in (COLOR, (181, 33, 86)):
        im = Image.new('P', (83, 51))
        im.putpalette([0, 0, 0, *color] + [0]*762)
        im.paste(1, (3, 5, 66, 43))
        frames.append(im)
    result = BytesIO()
    frames[0].save(result, 'GIF', save_all=True, append_images=frames[1:], transparency=0, loop=0,
                   duration=20, optimize=False)
    src = result.getvalue()
    ref = Image.new('RGBA', frames[0].size, BG+(255,))
    with Image.open(BytesIO(src)) as gif:
        assert gif.n_frames == 2
        ref.alpha_composite(gif.convert('RGBA'))
    return src, sha256(ref.convert('RGB').tobytes()).hexdigest()


class Origin(BaseHTTPRequestHandler):
    def log_message(self, *_):
        pass

    def do_GET(self):
        path = self.path
        self.server.requests.append((path, self.headers.get('If-None-Match')))
        body, headers, mime, status = b'', [], 'text/html', 200
        if path in ('/first', '/second'):
            body = (b'<h1>Animated GIF first frame</h1><img src="/image?v=1" alt="Image fallback">'
                    b'<p><a href="/target">Independent target link</a></p>')
        elif path == '/target':
            body = b'<h1>Independent destination</h1>'
        elif path == '/denied':
            body = b'<h1>Denied article</h1><img src="/blocked.gif" alt="Blocked by policy">'
            headers.append(('Content-Security-Policy', "img-src 'none'"))
        elif path == '/rejected':
            body = (b'<h1>Readable after image rejection</h1><img src="/bad" alt="Broken GIF">'
                    b'<img src="/big" alt="Oversized GIF"><img src="/wrong" alt="Wrong MIME">'
                    b'<img src="/partial" alt="Partial GIF">')
        elif path in ('/image?v=1', '/bad', '/big', '/wrong', '/partial'):
            body, mime = self.server.gif, 'image/gif'
            if path == '/image?v=1':
                headers.append(('ETag', TAG))
                if self.headers.get('If-None-Match') == TAG:
                    status, body = 304, b''
            elif path == '/bad':
                body = body[:800]
            elif path == '/big':
                body = body.ljust(256*1024+1,b'\0')
            elif path == '/wrong':
                mime = 'application/octet-stream'
            elif path == '/partial':
                status = 206
                headers.append(('Content-Range', f'bytes 0-{len(body)-1}/{len(body)+4}'))
        else:
            self.send_error(404)
            return
        self.send_response(status)
        self.send_header('Content-Type', mime)
        self.send_header('Content-Length', str(len(body)))
        for name,value in headers:
            self.send_header(name,value)
        self.end_headers()
        try:
            self.wfile.write(body)
        except (BrokenPipeError, ConnectionResetError, ConnectionAbortedError):
            pass


SCRIPT = '''TBDEBUG 1
ON_FAILURE_SHOT failure
OPEN {base}/first
WAIT FIRST_PAINT 15000
LOG gif-first
WAIT COMPLETE 15000
LOG gif-complete
ASSERT_VISIBLE "Animated GIF first frame"
ASSERT_ABSENT "Image fallback"
SHOT first
CLICK_TEXT "Independent target link"
WAIT COMPLETE 15000
ASSERT_VISIBLE "Independent destination"
BACK
WAIT COMPLETE 15000
ASSERT_VISIBLE "Animated GIF first frame"
SHOT back
OPEN {base}/second
WAIT COMPLETE 15000
ASSERT_ABSENT "Image fallback"
SHOT validated
OPEN {base}/denied
WAIT COMPLETE 15000
ASSERT_VISIBLE "Blocked by policy"
OPEN {base}/rejected
WAIT COMPLETE 15000
LOG gif-rejected
ASSERT_TEXT "Broken GIF"
ASSERT_TEXT "Oversized GIF"
ASSERT_TEXT "Wrong MIME"
ASSERT_TEXT "Partial GIF"
SHOT rejected
EXIT
'''


def run(a):
    bind, device = (BIND, 'win98-vm') if a.guest else ('127.0.0.1', 'desktop')
    with tempfile.TemporaryDirectory(prefix='tb-gif-') as temp, ExitStack() as stack:
        stage = Path(temp)
        home = ROOT/'build/auto-debug-vm-acceptance' if a.guest else stage/'host'
        origin = stack.enter_context(ThreadingHTTPServer((bind, 0), Origin))
        origin.requests = []
        origin.gif,digest = asset()
        coordinator = stack.enter_context(Coordinator((bind, 8089 if a.guest else 0), home))
        for service in (origin, coordinator):
            Thread(target=service.serve_forever, daemon=True).start()
            stack.callback(service.shutdown)
        runner = None
        if not a.guest:
            shutil.copyfile(ROOT/'build/tbagent.exe', stage/'tbagent.exe')
            register(home,device,bind,coordinator.server_port,stage/'AGENT.INI')
            with (stage/'AGENT.INI').open('a') as ini:
                ini.write('Once=1\n')
        script = stage/'gif-first.tbs'
        script.write_text(SCRIPT.format(base=f'http://{bind}:{origin.server_port}'), encoding='ascii')
        job = Handler.find_job(home/device,queue(home,device,a.exe.resolve(),script,PUBLISHER,8))
        result = job/'result'
        print(job,flush=True)
        try:
            if not a.guest:
                runner=subprocess.Popen([str(stage/'tbagent.exe')],cwd=stage)
            deadline=monotonic()+100
            while not (result/'AGENT.LOG').exists():
                if monotonic()>=deadline or (runner and runner.poll() is not None):
                    raise RuntimeError(job)
                sleep(.2)
            if not a.guest:
                saved=ROOT/'build/gif-autodebug-desktop'/job.name
                shutil.copytree(result,saved)
                result=saved
                print(result,flush=True)
            print((result/'DEBUG.LOG').read_text(),end='')
            assert (result/'AGENT.LOG').read_text().splitlines()==['state=exited','exit=0']
            assert (result/'RESULT.TXT').read_text().splitlines()==['status=ok',f'line={len(SCRIPT.splitlines())}','screenshots=4']
            expect=Counter(dict.fromkeys(('/first','/second','/target','/denied','/rejected','/bad','/big','/wrong','/partial'),1))
            expect['/image?v=1']=2
            assert Counter(p for p,_ in origin.requests)==expect,origin.requests
            assert [v for p,v in origin.requests if p=='/image?v=1']==[None,TAG],origin.requests
            crops=[]
            for label in ('first','back','validated'):
                shot,=result.glob(f'*-{label}.bmp')
                with Image.open(shot) as frame:
                    assert exact_picture(frame,83,51,COLOR,3,5,digest),shot
                    crops.append(frame.convert('RGB').crop((24,100,1000,710)).tobytes())
            assert len(set(crops))==1
            print('PASS exact first-frame, Back, and validated 304 pixels; GIF rejects and CSP GET policy',flush=True)
        finally:
            if not (job/'result/AGENT.LOG').exists():
                atomic_text(job/'cancel','cancel\n')
            if runner and runner.poll() is None:
                runner.wait(timeout=8)


if __name__ == '__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('exe',type=Path)
    p.add_argument('--guest',action='store_true')
    run(p.parse_args())
