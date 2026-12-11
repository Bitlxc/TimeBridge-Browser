"""Replay archived Python documentation and exercise two actual sidebar links."""
import argparse
from pathlib import Path
import re

from PIL import Image, ImageChops

from table_row_boundaries_autodebug import ROOT, execute

ASSETS = {
    '/3/_static/pygments.css?v=b86133f3': ('sidebar-pygments.css', 'text/css'),
    '/3/_static/classic.css?v=234b1a7c': ('sidebar-classic.css', 'text/css'),
    '/3/_static/basic.css': ('sidebar-basic.css', 'text/css'),
    '/3/_static/pydoctheme.css?v=48df1187': ('sidebar-theme.css', 'text/css'),
    '/3/_static/py.svg': ('sidebar-py.svg', 'image/svg+xml'),
}
FIRST = '''TBDEBUG 1
ON_FAILURE_SHOT unavailable
OPEN {base}/3/library/shlex.html
WAIT FIRST_PAINT 50000
ASSERT_VISIBLE "Simple lexical analysis"
WAIT COMPLETE 20000
ASSERT_VISIBLE "Table of Contents"
SHOT first
'''
# Click the visible sidebar text before probing the first source match,
# which is the article heading.
ANCHOR = '''CLICK_TEXT "Parsing Rules"
WAIT COMPLETE 15000
ASSERT_VISIBLE "Parsing Rules"
BACK
WAIT COMPLETE 15000
ASSERT_VISIBLE "Table of Contents"
SHOT after_anchor
'''
CONTENTS = '''CLICK_TEXT "Table of Contents"
WAIT COMPLETE 15000
ASSERT_VISIBLE "Python contents destination"
BACK
WAIT COMPLETE 15000
ASSERT_VISIBLE "Table of Contents"
SHOT returned
EXIT
'''


def assess(log, result, guest, origin=False):
    points = {}
    for name, top, x in re.findall(
        r'layout-probe (.*?) rows=\d+ pending=\d+ top=(\d+) line=\d+ x=(\d+) y=\d+ visible=1', log
    ):
        points[name] = (int(top), int(x))
    if origin:
        assert points['Python Documentation contents'][1] >= 0, points
    if guest:
        assert points['Table of Contents'][1] < points['Simple lexical analysis'][1], points
        assert points['Parsing Rules'][0] > 0, points
    def frame(suffix):
        path, = result.glob(f'*-{suffix}.bmp')
        with Image.open(path) as img:
            return img.convert('RGB').crop((0, 90, 1024, 736))
    first = frame('first')
    for shot in ('after_anchor', 'returned') if guest else ('returned',):
        assert ImageChops.difference(first, frame(shot)).getbbox() is None, shot
    print('PASS sidebar navigation and Back pixels', points, flush=True)


def run(exe, fixture, guest, origin=False):
    if origin:
        first = FIRST.replace('{base}', 'https://docs.python.org')
        contents = CONTENTS.replace('Python contents destination', 'Python Documentation contents')
        execute(exe, True, {}, first + ANCHOR + contents, {},
                lambda log, result: assess(log, result, True, True), 'sidebar-link-shlex-origin')
        return
    pages = {key: ((fixture / filename).read_bytes(), mime) for key, (filename, mime) in ASSETS.items()}
    pages['/3/library/shlex.html'] = (fixture / 'sidebar-shlex.html').read_bytes()
    pages['/3/contents.html'] = b'<h1>Python contents destination</h1>'
    execute(exe, guest, pages, FIRST + (ANCHOR if guest else '') + CONTENTS, dict.fromkeys(pages, 1),
            lambda log, result: assess(log, result, guest), 'sidebar-link-shlex')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('exe', type=Path)
    parser.add_argument('--fixture', type=Path, default=ROOT / 'build')
    parser.add_argument('--guest', action='store_true')
    parser.add_argument('--origin', action='store_true', help='test direct HTTPS in the Win98 guest')
    args = parser.parse_args()
    run(args.exe, args.fixture, args.guest, args.origin)
