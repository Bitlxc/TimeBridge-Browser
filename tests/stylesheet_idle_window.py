"""Same-origin CSS recovery fixture; can also be served to an enrolled Win98 VM."""
import argparse
from collections import Counter
from contextlib import contextmanager
import ctypes as ct
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from tempfile import TemporaryDirectory
from threading import Event, Thread
from time import monotonic

from search_home_window import children, nav, send, signed_browser, ui, until


TAIL = 'Document stays readable'
KEPT = 'Incomplete stylesheet did not hide this'
AFTER = 'This line requires the later stylesheet'
TRICKLE = 'Slow sheet hides this text'
PARTIAL = 'An uncommitted stylesheet must leave this visible'
TAIL_RULE = 'Only the fast tail can hide this line'
CUT = 'A server truncation must leave this visible'
TEMPLATE = '<head>{links}</head><body>{content}<p>{marker} - ' + TAIL + '</p></body>'
CASES = {
    '/recovery': (['/early.css', '/stalled-body.css', '/stalled-body.css#repeat', '/later.css'],
                  f'<p class="early">Early styles apply</p><div class="repo"><main>File list</main><aside>Side details</aside></div>'
                  f'<p class="keep">{KEPT}</p><p class="after">{AFTER}</p>'),
    '/progressing': (['/trickle.css'], f'<p class="slow">{TRICKLE}</p>'),
    '/budget': ([f'/wait-{i}.css' for i in range(1, 5)] + ['/must-stay-unrequested.css'], ''),
    '/truncation': (['/truncated.css', '/fast-tail.css'], f'<p class="cut">{CUT}</p><p class="tail">{TAIL_RULE}</p>'),
    '/contention': (['/long-tail.css', '/long-tail.css#same', '/fast-tail.css'],
                    f'<p class="partial">{PARTIAL}</p><p class="tail">{TAIL_RULE}</p>'
                    '<div class="fair"><main>Late left</main><aside>Late right</aside></div>'),
}


class Origin(BaseHTTPRequestHandler):
    def log_message(self, *_):
        pass

    def send_body(self, mime, data, declared=None):
        self.send_response(200)
        self.send_header('Content-Type', mime)
        self.send_header('Content-Length', str(len(data) if declared is None else declared))
        self.end_headers()
        self.wfile.write(data)

    def do_GET(self):
        part = self.path
        self.server.hits[part] += 1
        if part in CASES:
            links, content = CASES[part]
            refs = ''.join(f'<link rel="stylesheet" href="{link}">' for link in links)
            self.send_body('text/html; charset=utf-8', TEMPLATE.format(links=refs, content=content, marker=part).encode())
        elif part == '/early.css':
            self.send_body('text/css', b'.early{display:none}')
        elif part == '/stalled-body.css':
            self.send_body('text/css', b'.keep{display:none}.repo{display:block}', 8192)
            self.server.stop.wait(30)
        elif part == '/later.css':
            self.send_body('text/css', b'.repo{width:501px;margin:auto;display:grid;grid-template-columns:304px 180px;gap:17px}.after{display:none}')
        elif part == '/trickle.css':
            pieces = (b'/*progress ', b'then ', b'more ', b'bytes*/.slow{display:none}')
            try:
                self.send_body('text/css', pieces[0], sum(map(len, pieces)))
                for piece in pieces[1:]:
                    if self.server.stop.wait(1.05):
                        return
                    self.wfile.write(piece)
            except (BrokenPipeError, ConnectionResetError, ConnectionAbortedError):
                pass  # A too-short wall deadline is detected by the client assertions.
        elif part == '/truncated.css':
            self.send_body('text/css', b'.cut{display:none}', 96)
            self.close_connection = True
        elif part == '/fast-tail.css':
            self.send_body('text/css', b'.tail{display:none}.fair{display:grid;width:501px;grid-template-columns:304px 180px;gap:17px}')
        elif part == '/long-tail.css':
            # The peer is making progress (<2.5 s between reads), but it
            # will not complete within the whole navigation's 8 s budget.
            try:
                self.send_body('text/css', b'.partial{display:none}/*', 512)
                for _ in range(12):
                    if self.server.stop.wait(.9):
                        return
                    self.wfile.write(b'0123456789')
            except (BrokenPipeError, ConnectionResetError, ConnectionAbortedError):
                pass
        elif part.startswith('/wait-'):
            self.server.stop.wait(30)
        else:
            self.send_error(404)


@contextmanager
def fixture(address):
    with ThreadingHTTPServer(address, Origin) as site:
        site.hits, site.stop = Counter(), Event()
        Thread(target=site.serve_forever, daemon=True).start()
        try:
            yield site
        finally:
            site.stop.set()
            site.shutdown()


def guest_script(base, baseline=False):
    return f'''TBDEBUG 1
ON_FAILURE_SHOT failure
OPEN {base}/recovery
WAIT COMPLETE 18000
ASSERT_TEXT "{KEPT}"
ASSERT_ABSENT "Early styles apply"
ASSERT_ABSENT "{AFTER}"
ASSERT_TEXT "Side details"
LOG body-recovery
SHOT recovered
OPEN {base}/progressing
WAIT COMPLETE 18000
ASSERT_TEXT "/progressing - {TAIL}"
ASSERT_ABSENT "{TRICKLE}"
LOG slow-progress
OPEN {base}/budget
WAIT COMPLETE 18000
ASSERT_TEXT "/budget - {TAIL}"
LOG batch-cap
OPEN {base}/truncation
WAIT COMPLETE 18000
ASSERT_TEXT "{CUT}"
ASSERT_ABSENT "{TAIL_RULE}"
LOG true-truncation
OPEN {base}/contention
WAIT COMPLETE 18000
ASSERT_TEXT "{PARTIAL}"
{'ASSERT_TEXT' if baseline else 'ASSERT_ABSENT'} "{TAIL_RULE}"
ASSERT_VISIBLE "Late left"
ASSERT_VISIBLE "Late right"
LOG contention
SHOT contention
OPEN about:blank
BACK
WAIT COMPLETE 18000
ASSERT_VISIBLE "Late left"
ASSERT_VISIBLE "Late right"
SHOT returned
EXIT
'''


def check(executable, baseline=False):
    with (TemporaryDirectory(prefix='tb-css-idle-') as temp,
          fixture(('127.0.0.1', 0)) as site,
          signed_browser(executable, temp) as (window, address)):
        def document(marker):
            for handle, kind in children(window):
                if handle == address or kind != b'edit' or not ui.IsWindowVisible(handle):
                    continue
                buf = ct.create_unicode_buffer(2048)
                ui.SendMessageW(handle, 13, len(buf), ct.cast(buf, ct.c_void_p))
                if marker in buf.value:
                    return handle, buf.value

        observed = []
        for path in CASES:
            started = monotonic()
            nav(window, address, f'http://127.0.0.1:{site.server_port}{path}')
            reader, text = until(lambda: document(f'{path} - {TAIL}'), 16)
            elapsed = monotonic() - started
            observed.append(round(elapsed, 2))
            if path == '/recovery':
                assert KEPT in text and AFTER not in text and 'Early styles apply' not in text, (text, site.hits)
                left = send(reader, 0xd6, text.index('File list'), 0)
                right = send(reader, 0xd6, text.index('Side details'), 0)
                assert left >= 0 and right == left + 321, (left, right)
                assert 2.2 <= elapsed < 7.5, elapsed
            elif path == '/progressing':
                assert TRICKLE not in text and elapsed >= 3, (text, elapsed)
            elif path=='/budget':
                assert 7.4 <= elapsed < 12 and site.hits['/wait-4.css'] == 1, (elapsed, site.hits)
            elif path=='/truncation':
                assert CUT in text and TAIL_RULE not in text
            elif path=='/contention':
                assert PARTIAL in text and (TAIL_RULE in text)==baseline, (text, site.hits)
                left = send(reader, 0xd6, text.index('Late left'), 0)
                right = send(reader, 0xd6, text.index('Late right'), 0)
                assert (right==left+321)==(not baseline), (left, right)
        assert site.hits == expected_hits(baseline), site.hits
        print(f'PASS {"old budget starvation reproduced" if baseline else "later sheet survives contention"}:', observed, 'seconds')


def expected_hits(baseline):
    return Counter((*CASES, '/early.css', '/stalled-body.css', '/later.css', '/trickle.css',
                    *(f'/wait-{i}.css' for i in range(1, 5)), '/truncated.css', '/fast-tail.css',
                    '/long-tail.css', *([] if baseline else ['/fast-tail.css'])))


def check_guest(exe, baseline):
    import re
    import sys
    from time import sleep
    from PIL import Image, ImageChops
    root = Path(__file__).resolve().parents[1]
    sys.path.insert(0, str(root / 'tools/auto_debug'))
    from server import Coordinator, Handler, PUBLISHER, atomic_text, queue
    bind, device = '192.168.64.1', 'win98-vm'
    home = root / 'build/auto-debug-vm-acceptance'
    with (fixture((bind, 0)) as site, Coordinator((bind, 8089), home) as coordinator,
          TemporaryDirectory(prefix='tb-css-idle-guest-') as temp):
        Thread(target=coordinator.serve_forever, daemon=True).start()
        job = None
        try:
            script = Path(temp) / 'sheet-budget.tbs'
            script.write_text(guest_script(f'http://{bind}:{site.server_port}', baseline), encoding='ascii')
            job = Handler.find_job(home / device, queue(home, device, Path(exe).resolve(), script, PUBLISHER, 8))
            print(job, flush=True)
            result = job / 'result'
            deadline = monotonic() + 125
            while not (result / 'AGENT.LOG').is_file():
                if monotonic() >= deadline:
                    raise TimeoutError(job)
                sleep(.25)
            log = (result / 'DEBUG.LOG').read_text(errors='replace')
            print(log, end='')
            assert (result / 'AGENT.LOG').read_text().splitlines() == ['state=exited', 'exit=0']
            assert site.hits == expected_hits(baseline), site.hits
            assert 'CSS truncated.css: Incomplete response body' in log
            if not baseline:
                assert 'CSS long-tail.css: stylesheet time slice exhausted' in log
                assert 'CSS wait-4.css: shared stylesheet wait budget exhausted' in log
            probes = [line.split('layout-probe ', 1)[1] for line in log.splitlines()
                      if 'layout-probe Late ' in line]
            assert len(probes)==4 and probes[:2]==probes[2:], probes
            x = [int(re.search(r' x=(\d+) ', p)[1]) for p in probes[:2]]
            assert (x[1] == x[0] + 321) == (not baseline), probes
            shots = [next(result.glob(f'*-{label}.bmp')) for label in ('contention', 'returned')]
            with Image.open(shots[0]) as a, Image.open(shots[1]) as b:
                assert not ImageChops.difference(a.convert('RGB'), b.convert('RGB')).crop((24, 100, 1000, 718)).getbbox()
            print('PASS: request counts, late columns, actual truncation, stable Back; baseline=', baseline)
        finally:
            if job is not None and not (job / 'result/AGENT.LOG').is_file():
                atomic_text(job / 'cancel', 'cancel\n')
            coordinator.shutdown()


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('exe', nargs='?')
    parser.add_argument('--bind')
    parser.add_argument('--port', type=int, default=8084)
    parser.add_argument('--script', type=Path)
    parser.add_argument('--baseline', action='store_true')
    parser.add_argument('--guest', action='store_true')
    args = parser.parse_args()
    if args.exe and args.guest:
        check_guest(args.exe, args.baseline)
    elif args.exe:
        check(args.exe, args.baseline)
    elif args.bind and args.script:
        with fixture((args.bind, args.port)) as site:
            base = f'http://{args.bind}:{site.server_port}'
            args.script.write_text(guest_script(base, args.baseline), encoding='ascii')
            print('READY', base, flush=True)
            try:
                site.stop.wait()
            except KeyboardInterrupt:
                print(site.hits)
    else:
        parser.error('provide the browser EXE filename, or use --bind and --script for the guest fixture')
