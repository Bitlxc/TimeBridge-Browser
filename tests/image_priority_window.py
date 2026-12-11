"""Verify article image request ranking without changing document order or caps."""
import argparse
from contextlib import contextmanager
import ctypes as ct
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from io import BytesIO
from pathlib import Path
import sys
from tempfile import TemporaryDirectory
from threading import Event, Thread
from time import monotonic, sleep

from PIL import Image, ImageGrab
from search_home_window import children, nav, signed_browser, ui, until

SHOT = '/capture.PNG?version=2.svg'
NEUTRAL = '/content?masked=cover.png'
LARGE = '/frame'
OPAQUE = '/label/1?masked=badge.png'
TINY = '/label.png'
SVG = '/alternative.SvG?variant=.jpeg'
CHROME = ('/nav-prev.png', '/nav-next.png', '/cell.png', '/styled-cell.png')
FIGURES = ('/crop-1.png', '/crop-2.png', '/crop-3.png', '/crop-4.png')
FIGURE_COLORS = ((85, 191, 42), (178, 35, 132), (77, 104, 201), (221, 133, 46))
PICS = {
    **dict(zip(CHROME, [((114, 133, 148), (38, 23))]*4)),
    **{path: (color, (91, 28)) for path, color in zip(FIGURES, FIGURE_COLORS)},
    SHOT: ((35, 174, 122), (170, 59)),
    NEUTRAL: ((207, 97, 42), (53, 35)),
    LARGE: ((42, 123, 216), (155, 65)),
    TINY: ((146, 64, 175), (82, 18)),
    # Deliberate URI/MIME mismatch: ordering never replaces MIME and decode.
    SVG: ((203, 52, 99), (70, 36)),
}
PAGES = {
    '/chrome': f'<body><nav><a href="/target"><img src="{CHROME[0]}" alt="Read previous"></a>'
    f'<a href="/target"><img src="{CHROME[1]}" alt="Read next"></a></nav>'
    f'<table><tr><td width=25><span><img src="{CHROME[2]}" alt="Small table notice"></span></td>'
    f'<td style="width:2rem"><span><img src="{CHROME[3]}" alt="Small styled notice"></span></td></tr></table>'
    + ''.join(f'<p><img src="{url}" alt="Illustration {i}"></p>' for i, url in enumerate(FIGURES, 1))
    + '<p>Navigation pressure footer</p></body>',
    '/target': '<p>Linked fallback reached</p>',
    '/pressure': f'''<body><p>Picture scheduling test</p>
    <img src="{TINY}" width="82" height="18" alt="Short decorative label">
    <img src="{NEUTRAL}" alt="First body illustration">
    <img src="{OPAQUE}" alt="Status label">
    <img src="/label/2" alt="Status label two">
    <img src="{SVG}" alt="Vector lookalike">
    <img src="{SHOT}" alt="Screenshot caption">
    <img src="{LARGE}" width="155" height="65" alt="Large feature illustration">
    <p>Pressure page footer</p></body>''',
    '/ordinary': f'''<body><p>Ordinary image order</p>
    <img src="{TINY}" width="82" height="18" alt="Decorative label">
    <img src="{SVG}" alt="Compatible response despite name">
    <img src="{SHOT}" alt="First screenshot copy">
    <img src="{SHOT}" alt="Second screenshot copy">
    <p>Ordinary page footer</p></body>''',
    '/crowded': f'''<body><p>Distinct picture selection</p>
    <img src="{SHOT}"><img src="{SHOT}"><img src="{SHOT}" width="110"><img src="{SHOT}">
    <img src="{NEUTRAL}"><img src="{LARGE}" width="155" height="65"><img src="{TINY}" width="82" height="18">
    <p>Crowded page footer</p></body>''',
    '/spare': f'''<body><p>Reuse spare positions</p>
    <img src="{SHOT}" alt="First copy"><img src="{SHOT}" alt="Second copy"><img src="{SVG}" alt="Different source">
    <img src="{SHOT}" alt="Third copy"><img src="/label/2" alt="Unreadable source">
    <p>Spare page footer</p></body>''',
}
CASES = (
    ('/pressure', 'Pressure page footer', (SHOT, LARGE, NEUTRAL, OPAQUE)),
    ('/ordinary', 'Ordinary page footer', (TINY, SVG, SHOT)),
    ('/crowded', 'Crowded page footer', (SHOT, LARGE, NEUTRAL, TINY)),
    ('/spare', 'Spare page footer', (SHOT, '/label/2', SVG)),
    ('/chrome', 'Navigation pressure footer', FIGURES),
)
EXPECTED = [path for page, _, requests in CASES for path in (page, *requests)] + ['/target']


def png(color, size):
    with BytesIO() as out:
        Image.new('RGB', size, color).save(out, format='PNG')
        return out.getvalue()


class Origin(BaseHTTPRequestHandler):
    def log_message(self, *_):
        pass

    def do_GET(self):
        self.server.requests.append(self.path)
        if self.path in PAGES:
            body, mime = PAGES[self.path].encode(), 'text/html; charset=utf-8'
        elif self.path in PICS:
            body, mime = png(*PICS[self.path]), 'image/png'
        else:
            body, mime = b'<svg xmlns="http://www.w3.org/2000/svg"><text>Unsupported label</text></svg>', 'image/svg+xml'
        self.send_response(200)
        self.send_header('Content-Type', mime)
        self.send_header('Content-Length', str(len(body)))
        self.end_headers()
        self.wfile.write(body)


@contextmanager
def fixture(address):
    with ThreadingHTTPServer(address, Origin) as site:
        site.requests = []
        Thread(target=site.serve_forever, daemon=True).start()
        try:
            yield site
        finally:
            site.shutdown()


def guest_script(base):
    return f'''TBDEBUG 1
ON_FAILURE_SHOT failure
OPEN {base}/pressure
WAIT COMPLETE 15000
ASSERT_ABSENT "Screenshot caption"
ASSERT_ABSENT "Large feature illustration"
ASSERT_VISIBLE "Short decorative label"
LOG pressure
SHOT pressure
OPEN {base}/ordinary
WAIT COMPLETE 15000
ASSERT_ABSENT "Compatible response despite name"
ASSERT_ABSENT "Second screenshot copy"
LOG ordinary
SHOT ordinary
BACK
WAIT COMPLETE 15000
ASSERT_ABSENT "Screenshot caption"
SHOT restored
OPEN {base}/crowded
WAIT COMPLETE 15000
ASSERT_VISIBLE "Crowded page footer"
SHOT crowded
OPEN {base}/spare
WAIT COMPLETE 15000
ASSERT_VISIBLE "Spare page footer"
ASSERT_ABSENT "First copy"
ASSERT_VISIBLE "Unreadable source"
SHOT spare
OPEN {base}/chrome
WAIT COMPLETE 15000
ASSERT_VISIBLE "Read previous"
ASSERT_TEXT "Small table notice"
ASSERT_TEXT "Small styled notice"
ASSERT_ABSENT "Illustration 1"
ASSERT_ABSENT "Illustration 4"
LOG chrome
SHOT chrome
CLICK_TEXT "Read previous"
WAIT TEXT 15000 "Linked fallback reached"
BACK
WAIT COMPLETE 15000
ASSERT_VISIBLE "Read previous"
SHOT chrome-returned
EXIT
'''


def color_bands(image, expected):
    width, height = image.size
    last, spans = -2, []
    # Adjacent copies need not have a text row between them. Count the full
    # colored heights in addition to recording each band's start.
    data = image.load()
    for y in range(height):
        if sum(data[x,y]==expected for x in range(width))>25:
            if y != last+1:
                spans.append([y,0])
            spans[-1][1] += 1
            last = y
    return spans


def color_y(image, expected):
    return [y for y, _ in color_bands(image, expected)]


def check_paint(image, page):
    if page == '/chrome':
        rows = [color_bands(image, color) for color in FIGURE_COLORS]
        return (all(len(band)==1 and band[0][1]==28 for band in rows) and rows==sorted(rows) and
                not color_y(image, PICS[CHROME[0]][0]))
    if page == '/pressure':
        rows = [color_y(image, PICS[path][0]) for path in (NEUTRAL, SHOT, LARGE)]
        return (all(len(band) == 1 for band in rows) and rows[0] < rows[1] < rows[2] and
                not any(color_y(image, PICS[path][0]) for path in (TINY, SVG)))
    if page == '/ordinary':
        bands = [color_bands(image, PICS[path][0]) for path in (TINY, SVG, SHOT)]
        return (all(len(b)==1 for b in bands) and bands[0]<bands[1]<bands[2] and
                [b[0][1] for b in bands]==[18,36,2*59])
    if page == '/crowded':
        rows = [color_y(image, PICS[path][0]) for path in (SHOT, NEUTRAL, LARGE, TINY)]
        return all(len(band) == 1 for band in rows) and rows == sorted(rows)
    if page == '/spare':
        shots, vector = [color_bands(image, PICS[path][0]) for path in (SHOT, SVG)]
        return (len(shots)==2 and len(vector)==1 and shots[0]<vector[0]<shots[1] and
                [b[1] for b in shots]==[2*59,59] and vector[0][1]==36)
    raise ValueError(page)


def check(exe, baseline=False):
    with (TemporaryDirectory(prefix='tb-image-priority-') as temp,
          fixture(('127.0.0.1', 0)) as site,
          signed_browser(exe, temp) as (window, address)):
        base = f'http://127.0.0.1:{site.server_port}'

        def reader(marker):
            for handle, kind in children(window):
                if kind == b'edit' and handle != address and ui.IsWindowVisible(handle):
                    buf = ct.create_unicode_buffer(4096)
                    ui.SendMessageW(handle, 13, len(buf), ct.cast(buf, ct.c_void_p))
                    if marker in buf.value:
                        return handle

        timings = []
        for page, marker, hits in CASES:
            before = len(site.requests)
            started = monotonic()
            nav(window, address, base + page)
            edit = until(lambda: reader(marker), 12)
            timings.append(round(monotonic() - started, 3))
            actual = site.requests[before:]
            if baseline and page == '/chrome':
                assert actual == [page, *CHROME], actual
                assert not any(color_y(ImageGrab.grab(window=edit).convert('RGB'), color) for color in FIGURE_COLORS)
                continue
            assert actual == [page, *hits], (page, actual)
            try:
                until(lambda: check_paint(ImageGrab.grab(window=edit).convert('RGB'), page), 4)
            except AssertionError as exc:
                frame = ImageGrab.grab(window=edit).convert('RGB')
                rows = {path: color_y(frame, color) for path, (color, _) in PICS.items()}
                raise AssertionError((page, rows)) from exc
        label = 'old: four icons displace figures' if baseline else 'new: four figures chosen ahead of icons'
        print(f'PASS: {label}; four requests at most, document order, distinct pictures and spare copies:', timings)


def verify_guest(folder):
    def open_shot(label):
        path, = folder.glob(f'*-{label}.bmp')
        return Image.open(path).convert('RGB')

    assert (folder / 'AGENT.LOG').read_text().splitlines() == ['state=exited', 'exit=0']
    expected = ['status=ok', f'line={len(guest_script("http://fixture").splitlines())}', 'screenshots=7']
    assert (folder / 'RESULT.TXT').read_text().splitlines() == expected
    frames = {label: open_shot(label).crop((32, 108, 992, 696))
              for label in ('pressure', 'ordinary', 'restored', 'crowded', 'spare', 'chrome', 'chrome-returned')}
    for page, _, _ in CASES:
        assert check_paint(frames[page[1:]], page), page
    assert frames['restored'].tobytes() == frames['pressure'].tobytes(), 'Back changed the article picture layout'
    assert frames['chrome-returned'].tobytes() == frames['chrome'].tobytes(), 'Back changed the crowded image layout'
    print('PASS: Win98 screenshots prove distinct images, surplus copies, source order and identical Back')


def check_guest(exe):
    root = Path(__file__).resolve().parents[1]
    sys.path.insert(0, str(root / 'tools/auto_debug'))
    from server import Coordinator, Handler, PUBLISHER, atomic_text, queue

    bind = '192.168.64.1'
    home = root / 'build/auto-debug-vm-acceptance'
    with (fixture((bind, 0)) as site, Coordinator((bind, 8089), home) as coordinator,
          TemporaryDirectory(prefix='tb-guest-image-priority-') as temp):
        Thread(target=coordinator.serve_forever, daemon=True).start()
        job = None
        try:
            script = Path(temp) / 'picture-priority.tbs'
            script.write_text(guest_script(f'http://{bind}:{site.server_port}'), encoding='ascii')
            device = 'win98-vm'
            job = Handler.find_job(home / device, queue(home, device, Path(exe).resolve(), script, PUBLISHER, 8))
            print(job, flush=True)
            result = job / 'result'
            deadline = monotonic() + 90
            while not (result / 'AGENT.LOG').is_file():
                if monotonic() >= deadline:
                    raise TimeoutError(job)
                sleep(.2)
            assert site.requests == EXPECTED, site.requests
            verify_guest(result)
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
    parser.add_argument('--result', type=Path)
    parser.add_argument('--guest', action='store_true')
    parser.add_argument('--baseline', action='store_true', help='desktop proof of the old four-icon failure')
    args = parser.parse_args()
    if args.guest:
        if not args.exe:
            parser.error('--guest requires the signed AutoDebug EXE path')
        check_guest(args.exe)
    elif args.exe:
        check(args.exe, args.baseline)
    elif args.result:
        verify_guest(args.result)
    elif args.bind and args.script:
        with fixture((args.bind, args.port)) as site:
            base = f'http://{args.bind}:{site.server_port}'
            args.script.write_text(guest_script(base), encoding='ascii')
            print('READY', base, flush=True)
            try:
                Event().wait()
            except KeyboardInterrupt:
                print('GET', site.requests, 'expected sequence:', site.requests == EXPECTED)
    else:
        parser.error('provide an EXE filename, --result, or --bind and --script for the guest fixture')
