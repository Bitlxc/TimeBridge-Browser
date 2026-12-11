"""Run the independently Edge-compared dash fixture in the browser."""
import argparse
from pathlib import Path

from PIL import Image, ImageChops
from guest_public_pages import exact_picture
from table_row_boundaries_autodebug import execute

SVG = Path(__file__).with_name('fixtures').joinpath('dashed-svg.svg').read_bytes()
BAD = b'''<svg xmlns="http://www.w3.org/2000/svg" width="24" height="24">
<rect width="24" height="24" fill="red"/><path d="M1 1H23" fill="none" stroke="blue" stroke-dasharray="3,-2"/></svg>'''
PAGES = {
    '/dashes': b'<h1>Native dash test</h1><img src="/dashed.svg" alt="Dashes unavailable">'
             b'<p><a href="/next">Read the next page</a></p><img src="/invalid.svg" alt="Invalid dash rejected">',
    '/dashed.svg': (SVG, 'image/svg+xml'),
    '/invalid.svg': (BAD, 'image/svg+xml'),
    '/next': b'<h1>Native next page</h1>',
}
SCRIPT = '''TBDEBUG 1
ON_FAILURE_SHOT unavailable
OPEN {base}/dashes
WAIT COMPLETE 15000
LOG native-dash-image
ASSERT_ABSENT "Dashes unavailable"
ASSERT_VISIBLE "Invalid dash rejected"
SHOT initial
CLICK_TEXT "Read the next page"
WAIT COMPLETE 15000
ASSERT_VISIBLE "Native next page"
BACK
WAIT COMPLETE 15000
ASSERT_VISIBLE "Native dash test"
SHOT returned
EXIT
'''


def assess(log, result):
    with Image.open(next(result.glob('*-initial.bmp'))) as initial:
        origin = exact_picture(initial, 204, 128, (33, 90, 156), 16, 13,
                               '134a09aaba81a007cf423e9b8a1934d67d271e3c14fe640e9f4e9ec7f13c5f55')
        assert origin is not None, 'missing exact dash fixture'
        colors = initial.convert('RGB').crop((24, 104, 992, 710))
    with Image.open(next(result.glob('*-returned.bmp'))) as returned:
        assert ImageChops.difference(colors, returned.convert('RGB').crop((24, 104, 992, 710))).getbbox() is None
    assert f'IMG dashed.svg: decoded ({len(SVG)} bytes)' in log and 'IMG invalid.svg: decode failed' in log
    print(f'PASS native dashes at {origin}: complete fixture, malformed image fallback and identical Back pixels')


if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('exe', type=Path)
    p.add_argument('--guest', action='store_true')
    p.add_argument('--baseline', action='store_true')
    a = p.parse_args()
    script, check = SCRIPT, assess
    if a.baseline:
        script = SCRIPT.replace('ASSERT_ABSENT "Dashes unavailable"', 'ASSERT_VISIBLE "Dashes unavailable"')

        def check(log, result):
            assert f'IMG dashed.svg: decode failed ({len(SVG)} bytes)' in log
            print('PASS baseline reproduction: dashed graphic not published; alt retained')

    execute(a.exe, a.guest, PAGES, script, {path: 1 for path in PAGES}, check, 'svg-dash')
