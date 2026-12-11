"""Check a spanning Grid cell whose wrapped link crosses a row boundary."""
import argparse
from pathlib import Path
import re

from PIL import ImageChops
from flex_align_content_wpt_pixels import BODY, bounds
from flex_wrap_wpt_pixels import read
from table_row_boundaries_autodebug import execute


STYLE = '''<!doctype html><style>
.grid {display:grid;grid-template-columns:80px 100px 120px;gap:7px 11px;--two:span 2}
.grid>div {padding:8px 8px 12px;font-size:16px;line-height:30px;color:#000}
.a {grid-column:var(--two);background:#ff8080}
.b {grid-row:1 / var(--two);grid-column:3;background:#80ff80}
.c {background:#8080ff}.d {background:#ffff80}
.narrow {width:250px}.collision .d {grid-area:2/3}
.axis .a {grid-column:1 / var(--two)}
.axis .c {grid-row:2}
.axis .d {grid-column-end:3}
</style>'''
CONTENT = '''<div class=a>Alpha first</div><div class=b><a href=/next>BravoTall BravoNext BravoThird BravoLast</a></div>
<div class=c>Charlie</div><div class=d>Delta</div>'''
PAGES = {f'/{name}': (STYLE+f'<div class="grid {name}">{CONTENT}</div><div>After grid</div>').encode()
         for name in ('normal', 'narrow', 'collision')}
PAGES['/next'] = b'<!doctype html><h1>Spanning destination</h1>'

SCRIPT = '''TBDEBUG 1
ON_FAILURE_SHOT failed
OPEN {base}/normal
WAIT COMPLETE 15000
LOG span-normal
ASSERT_VISIBLE "Alpha first"
ASSERT_VISIBLE "BravoTall"
ASSERT_VISIBLE "BravoNext"
ASSERT_VISIBLE "BravoThird"
ASSERT_VISIBLE "BravoLast"
ASSERT_VISIBLE "Charlie"
ASSERT_VISIBLE "Delta"
ASSERT_VISIBLE "After grid"
SHOT initial
CLICK_READER 197 12
CLICK_READER 302 134
ASSERT_VISIBLE "Alpha first"
DRAG_READER 9 20 145 95
ASSERT_SELECTED "BravoThird"
ASSERT_SELECTED "BravoLast"
CLICK_TEXT "BravoLast"
WAIT COMPLETE 15000
ASSERT_VISIBLE "Spanning destination"
BACK
WAIT COMPLETE 15000
SHOT returned
OPEN {base}/narrow
WAIT COMPLETE 15000
LOG span-narrow
ASSERT_VISIBLE "Alpha first"
ASSERT_VISIBLE "BravoTall"
ASSERT_VISIBLE "Charlie"
ASSERT_VISIBLE "Delta"
OPEN {base}/collision
WAIT COMPLETE 15000
LOG span-collision
ASSERT_VISIBLE "Alpha first"
ASSERT_VISIBLE "BravoTall"
ASSERT_VISIBLE "Charlie"
ASSERT_VISIBLE "Delta"
EXIT
'''

AXIS_PHASE = '''OPEN {base}/axis
WAIT COMPLETE 15000
LOG span-axis
ASSERT_VISIBLE "Alpha first"
ASSERT_VISIBLE "BravoTall"
ASSERT_VISIBLE "BravoLast"
ASSERT_VISIBLE "Charlie"
ASSERT_VISIBLE "Delta"
ASSERT_VISIBLE "After grid"
SHOT axis
'''


NAMED_STYLE = b"""
.grid {grid-template-columns:[card-start home] 80px [middle home] 100px
       [card-end rail home] 120px [edge];grid-template-rows:[top] auto [lower] auto [base];
       --bravo:top / rail / base / edge}
.a {grid-row:top / lower;grid-column:card}
.b {grid-area:var(--bravo);grid-column:rail / edge}
.c {grid-area:lower / 1 home / base / 2 home}
.d {grid-row-start:lower;grid-column:home -2 / home -1}
"""


AREAS_STYLE = b"""
.grid {--areas:"alpha alpha bravo" "charlie delta bravo";
       grid-template-areas:var(--areas)}
.a {grid-area:alpha}
.b {grid-area:bravo}
.c {grid-area:charlie}
.d {grid-area:delta;grid-column-end:delta-end}
"""


def assess(log, result, variants):
    assert 'native-fallback' not in log and 'flow-fallback' not in log, log
    normal, narrow, collision, *comparisons = re.split(r'span-(?:normal|narrow|collision|axis|named|areas|empty) line', log)[1:]

    def points(phase):
        return {label: (int(x), int(y)) for label, x, y in re.findall(
            r'layout-probe (.*?) rows=.*? x=(\d+) y=(\d+) visible=1$', phase, re.M)}

    coords = points(normal)
    x = coords['After grid'][0]
    expected = {'Alpha first': (x+8, 8), 'BravoTall': (x+210, 8), 'BravoNext': (x+210, 38),
                'BravoThird': (x+210, 68), 'BravoLast': (x+210, 98),
                'Charlie': (x+8, 81), 'Delta': (x+99, 81), 'After grid': (x, 140)}
    assert {label: coords[label] for label in expected} == expected, coords
    for phase in (narrow, collision):
        flat = points(phase)
        trio = [flat[label] for label in ('Alpha first', 'BravoTall', 'Charlie')]
        assert len({x for x, _ in trio}) == 1 and trio[0][1] < trio[1][1] < trio[2][1], flat
    before, back = [read(result, label).crop(BODY) for label in ('initial', 'returned')]
    assert not ImageChops.difference(before, back).getbbox(), 'Back changed content pixels'
    for label, phase in zip(variants, comparisons, strict=True):
        expected_points = dict(coords)
        if label == 'empty':
            expected_points['After grid'] = (x, 147)
        assert all(expected_points[key] == point for key, point in points(phase).items()), label
        capture = read(result, label).crop(BODY)
        if label == 'empty':
            region = (0, 0, before.width, 140)
            assert not ImageChops.difference(before.crop(region), capture.crop(region)).getbbox()
            continue
        assert not ImageChops.difference(before, capture).getbbox(), f'{label} geometry differs'
        if label != 'axis':
            returned = read(result, f'{label}_back').crop(BODY)
            assert not ImageChops.difference(before, returned).getbbox(), f'Back changed {label} pixels'
            print(f'PASS {label} matches numeric spans, including link, selection and Back')
    if 'empty' in variants:
        print('PASS the trailing empty track preserves its 7 px row gap without moving occupied cells')
    a, b, c, d = [bounds(before, color) for color in ((255,128,128), (128,255,128), (128,128,255), (255,255,128))]
    x, y = a[:2]
    assert [a,b,c,d] == [(x,y,x+191,y+66), (x+202,y,x+322,y+140),
                         (x,y+73,x+80,y+140), (x+91,y+73,x+191,y+140)], [a,b,c,d]
    assert before.getpixel((x+307,y+69)) == (128,255,128), 'Vertical span loses paint in the row gap'
    print('PASS spanning widths, shared row growth, paint across the gap, late wrapped link, source-order selection and Back')


if __name__ == '__main__':
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('exe', type=Path)
    cli.add_argument('--guest', action='store_true')
    cli.add_argument('--axis', action='store_true', help='also compare partially specified and fully automatic placement')
    cli.add_argument('--named', action='store_true', help='compare named and numeric line placement')
    cli.add_argument('--areas', action='store_true', help='compare named areas and check a trailing empty row')
    args = cli.parse_args()
    pages = dict(PAGES)
    script = SCRIPT.removesuffix('EXIT\n')
    variants = {}
    if args.axis:
        variants['axis'] = pages['/normal'].replace(b'class="grid normal"', b'class="grid axis"', 1)
    if args.named:
        variants['named'] = pages['/normal'].replace(b'</style>', NAMED_STYLE + b'</style>', 1)
    if args.areas:
        variants['areas'] = pages['/normal'].replace(b'</style>', AREAS_STYLE + b'</style>', 1)
        variants['empty'] = variants['areas'].replace(b'"charlie delta bravo";', b'"charlie delta bravo" "... ... ...";', 1)
    exercise = SCRIPT[SCRIPT.index('CLICK_READER'):SCRIPT.index('OPEN {base}/narrow')]
    for label, page in variants.items():
        pages[f'/{label}'] = page
        script += AXIS_PHASE.replace('axis', label)
        if label in ('named', 'areas'):
            script += exercise.replace('SHOT returned', f'SHOT {label}_back')
    expected = dict.fromkeys(pages, 1)
    expected['/next'] += int(args.named) + int(args.areas)
    if script.count('\nSHOT ') == 8:
        script = script.replace('ON_FAILURE_SHOT failed\n', '', 1)
    latest = 'template-areas' if args.areas else next(reversed(variants), 'spans')
    execute(args.exe, args.guest, pages, script + 'EXIT\n', expected,
            lambda log, result: assess(log, result, variants), f'grid-{latest}-desktop')
