"""Viewport-only small image recovery with empty or occupied surfaces."""
import argparse
from pathlib import Path
import re
import time

from PIL import Image, ImageChops
from table_row_boundaries_autodebug import execute, Origin

GOOD = b'<svg xmlns="http://www.w3.org/2000/svg" width="95" height="95"><rect width="95" height="95" fill="#16be67"/></svg>'
BAD = b'<svg xmlns="http://www.w3.org/2000/svg" width="95" height="95"><unknown/></svg>'
START = b'<h1>Picture recovery probe</h1>' + b''.join(
    f'<img src="/bad{i}.svg" alt="Bad image number {i}">'.encode() for i in range(4))
SPACER = b'<p>Text before the late section</p>' * 28
BODY = (START + SPACER + b'<h2>Late section begins</h2><p>Native reading anchor</p>'
        b'<img src="/near.svg" alt="Near image replacement text">'
        b'<p><a href="/next">Leave the image article</a></p>'
        + SPACER + b'<h2>Unvisited section</h2><img src="/far.svg" alt="Far image replacement text">')
PAGES = {'/page': BODY, **{f'/bad{i}.svg': (BAD, 'image/svg+xml') for i in range(4)},
         '/near.svg': (GOOD, 'image/svg+xml'), '/far.svg': (GOOD, 'image/svg+xml'),
         '/next': b'<h1>New page after images</h1>'}
SCRIPT = '''TBDEBUG 1
ON_FAILURE_SHOT unavailable
OPEN {base}/page
WAIT COMPLETE 15000
LOG first-screen
ASSERT_VISIBLE "Bad image number 0"
ASSERT_TEXT "Near image replacement text"
SHOT initial
JUMP "Late section begins"
ASSERT_VISIBLE "Native reading anchor"
WAIT ABSENT 10000 "Near image replacement text"
LOG after-picture
ASSERT_VISIBLE "Native reading anchor"
ASSERT_TEXT "Far image replacement text"
SHOT loaded
CLICK_TEXT "Leave the image article"
WAIT COMPLETE 10000
ASSERT_VISIBLE "New page after images"
BACK
WAIT COMPLETE 10000
ASSERT_ABSENT "Near image replacement text"
ASSERT_VISIBLE "Native reading anchor"
SHOT returned
EXIT
'''
CANCEL = SCRIPT.split('WAIT ABSENT', 1)[0] + '''LOG task-begun
ASSERT_VISIBLE "Native reading anchor"
OPEN {base}/next
WAIT COMPLETE 10000
ASSERT_VISIBLE "New page after images"
ASSERT_ABSENT "Native reading anchor"
SHOT next
EXIT
'''
BASELINE = SCRIPT.split('WAIT ABSENT', 1)[0] + ('ASSERT_VISIBLE "Near image replacement text"\n' * 8) + 'SHOT loaded\nEXIT\n'


class PolicyOrigin(Origin):
    def end_headers(self):
        if self.path == '/page':
            self.send_header('Content-Security-Policy', "img-src 'self'")
        super().end_headers()


class NoHistoryOrigin(Origin):
    def end_headers(self):
        if self.path == '/near.svg':
            self.send_header('Cache-Control', 'no-store')
        super().end_headers()


class SlowImage(Origin):
    def do_GET(self):
        if self.path == '/near.svg':
            # Record the request before holding back its body. Cancelling it
            # must not delay the next navigation until this sleep finishes.
            self.server.hits[self.path] += 1
            self.send_response(200)
            self.send_header('Content-Type', 'image/svg+xml')
            self.send_header('Content-Length', str(len(GOOD)))
            self.end_headers()
            time.sleep(2.5)
            try:
                self.wfile.write(GOOD)
            except OSError:
                pass
        else:
            super().do_GET()


def frame(result, label):
    with Image.open(next(result.glob(f'*-{label}.bmp'))) as img:
        return img.convert('RGB').crop((24, 100, 996, 718))


def green(image):
    return sum(pixel == (22, 190, 103) for pixel in image.getdata())


def assess(log, result):
    assert 'LATE' not in log.split('layout-probe Native reading anchor', 1)[0]
    assert 'LATE near.svg: decoded' in log and log.count('late-picture mark=') == 1
    assert 'flow-fallback' not in log and 'native-fallback' not in log
    coords = re.findall(r'layout-probe Native reading anchor .*? x=(\d+) y=(\d+) visible=1', log)
    assert len(coords) == 3 and len(set(coords)) == 1, coords
    assert green(frame(result, 'initial')) == 0
    loaded, restored = frame(result, 'loaded'), frame(result, 'returned')
    assert green(loaded) == 95*95
    assert ImageChops.difference(loaded, restored).getbbox() is None
    print('PASS: exactly one viewport GET, complete 95x95 pixels, stable reading anchor and identical Back pixels')


def baseline(log, result):
    assert 'near.svg: request budget exhausted' in log and green(frame(result, 'loaded')) == 0
    print('Reproduced: image remains absent after scrolling')


def cancel(log, result):
    assert 'late-picture mark=' not in log and not green(frame(result, 'next'))
    started = int(re.search(r'^(\d+) ms .*task-begun line', log, re.M)[1])
    visible = int(re.search(r'^(\d+) ms .*layout-probe New page after images', log, re.M)[1])
    assert visible-started<2500, (started, visible)
    print(f'PASS: slow viewport GET cancelled; next page visible {visible-started} ms after the pre-navigation marker')


if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('exe', type=Path)
    p.add_argument('--guest', action='store_true')
    p.add_argument('--baseline', action='store_true')
    p.add_argument('--cancel', action='store_true')
    p.add_argument('--packed', action='store_true')
    p.add_argument('--policy', action='store_true')
    p.add_argument('--no-history', action='store_true')
    p.add_argument('--selected', action='store_true')
    a = p.parse_args()
    expect = {path: 1 for path in ('/page', *(f'/bad{i}.svg' for i in range(4)))}
    if not a.baseline:
        expect.update({'/near.svg': 1, '/next': 1})
    pages = PAGES
    script = BASELINE if a.baseline else CANCEL if a.cancel else SCRIPT
    check = baseline if a.baseline else cancel if a.cancel else assess
    origin = SlowImage if a.cancel else Origin
    if a.packed:
        pages = dict(PAGES)
        for i, (width, height) in enumerate(((608, 240), (70, 70), (70, 70), (70, 70))):
            svg = (f'<svg xmlns="http://www.w3.org/2000/svg" width="{width}" height="{height}">'
                   f'<rect width="{width}" height="{height}" fill="#c1231a"/></svg>')
            pages[f'/bad{i}.svg'] = (svg.encode(), 'image/svg+xml')
        script = script.replace('ASSERT_VISIBLE "Bad image number 0"', 'ASSERT_ABSENT "Bad image number 0"')
        script = script.replace('SHOT returned\nEXIT', 'SHOT returned\nJUMP "Picture recovery probe"\nSHOT top-returned\nEXIT')

        def check(log, result):
            assert all(f'IMG bad{i}.svg: decoded' in log for i in range(4)), log
            if a.baseline:
                assert 'near.svg: surface budget exhausted' in log and not green(frame(result, 'loaded'))
                print('Reproduced: all four surfaces occupied and viewport image absent')
                return
            assess(log, result)
            assert re.search(r'late-picture mark=\d+ surface=1 width=95 height=95', log), log

            def originals(image):
                return bytes(pixel == (193, 35, 26) for pixel in image.getdata())

            initial, returned = frame(result, 'initial'), frame(result, 'top-returned')
            mask = originals(initial)
            assert mask.count(1) == 608*240 + 3*70*70
            assert mask == originals(returned)
            print('PASS: all four surfaces occupied; skip full surface and preserve original pixels')
    if a.selected:
        script = script.replace('WAIT ABSENT 10000 "Near image replacement text"',
            'LOG started\nDRAG_READER 1 80 145 80\n' + 'ASSERT_SELECTED "Native"\n'*45 +
            'ASSERT_VISIBLE "Near image replacement text"\nLOG held-selection\n'
            'CLICK_READER 3 80\nWAIT ABSENT 10000 "Near image replacement text"')
        origin = SlowImage
        def check(log, result):
            held = log.index('held-selection line')
            assert held < log.index('resource LATE near.svg: decoded') < log.index('late-picture mark=')
            assess(log, result)
            print('PASS: completed image accepted only after a live selection is cleared')
    if a.no_history:
        script = script.replace('ASSERT_ABSENT "Near image replacement text"',
            'WAIT ABSENT 10000 "Near image replacement text"')
        expect = {path: 1 if path == '/next' else 2 for path in expect}
        origin = NoHistoryOrigin
        def check(log, result):
            assert log.count('late-picture mark=') == 2
            loaded, back = frame(result, 'loaded'), frame(result, 'returned')
            assert green(loaded) == green(back) == 95*95
            assert ImageChops.difference(loaded, back).getbbox() is None
            print('PASS: no-store image is not retained in Back snapshot; revisiting refetches document and image')
    if a.policy:
        # External target would be admissible as a passive HTTPS image without
        # img-src. Its reserved name must never reach DNS or transport.
        pages = dict(PAGES, **{'/page': BODY.replace(b'<img src="/near.svg"',
            b'<img src="https://late-picture.invalid/blocked.svg" alt="Policy fallback remains">'
            b'<img src="/near.svg"')})
        script = script.replace('ASSERT_TEXT "Far image replacement text"',
            'ASSERT_VISIBLE "Policy fallback remains"\nASSERT_TEXT "Far image replacement text"')
        origin = PolicyOrigin
        def check(log, result):
            assert 'LATE blocked.svg: invalid URL or policy denied (0 bytes)' in log
            assess(log, result)
    execute(a.exe, a.guest, pages, script, expect, check, 'late-picture', origin=origin)
