"""Check native three-column placement, visual rows and source-order interaction."""
import argparse
from pathlib import Path
import re

from PIL import ImageChops
from flex_align_content_wpt_pixels import BODY, bounds
from flex_wrap_wpt_pixels import read
from table_row_boundaries_autodebug import execute


CSS = '''<!doctype html><style>
.g {display:grid;grid-template-columns:100px 120px 99px;gap:7px 11px}
.g>div {padding:7px 9px 11px 13px;font-size:16px;line-height:30px;color:#000}
.a {grid-area:1/1/2/2;grid-column:2/3;background:#ff8080}
.b {grid-row:1!important;grid-area:2/3/3/4;background:#80ff80}
.c {grid-column:1;grid-area:2/3!important;background:#8080ff}
.d {grid-area:1/1;background:#ffff80}
.e {background:#ff80ff}
.empty {grid-area:3/2;background:#80ffff}
.narrow {width:225px}
.span .a {grid-area:1/2/2/4}
</style>'''
LINES_CSS = '''<style>
.g {--far:4;--area:2/2/3/4;--invalid:0/2}
.a {grid-area:var(--area);grid-row-start:1;grid-row-end:2;grid-column-end:3}
.b {grid-column-start:3;grid-column-end:var(--far);grid-row-end:2}
.c {grid-row-start:2!important;grid-area:1/3/3/4!important;grid-row-start:2!important;grid-row-end:3!important}
.d {grid-area:1/1/2/2;grid-column-end:0;grid-row:2/1}
.e {grid-area:var(--invalid)}
.empty {grid-row-end:4;grid-column-start:2;grid-column-end:3}
.span .a {grid-column-end:4!important}
</style>'''
ITEMS = '''<div class=a>Alpha item</div><div class=b><a href=/next>Bravo link</a></div>
<div class=c>Charlie</div><div class=d>DeltaMark DeltaMark</div>
<div class=e>Echo item</div><div class=empty></div>'''
PAGES = {f'/{page}': (CSS+f'<div class="g {page}">'+ITEMS+'</div><div>After the grid</div>').encode()
         for page in ('normal', 'narrow', 'span')}
PAGES['/next'] = b'<!doctype html><h1>Destination page</h1>'

SCRIPT = '''TBDEBUG 1
ON_FAILURE_SHOT failed
OPEN {base}/normal
WAIT COMPLETE 15000
LOG grid-normal
ASSERT_VISIBLE "Alpha item"
ASSERT_VISIBLE "Bravo link"
ASSERT_VISIBLE "Charlie"
ASSERT_VISIBLE "DeltaMark"
ASSERT_VISIBLE "Echo item"
ASSERT_VISIBLE "After the grid"
SHOT initial
CLICK_READER 235 12
ASSERT_VISIBLE "Bravo link"
DRAG_READER 123 12 310 96
ASSERT_SELECTED "Bravo link"
CLICK_TEXT "Bravo link"
WAIT COMPLETE 15000
ASSERT_VISIBLE "Destination page"
BACK
WAIT COMPLETE 15000
SHOT returned
OPEN {base}/narrow
WAIT COMPLETE 15000
LOG grid-narrow
ASSERT_VISIBLE "Alpha item"
ASSERT_VISIBLE "Bravo link"
ASSERT_VISIBLE "Charlie"
ASSERT_VISIBLE "After the grid"
OPEN {base}/span
WAIT COMPLETE 15000
LOG grid-span
ASSERT_VISIBLE "Alpha item"
ASSERT_VISIBLE "Bravo link"
ASSERT_VISIBLE "Charlie"
ASSERT_VISIBLE "After the grid"
EXIT
'''


def assess(log, result):
    assert 'native-fallback' not in log and 'flow-fallback' not in log, log
    phases = re.split(r'grid-(?:normal|narrow|span) line', log)[1:]
    def points(phase):
        return {label: (int(x), int(y)) for label, x, y in re.findall(
            r'layout-probe (.*?) rows=.*? x=(\d+) y=(\d+) visible=1$', phase, re.M)}

    p = points(phases[0])
    left = p['After the grid'][0]
    expected = {'Alpha item': (left+124, 7), 'Bravo link': (left+255, 7), 'Charlie': (left+255, 92),
                'DeltaMark': (left+13, 7), 'Echo item': (left+13, 92), 'After the grid': (left, 158)}
    assert all(p.get(label) == point for label, point in expected.items()), p
    for phase in phases[1:]:
        p = points(phase)
        trio = [p[label] for label in ('Alpha item', 'Bravo link', 'Charlie')]
        assert len({x for x, _ in trio}) == 1 and trio[0][1] < trio[1][1] < trio[2][1], p
    before, back = [read(result, label).crop(BODY) for label in ('initial', 'returned')]
    assert not ImageChops.difference(before, back).getbbox(), 'Back changed content pixels'
    colors = [(255, 128, 128), (128, 255, 128), (128, 128, 255),
              (255, 255, 128), (255, 128, 255), (128, 255, 255)]
    a, b, c, d, e, empty = [bounds(before, color) for color in colors]
    x, y = d[:2]
    assert [a, b, c, d, e, empty] == [(x+111, y, x+231, y+78), (x+242, y, x+341, y+78),
        (x+242, y+85, x+341, y+133), (x, y, x+100, y+78), (x, y+85, x+100, y+133),
        (x+111, y+140, x+231, y+158)]
    print('PASS three-column source offsets, padding, natural rows, narrow/span fallback, hit testing and Back')


if __name__ == '__main__':
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('exe', type=Path)
    cli.add_argument('--guest', action='store_true')
    cli.add_argument('--longhands', action='store_true')
    args = cli.parse_args()
    pages = PAGES
    if args.longhands:
        pages = {route: (data.replace(CSS.encode(), (CSS+LINES_CSS).encode(), 1) if route != '/next' else data)
                 for route, data in PAGES.items()}
    execute(args.exe, args.guest, pages, SCRIPT, dict.fromkeys(pages, 1), assess, 'grid-lines-desktop' if args.longhands else 'grid-area-desktop')
