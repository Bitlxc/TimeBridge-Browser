"""Check the navigation rail on a long Python documentation preview."""
import argparse
from pathlib import Path
import re

from PIL import Image, ImageChops

from python_sidebar_autodebug import ASSETS
from table_row_boundaries_autodebug import ROOT, execute

ORIGIN = 'https://docs.python.org'
REPLAY_PATH = '/3/library/argparse.html'
REPLAY_DESTINATION = 'Linked catalogue arrived'
PUBLIC_DESTINATION = 'Python Documentation contents'
EXTERNAL_LINK = '''CLICK_TEXT "Table of Contents"
WAIT COMPLETE 20000
ASSERT_VISIBLE "{destination}"
BACK
WAIT COMPLETE 20000
ASSERT_VISIBLE "Table of Contents"
SHOT returned_catalogue
EXIT
'''
FIRST_PROBE = '''TBDEBUG 1
ON_FAILURE_SHOT unavailable
OPEN {base}/3/library/argparse.html
WAIT FIRST_PAINT 50000
LOG argparse-first
ASSERT_VISIBLE "Parser for command-line options"
WAIT COMPLETE 45000
ASSERT_VISIBLE "Parser for command-line options"
'''


def assess(log, result):
    points = {
        name: (int(top), int(x), int(y)) for name, top, x, y in re.findall(
            r'layout-probe (.*?) rows=\d+ pending=\d+ top=(\d+) line=\d+ x=(\d+) y=(\d+) visible=1', log
        )
    }
    assert points['Table of Contents'][1] < 257, points
    assert points['The add_argument() method'][1] < 257, points
    assert points['Define how a single command-line argument should be parsed.'][0] > 0, points

    def frame(name):
        path, = result.glob(f'*-{name}.bmp')
        with Image.open(path) as image:
            return image.convert('RGB').crop((0, 90, 1024, 736))

    for original, returned in [('before', 'returned'), ('first', 'returned_catalogue')]:
        assert ImageChops.difference(frame(original), frame(returned)).getbbox() is None, returned
    print('PASS long preview with clickable left rail and exact Back pixels', points, flush=True)


def run(exe, fixture, origin=False, measure=None):
    if origin:
        pages = {}
        destination = PUBLIC_DESTINATION
    else:
        pages = {url: ((fixture / filename).read_bytes(), mime) for url, (filename, mime) in ASSETS.items()}
        pages[REPLAY_PATH] = (fixture / 'select-doc-argparse.html').read_bytes()
        destination = REPLAY_DESTINATION
    if measure:
        expected = 'ASSERT_ABSENT' if measure == 'baseline' else 'ASSERT_VISIBLE'
        commands = f'{FIRST_PROBE}{expected} "Table of Contents"\nEXIT\n'
        def assess_case(log, result):
            flow = re.search(
                r'flow-first bands=(\d+) bytes=(\d+) ready=(\d+) result=(-?\d+) '
                r'pending=(\d+) rows=(\d+) elapsed=(\d+)', log
            )
            if measure == 'candidate':
                assert flow, 'missing pre-show flow-first diagnostic'
                bands, size, ready, state, pending, rows, elapsed = map(int, flow.groups())
                assert (ready, state, pending) == (1, 1, 1), flow.group(0)
                print(f'FIRST_PAINT flow: {bands=} {size=} {rows=} {elapsed=}ms pending={pending}', flush=True)
            if measure == 'first-paint':
                assert flow, 'missing pre-show flow-first diagnostic'
                bands, size, ready, state, pending, rows, elapsed = map(int, flow.groups())
                assert (ready, state, pending) == (1, 1, 1) and 0 < rows <= 128, flow.group(0)
                assert 'flow-lane-preview ' in log and 'flow-lane-verify match=1 ' in log, log
                assert 'flow-lane-verify match=0 ' not in log, log
                print(f'FIRST_PAINT flow: {bands=} {size=} {rows=} {elapsed=}ms pending={pending}', flush=True)
            print(f'PASS {measure} long preview measurement', flush=True)
    else:
        if not origin:
            pages['/3/contents.html'] = f'<h1>{destination}</h1>'.encode('ascii')
        script = ROOT / 'tests/auto-debug/python-argparse-sidebar-origin.tbs'
        commands = script.read_text(encoding='ascii').removesuffix('EXIT\n')
        commands += EXTERNAL_LINK.format(destination=destination)
        commands = commands.replace(ORIGIN, '{base}')
        assess_case = assess
    if origin:
        commands = commands.replace('{base}', ORIGIN)
    execute(exe, True, pages, commands, dict.fromkeys(pages, 1), assess_case, 'argparse-rail')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('exe', type=Path)
    parser.add_argument('--fixture', type=Path, default=ROOT / 'build')
    parser.add_argument('--origin', action='store_true', help='use public HTTPS in the Win98 guest')
    parser.add_argument('--measure', choices=['baseline', 'candidate', 'first-paint'])
    args = parser.parse_args()
    run(args.exe, args.fixture, args.origin, args.measure)
