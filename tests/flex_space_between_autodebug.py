"""Exercise local Flex cross-axis alignment, text interaction and Back."""

import argparse
from pathlib import Path
import re

from PIL import ImageChops
from flex_align_content_wpt_pixels import bounds, BODY, COLORS
from flex_wrap_wpt_pixels import read
from table_row_boundaries_autodebug import execute


def page(height, reverse=False, count=3, packing='space-between'):
    wrap = 'wrap-reverse' if reverse else 'wrap'
    items = ['<div class=one>First</div>', '<div class=two>Mid</div>',
             '<div class=three><a href=/next>Third</a></div>']
    return f'''<!doctype html><style>
.axis {{display:flex; width:80px; height:{height}px; row-gap:7px;
 flex-wrap:{wrap}; align-content:var(--packing); background:#ff0000;}}
:root {{ --packing:{packing}; }}
.axis div {{width:50px; height:50px;}}
.one {{background:#7fff00;}} .two {{background:#00ffff;}} .three {{background:#4169e1;}}
</style><div class=axis>{''.join(items[:count])}</div><div>After axis</div>'''.encode('ascii')


PAGES = {'/odd': page(201), '/reverse': page(201, True), '/short': page(80),
         '/single': page(130, True, 1), '/next': b'<!doctype html><h1>Link destination</h1>'}

SCRIPT = '''TBDEBUG 1
ON_FAILURE_SHOT failed
OPEN {base}/odd
WAIT COMPLETE 15000
ASSERT_VISIBLE "First"
ASSERT_VISIBLE "Mid"
ASSERT_VISIBLE "Third"
ASSERT_VISIBLE "After axis"
SHOT odd
CLICK_READER 20 58
ASSERT_VISIBLE "After axis"
DRAG_READER 7 14 75 164
ASSERT_SELECTED "Mid"
CLICK_TEXT "Third"
WAIT COMPLETE 15000
ASSERT_VISIBLE "Link destination"
BACK
WAIT COMPLETE 15000
SHOT oddback
OPEN {base}/reverse
WAIT COMPLETE 15000
SHOT reverse
OPEN {base}/short
WAIT COMPLETE 15000
SHOT short
OPEN {base}/single
WAIT COMPLETE 15000
SHOT single
OPEN about:blank
BACK
WAIT COMPLETE 15000
SHOT singleback
EXIT
'''


def assess(log, result, distributed, positional):
    cases = (
        ('odd', 201, (1, 2, 3), (6, 75, 144) if distributed else (0, 75, 151)),
        ('reverse', 201, (3, 2, 1), (9, 75, 141) if distributed else (0, 75, 151)),
        ('short', 164, (1, 2, 3), (0, 57, 114)),
        ('single', 130, (1,), (40,) if distributed else (80,)),
    )
    if positional:
        cases = (
            ('odd', 201, (1, 2, 3), (18, 75, 132)),
            ('reverse', 201, (3, 2, 1), (37, 94, 151)),
            ('short', 164, (1, 2, 3), (0, 57, 114)),
            ('single', 130, (1,), (40,)),
        )
    regions = assess_tiles(result, cases)
    for name in ('odd', 'single'):
        assert not ImageChops.difference(regions[name], read(result, name+'back').crop(BODY)).getbbox(), name
    assert re.search(r'layout-probe After axis .* y=201 visible=1', log), log
    print('PASS odd slack, reverse, insufficient height, single-row paint, selection, blank click and Back')


def assess_tiles(result, cases):
    regions = {}
    for name, height, colors, tops in cases:
        body = read(result, name).crop(BODY)
        x, y, right, bottom = bounds(body, COLORS[0])
        assert (right - x, bottom - y) == (80, height), (name, x, y, right, bottom)
        for c, top in zip(colors, tops):
            tile = bounds(body, COLORS[c])
            assert tile == (x, y+top, x+50, y+top+50), (name, tile)
        regions[name] = body
    return regions


def check_reverse_edges(exe, guest):
    pages = {name: page(201, True, packing=name) for name in ('start', 'end', 'flex-end')}
    pages['safe-reverse'] = page(80, True, packing='safe flex-start')
    script = 'TBDEBUG 1\nON_FAILURE_SHOT failed\nLOG reverse-edges\n' + ''.join(
        f'OPEN {{base}}/{name}\nWAIT COMPLETE 15000\nSHOT edge_{name}\n' for name in pages) + 'EXIT\n'

    def check(_, path):
        assess_tiles(path, (
            ('edge_start', 201, (3, 2, 1), (0, 57, 114)),
            ('edge_end', 201, (3, 2, 1), (37, 94, 151)),
            ('edge_flex-end', 201, (3, 2, 1), (0, 57, 114)),
            ('edge_safe-reverse', 164, (3, 2, 1), (0, 57, 114)),
        ))
        print('PASS reversed logical edges, flex-end and safe overflow at the physical top')

    routes = {'/'+name: content for name, content in pages.items()}
    execute(exe, guest, routes, script, dict.fromkeys(routes, 1), check, 'flex-align-reverse-edges')


if __name__ == '__main__':
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('exe', type=Path)
    cli.add_argument('--guest', action='store_true')
    modes = cli.add_mutually_exclusive_group()
    modes.add_argument('--distributed', action='store_true', help='exercise space-around and space-evenly instead')
    modes.add_argument('--positional', action='store_true', help='exercise center and logical versus Flex edges')
    args = cli.parse_args()
    pages = PAGES
    script = SCRIPT
    if args.distributed:
        pages = {**PAGES, '/odd': page(201, packing='space-around'),
                 '/reverse': page(201, True, packing='space-evenly'), '/short': page(80, packing='space-around'),
                 '/single': page(130, True, 1, packing='space-evenly')}
    if args.positional:
        pages = {**PAGES, '/odd': page(201, packing='safe center'),
                 '/reverse': page(201, True, packing='flex-start'), '/short': page(80, packing='safe end'),
                 '/single': page(130, True, 1, packing='center')}
        script = script.replace('CLICK_READER 20 58', 'CLICK_READER 20 4').replace(
            'DRAG_READER 7 14 75 164', 'DRAG_READER 7 26 75 145')
    execute(args.exe, args.guest, pages, script, dict.fromkeys(pages, 1),
            lambda log, path: assess(log, path, args.distributed, args.positional),
            'flex-align-position' if args.positional else 'flex-space-distribute' if args.distributed else 'flex-space-between')
    if args.positional:
        check_reverse_edges(args.exe, args.guest)
