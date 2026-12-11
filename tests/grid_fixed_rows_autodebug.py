"""Verify fixed Grid paint and text tracks, including reader hit testing."""

import argparse
from pathlib import Path
import re

from PIL import ImageChops
from flex_align_content_wpt_pixels import BODY, bounds
from flex_wrap_wpt_pixels import read
from table_row_boundaries_autodebug import execute


CSS = '''<!doctype html><style>
.axis {display:grid;width:88px;height:151px;grid-template-columns:55px;
  grid-template-rows:17px 21px 31px;row-gap:7px;align-content:space-between;background:#aa0000}
.last {grid-row:3/4;background:#4169e1}
.auto {background:#7fff00}
.second {grid-row:2;grid-column:1 / 2;background:#00ffff;width:39px;height:16px}
.simple {height:57px;grid-template-rows:12px 24px;row-gap:6px;align-content:center}
.simple .second {height:24px}
.overflow {height:30px;align-content:safe end;background:#aa0000}
.tall {height:804px;grid-template-rows:800px;align-content:start}
</style>'''
ITEMS = '<div class=last></div><div class=auto></div><div class=second></div>'
PAIR = '<div class=auto></div><div class=second></div>'
PAGES = {
    '/main': (CSS+'<div>Prelude</div><div class=axis>'+ITEMS+'</div><div><a href=/next>Target link</a></div>').encode(),
    '/first': (CSS+'<div class="axis simple">'+PAIR+'</div><div class="axis overflow">'+ITEMS+
               '</div><div>After the two grids</div>').encode(),
    '/fallback': (CSS+'<div>Before fallback</div><div class=axis>'+ITEMS+
                  '<div>Keep the fourth item</div></div><div>After fallback</div>').encode(),
    '/tall': (CSS+'<div class="axis tall"><div class=auto></div></div><div>After tall grid</div>').encode(),
    '/next': b'<!doctype html><h1>Destination page</h1>',
}
TEXT_CSS = '''<!doctype html><style>
.axis {display:grid;width:260px;height:205px;grid-template-columns:210px;
  grid-template-rows:34px 42px 34px;row-gap:7px;align-content:space-between;background:#aa0000}
.late {grid-row:3;background:#4169e1;font-size:16px;line-height:24px}
.early {background:#7fff00;font-size:16px;line-height:24px}
.middle {grid-row:2;background:#00ffff;width:170px;height:30px;font-size:20px;line-height:29px}
.overflow .late {width:80px}
</style>'''
TEXT_ITEMS = ('<div class=late>Source first item</div><div class=early><a href=/next>Source second link</a></div>'
              '<div class=middle>Source third item</div>')
TEXT_PAGES = {
    '/text': (TEXT_CSS+'<div class=axis>'+TEXT_ITEMS+'</div><div>After the grid</div>').encode(),
    '/overflow': (TEXT_CSS+'<div class="axis overflow">'+TEXT_ITEMS+'</div><div>After the grid</div>').encode(),
    '/end': (TEXT_CSS+'<div class=axis>'+TEXT_ITEMS+'</div>').encode(),
    '/next': PAGES['/next'],
}
TEXT_SCRIPT = '''TBDEBUG 1
ON_FAILURE_SHOT failed
OPEN {base}/text
WAIT COMPLETE 15000
LOG regular
ASSERT_VISIBLE "Source first item"
ASSERT_VISIBLE "Source second link"
ASSERT_VISIBLE "Source third item"
ASSERT_VISIBLE "After the grid"
SHOT text
CLICK_READER 190 10
ASSERT_VISIBLE "Source third item"
DRAG_READER 179 12 0 180
ASSERT_SELECTED "Source first item"
ASSERT_VISIBLE "Source second link"
CLICK_TEXT "Source second link"
WAIT COMPLETE 15000
ASSERT_VISIBLE "Destination page"
BACK
WAIT COMPLETE 15000
SHOT returned
OPEN {base}/overflow
WAIT COMPLETE 15000
LOG overflow
ASSERT_VISIBLE "Source second link"
ASSERT_VISIBLE "Source third item"
ASSERT_VISIBLE "After the grid"
SHOT overflow
OPEN {base}/end
WAIT COMPLETE 15000
ASSERT_VISIBLE "Source first item"
ASSERT_VISIBLE "Source second link"
ASSERT_VISIBLE "Source third item"
SHOT end
EXIT
'''
MIX_A = ('<div class=axis><div class=late></div><div class=early><a href=/next>Mixed link</a></div>'
         '<div class=middle></div></div>')
MIX_B = ('<div class=axis><div class=late>Lower text</div><div class=early></div>'
         '<div class=middle>Middle text</div></div>')
MIX_PAGES = {
    '/mixed': (TEXT_CSS + MIX_A + MIX_B + '<div>After both grids</div>').encode(),
    '/terminal': (TEXT_CSS + '<div>Before terminal grid</div>' + MIX_A).encode(),
    '/next': PAGES['/next'],
}
MIX_SCRIPT = '''TBDEBUG 1
ON_FAILURE_SHOT failed
OPEN {base}/mixed
WAIT COMPLETE 15000
ASSERT_VISIBLE "Mixed link"
ASSERT_VISIBLE "Middle text"
ASSERT_VISIBLE "Lower text"
ASSERT_VISIBLE "After both grids"
SHOT mixed
CLICK_READER 28 90
ASSERT_VISIBLE "Mixed link"
DRAG_READER 0 12 162 294
ASSERT_SELECTED "Mixed link"
ASSERT_SELECTED "Lower text"
CLICK_TEXT "Mixed link"
WAIT COMPLETE 15000
ASSERT_VISIBLE "Destination page"
BACK
WAIT COMPLETE 15000
ASSERT_VISIBLE "Mixed link"
SHOT returned
OPEN {base}/terminal
WAIT COMPLETE 15000
ASSERT_VISIBLE "Before terminal grid"
ASSERT_VISIBLE "Mixed link"
SHOT terminal
EXIT
'''
SCRIPT = '''TBDEBUG 1
ON_FAILURE_SHOT failed
OPEN {base}/main
WAIT COMPLETE 15000
ASSERT_VISIBLE "Prelude"
ASSERT_VISIBLE "Target link"
SHOT main
CLICK_READER 14 40
ASSERT_VISIBLE "Target link"
CLICK_TEXT "Target link"
WAIT COMPLETE 15000
ASSERT_VISIBLE "Destination page"
BACK
WAIT COMPLETE 15000
SHOT back
OPEN {base}/first
WAIT COMPLETE 15000
ASSERT_VISIBLE "After the two grids"
SHOT first
OPEN {base}/fallback
WAIT COMPLETE 15000
ASSERT_VISIBLE "Keep the fourth item"
ASSERT_VISIBLE "After fallback"
SHOT fallback
OPEN {base}/tall
WAIT COMPLETE 15000
SHOT tall
SCROLL 8
ASSERT_VISIBLE "After tall grid"
EXIT
'''


def assess(log, result):
    main, back, first, fallback, tall = [read(result, tag).crop(BODY) for tag in ('main', 'back', 'first', 'fallback', 'tall')]
    assert not ImageChops.difference(main, back).getbbox()
    red, green, cyan, blue = (170, 0, 0), (127, 255, 0), (0, 255, 255), (65, 105, 225)
    x, y, right, bottom = bounds(main, red)
    assert (right-x, bottom-y) == (88, 151), (x, y, right, bottom)
    for shade, top, width, height in ((green, 0, 55, 17), (cyan, 58, 39, 16), (blue, 120, 55, 31)):
        assert bounds(main, shade) == (x, y+top, x+width, y+top+height), (shade, bounds(main, shade))
    x, y, right, bottom = bounds(first, red)
    assert (right - x, bottom - y) == (88, 140), (x, y, right, bottom)
    expected = ((green, 7, 55, 12), (cyan, 25, 39, 24),
                (green, 57, 55, 17), (cyan, 81, 39, 16), (blue, 109, 55, 31))
    for shade, top, width, height in expected:
        local = first.crop((x, y+top, x+88, y+top+height))
        assert bounds(local, shade) == (0, 0, width, height), (shade, top)
        assert first.getpixel((x, y+top+height)) != shade, (shade, top)
    assert not any(shade in (green, cyan, blue) for shade in fallback.getdata()), log
    x, y, right, bottom = bounds(tall, green)
    assert (right-x, bottom-y) == (55, 580), (x, y, right, bottom)
    print('PASS fixed Grid: row placement, integer gap, center, overflow, shared offset, blank click, Back and fallback')


def assess_text(log, result):
    assert 'flow-fallback' not in log, log
    text, returned, overflow, end = [read(result, tag).crop(BODY) for tag in ('text', 'returned', 'overflow', 'end')]
    assert not ImageChops.difference(text, returned).getbbox()
    red, green, cyan, blue = (170, 0, 0), (127, 255, 0), (0, 255, 255), (65, 105, 225)
    x, y, right, bottom = bounds(text, red)
    assert (right-x, bottom-y) == (260, 205), (x, y, right, bottom)
    for shade, top, width, height in ((green, 0, 210, 34), (cyan, 81, 170, 30), (blue, 171, 210, 34)):
        expected = (x, y+top, x+width, y+top+height)
        assert bounds(text, shade) == bounds(end, shade) == expected, (shade, bounds(text, shade), expected)
    for fr in (text, end):
        assert fr.getpixel((x+120, y+60)) == red
    order = [bounds(overflow, shade) for shade in (blue, green, cyan)]
    assert order[0][3] <= order[1][1] < order[2][1], order
    tail = re.findall(r'layout-probe After the grid .*? y=(\d+) visible=1', log)
    assert len(tail) == 2 and int(tail[0]) > int(tail[1]), tail
    print('PASS fixed Grid text: three reordered tracks, exact bounds, drag, link, Back, terminal group and natural overflow')


def assess_mixed(log, result):
    assert 'flow-fallback' not in log, log
    mixed, returned, terminal = [read(result, tag).crop(BODY) for tag in ('mixed', 'returned', 'terminal')]
    assert not ImageChops.difference(mixed, returned).getbbox()
    red, green, cyan, blue = (170, 0, 0), (127, 255, 0), (0, 255, 255), (65, 105, 225)
    for frame, count in ((mixed, 2), (terminal, 1)):
        x, y, right, bottom = bounds(frame, red)
        assert (right-x, bottom-y) == (260, 205*count), (x, y, right, bottom)
        for offset in range(0, 205*count, 205):
            panel = frame.crop((x, y+offset, x+260, y+offset+205))
            assert bounds(panel, green) == (0, 0, 210, 34)
            assert bounds(panel, cyan) == (0, 81, 170, 111)
            assert bounds(panel, blue) == (0, 171, 210, 205)
    for title, y in (('Mixed link', 0), ('Middle text', 286), ('Lower text', 376), ('After both grids', 410)):
        assert re.search(rf'layout-probe {title} .*? y={y} visible=1', log), log
    print('PASS mixed fixed Grid: empty items at every source boundary, unchanged text, selection, link and Back')


if __name__ == '__main__':
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('exe', type=Path)
    cli.add_argument('--guest', action='store_true')
    mode = cli.add_mutually_exclusive_group()
    mode.add_argument('--text', action='store_true')
    mode.add_argument('--mixed', action='store_true')
    args = cli.parse_args()
    if args.mixed:
        execute(args.exe, args.guest, MIX_PAGES, MIX_SCRIPT, dict.fromkeys(MIX_PAGES, 1), assess_mixed, 'grid-mixed-rows')
    elif args.text:
        execute(args.exe, args.guest, TEXT_PAGES, TEXT_SCRIPT, dict.fromkeys(TEXT_PAGES, 1), assess_text, 'grid-text-rows')
    else:
        execute(args.exe, args.guest, PAGES, SCRIPT, dict.fromkeys(PAGES, 1), assess, 'grid-fixed-rows')
