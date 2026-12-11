"""Run the independently Edge-compared elliptical arc fixture in the browser."""
import argparse
from pathlib import Path

from PIL import Image, ImageChops
from guest_public_pages import exact_picture
from table_row_boundaries_autodebug import execute

SVG = Path(__file__).with_name('fixtures').joinpath('elliptic-svg.svg').read_bytes()
BAD = b'''<svg xmlns="http://www.w3.org/2000/svg" width="24" height="24">
<rect width="24" height="24" fill="red"/><path d="M1 1 A4 4 0 2 0 10 10Z"/></svg>'''
PAGES = {
    '/arcs': b'<h1>Native arc test</h1><img src="/elliptic.svg" alt="Arcs unavailable">'
             b'<p><a href="/next">Read the next page</a></p><img src="/invalid.svg" alt="Invalid arc rejected">',
    '/elliptic.svg': (SVG, 'image/svg+xml'),
    '/invalid.svg': (BAD, 'image/svg+xml'),
    '/next': b'<h1>Native next page</h1>',
}
SCRIPT = '''TBDEBUG 1
ON_FAILURE_SHOT unavailable
OPEN {base}/arcs
WAIT COMPLETE 15000
LOG native-arc-image
ASSERT_ABSENT "Arcs unavailable"
ASSERT_VISIBLE "Invalid arc rejected"
SHOT initial
CLICK_TEXT "Read the next page"
WAIT COMPLETE 15000
ASSERT_VISIBLE "Native next page"
BACK
WAIT COMPLETE 15000
ASSERT_VISIBLE "Native arc test"
SHOT returned
EXIT
'''


def assess(log, result):
    with Image.open(next(result.glob('*-initial.bmp'))) as initial:
        # Join the first red column and first red row; not necessarily a red pixel.
        origin = exact_picture(initial, 192, 128, (171, 71, 30), 12, 77,
                               'f81aa15be21e660307cf4d71258d5dc376cb13a2d4d7399dfdcbb5c11136ff47')
        assert origin is not None, 'missing exact arc fixture'
        colors = initial.convert('RGB').crop((24, 104, 992, 710))
    with Image.open(next(result.glob('*-returned.bmp'))) as returned:
        assert ImageChops.difference(colors, returned.convert('RGB').crop((24, 104, 992, 710))).getbbox() is None
    assert f'IMG elliptic.svg: decoded ({len(SVG)} bytes)' in log and 'IMG invalid.svg: decode failed' in log
    print(f'PASS native arcs at {origin}: complete fixture, malformed image fallback and identical Back pixels')


if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('exe', type=Path)
    p.add_argument('--guest', action='store_true')
    a = p.parse_args()
    execute(a.exe, a.guest, PAGES, SCRIPT, {path: 1 for path in PAGES}, assess, 'svg-arc')
