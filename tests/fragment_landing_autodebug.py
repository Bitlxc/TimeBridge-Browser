"""Compare the first visible target frame, final layout and history on Win98."""
import argparse
from collections import Counter
from contextlib import ExitStack
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
from threading import Thread
import time
from http.server import ThreadingHTTPServer

from PIL import Image, ImageChops

from content_link_autodebug import ROOT, Origin, Coordinator, Handler, PUBLISHER, queue, register, atomic_text

lead = ''.join(f'<p style="font-size:{(i % 3 + 1)*4 + 12}px">Row ahead of link {i:03d}</p>' for i in range(145))
tail = ''.join(f'<p style="font-size:{(i % 3 + 1)*4 + 12}px">Row below the link {i:03d}</p>' for i in range(168))
brief = '<p>Padding above the named anchor.</p>' * 39
PAGES = {
    '/index': b'<h1>Fragment reference index</h1><p><a href="/long?mode=plain#target%20caf%C3%A9">Open the encoded footnote</a></p>',
    '/long?mode=plain': ('<meta charset=utf-8><h1>Start of the destination document</h1><p><a href=/exit>Leave from the top</a></p>'
                        + '<p>先渲染中文正文。</p>' + lead + '<div id="target caf&#233;"><strong>Deep inline destination marker</strong></div>'
                        + tail + '<p>Very last document marker</p>').encode(),
    '/exit': b'<h1>Exit page reached</h1>',
    '/named-doc': ('<h1>Top of the anchor catalogue</h1>' + brief +
                   '<a name=retained></a><p>Named chapter retained</p>' + brief +
                   '<span id=override>Explicit override chapter</span>' + brief).encode(),
}
REDIRECTS = {'/inherit': './other/../named-doc', '/replace': '/other/.././named-doc#override', '/empty': '/named-doc#'}
SCRIPT = '''TBDEBUG 1
ON_FAILURE_SHOT unavailable
OPEN {base}/index
WAIT COMPLETE 15000
ASSERT_VISIBLE "Fragment reference index"
CLICK_TEXT "Open the encoded footnote"
WAIT FIRST_PAINT 15000
ASSERT_VISIBLE "Deep inline destination marker"
ASSERT_UNLAID "Very last document marker"
SHOT first
WAIT COMPLETE 12000
ASSERT_VISIBLE "Deep inline destination marker"
SHOT final
SCROLL -65535
ASSERT_VISIBLE "Start of the destination document"
CLICK_TEXT "Leave from the top"
WAIT COMPLETE 10000
ASSERT_VISIBLE "Exit page reached"
BACK
WAIT COMPLETE 10000
ASSERT_VISIBLE "Start of the destination document"
BACK
WAIT COMPLETE 10000
ASSERT_VISIBLE "Fragment reference index"
OPEN {base}/inherit#retained
WAIT FIRST_PAINT 15000
ASSERT_VISIBLE "Named chapter retained"
OPEN {base}/replace#retained
WAIT FIRST_PAINT 15000
ASSERT_VISIBLE "Explicit override chapter"
OPEN {base}/empty#retained
WAIT FIRST_PAINT 15000
ASSERT_VISIBLE "Top of the anchor catalogue"
OPEN {base}/named-doc#does-not-exist
WAIT FIRST_PAINT 15000
ASSERT_VISIBLE "Top of the anchor catalogue"
EXIT
'''


class Site(Origin):
    def do_GET(self):
        if self.path in REDIRECTS:
            self.server.hits[self.path] += 1
            self.send_response(302)
            self.send_header('Location', REDIRECTS[self.path])
            self.send_header('Content-Length', '0')
            self.end_headers()
        else:
            super().do_GET()


def run(exe, guest):
    bind, device = ('192.168.64.1', 'win98-vm') if guest else ('127.0.0.1', 'desktop')
    with ExitStack() as stack:
        stage = Path(stack.enter_context(tempfile.TemporaryDirectory(prefix='tb-fragment-')))
        home = ROOT / 'build/auto-debug-vm-acceptance' if guest else stage / 'jobs'
        site = stack.enter_context(ThreadingHTTPServer((bind, 0), Site))
        coord = stack.enter_context(Coordinator((bind, 8089 if guest else 0), home))
        site.hits, site.pages = Counter(), PAGES
        for service in (site, coord):
            Thread(target=service.serve_forever, daemon=True).start()
            stack.callback(service.shutdown)
        script = stage / 'fragment.tbs'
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
            deadline = time.monotonic() + 80
            while not (result / 'AGENT.LOG').is_file():
                if time.monotonic() >= deadline:
                    raise TimeoutError(job)
                if agent is not None and agent.poll() is not None:
                    raise RuntimeError(f'Desktop agent exited {agent.returncode}')
                time.sleep(.15)
            if not guest:
                archive = ROOT / 'build/fragment-landing-acceptance' / job.name
                shutil.copytree(result, archive)
                print(archive)
            log = (result / 'DEBUG.LOG').read_text(encoding='ascii', errors='replace')
            print(log, end='')
            state = (result / 'RESULT.TXT').read_text().splitlines()
            print(f'GETs: {site.hits}', flush=True)
            assert state == ['status=ok', f'line={len(commands.splitlines())}', 'screenshots=2'], state
            assert (result / 'AGENT.LOG').read_text().splitlines() == ['state=exited', 'exit=0']
            expected = Counter({'/index': 2, '/long?mode=plain': 1, '/exit': 1, '/named-doc': 4, **dict.fromkeys(REDIRECTS, 1)})
            assert site.hits == expected, (site.hits, expected)
            coords = re.findall(r'Deep inline destination marker rows=(\d+) pending=(\d+) (top=\d+ line=\d+ x=\d+ y=\d+) visible=1', log)
            assert len(coords) == 2 and coords[0][1:] == ('1', coords[1][2]) and coords[1][1] == '0', coords
            assert int(coords[0][0]) < int(coords[1][0]), coords
            frames = []
            for name in ('first', 'final'):
                shot, = result.glob(f'*-{name}.bmp')
                with Image.open(shot) as im:
                    # The narrow reader scrollbar thumb changes as the tail lands.
                    frames.append(im.convert('RGB').crop((24, 120, 800, 690)))
            assert ImageChops.difference(*frames).getbbox() is None
            print('PASS: exact HTTP targets, first frame at deep fragment, background tail, redirects and Back')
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
