"""Exercise repeated row geometry, paint order and navigation in the reader."""
import argparse
from pathlib import Path

from PIL import ImageChops
from flex_align_content_wpt_pixels import BODY, bounds
from flex_wrap_wpt_pixels import read
from table_row_boundaries_autodebug import execute


STYLE = """<!doctype html><style>
.grid { display:grid; position:relative; width:70px; height:300px; row-gap:10px;
        grid-template-columns:50px; grid-template-rows:repeat(auto-fit,50px); background:#eeeeee }
.fill { grid-template-rows:repeat(auto-fill,50px) }
.tile { background:#cc6655 }
.overlay { position:absolute; inset:0; background:#447755 }
.highlight { background:#ddaa33 }
.empty { background:#224488 }
</style>"""
FIT = """<div class=grid>
<div class=overlay style='grid-row:3 / -1'></div>
<div class='overlay empty' style='grid-row:4 / 5'></div>
<div class=tile style='grid-row:3'></div>
<div class=tile style='grid-row:-2'>
  <div class='overlay highlight' style='grid-row:-2 / -1'></div>
</div></div>"""
FILL = """<div class='grid fill'>
<div class=tile></div>
<div class=tile style='grid-row:3 / span 2'></div>
<div class=overlay style='grid-row:5 / auto'></div>
</div>"""
ELASTIC = """<div class=grid style='height:201px;margin-bottom:14px;
        grid-template-rows:repeat(auto-fit,minmax(40px,1fr))'>
<div class=tile style='grid-row:2'></div>
<div class=overlay style='grid-row:3 / 4'></div>
<div class=tile style='grid-row:-2'></div>
</div><div class='grid fill' style='height:130px;margin-top:11px;
        grid-template-rows:repeat(auto-fill,minmax(40px,1fr))'>
<div class='tile highlight' style='grid-row:-2'></div>
</div>"""
PAGES = {
    '/fit': (STYLE+FIT).encode(),
    '/fill': (STYLE+FILL).encode(),
    '/elastic': (STYLE+ELASTIC).encode(),
    '/mix': (STYLE+'<div>Before the grid</div>'+FIT+
             '<div><a href=/next>Continue reading</a></div>').encode(),
    '/next': b'<!doctype html><h1>Reading destination</h1>',
    '/fallback': (STYLE+"<div class=grid><div>Readable grid text</div></div>"
                  "<div>Readable following text</div>").encode(),
}
SCRIPT = """TBDEBUG 1
ON_FAILURE_SHOT unavailable
OPEN {base}/fit
WAIT COMPLETE 15000
SHOT fit
OPEN {base}/fill
WAIT COMPLETE 15000
SHOT fill
OPEN {base}/elastic
WAIT COMPLETE 15000
SHOT elastic
OPEN {base}/mix
WAIT COMPLETE 15000
ASSERT_VISIBLE "Before the grid"
ASSERT_VISIBLE "Continue reading"
SHOT mixed
CLICK_TEXT "Continue reading"
WAIT COMPLETE 15000
ASSERT_VISIBLE "Reading destination"
BACK
WAIT COMPLETE 15000
SHOT returned
OPEN {base}/fallback
WAIT COMPLETE 15000
ASSERT_VISIBLE "Readable grid text"
ASSERT_VISIBLE "Readable following text"
EXIT
"""
LIGHT, GREEN, RED, GOLD, BLUE = (238, 238, 238), (68, 119, 85), (204, 102, 85), (221, 170, 51), (34, 68, 136)


def verify_fit(frame):
    x, y, _, _ = bounds(frame, GREEN)
    assert bounds(frame, GREEN) == (x, y, x+70, y+60)
    assert bounds(frame, GOLD) == (x, y+60, x+70, y+110)
    assert bounds(frame, LIGHT) == (x, y+110, x+70, y+300)
    assert not set((RED, BLUE)).intersection(frame.getdata()), 'Covered tile or collapsed row was painted'


def verify_fill(frame):
    x, y, _, _ = bounds(frame, RED)
    assert bounds(frame, LIGHT) == (x, y, x+70, y+240)
    assert bounds(frame, GREEN) == (x, y+240, x+70, y+300)
    actual = (frame.getpixel((x+10, y+k)) for k in (49, 50, 119, 120, 180, 229, 230))
    assert list(actual) == [RED, LIGHT, LIGHT, RED, RED, RED, LIGHT]


def verify_elastic(frame):
    x, y, _, _ = bounds(frame, RED)
    # 201 px minus a 10 px gap is 191 px of track space. Round each
    # cumulative boundary so both tracks together still fill the height.
    column = lambda offset: frame.getpixel((x + 10, y + offset))
    assert [column(k) for k in (95, 96, 105, 106, 200, 201, 214, 215, 274, 275, 284, 285, 344)] == [
        RED, LIGHT, LIGHT, RED, RED, column(201), column(201), LIGHT, LIGHT, LIGHT, LIGHT, GOLD, GOLD,
    ]
    assert column(201) not in (RED, GREEN, LIGHT, GOLD)
    assert bounds(frame, GOLD) == (x, y+285, x+50, y+345)
    assert GREEN not in set(frame.getdata())


def assess(log, result):
    fit, fill, mixed, returned = (read(result, label).crop(BODY) for label in ('fit', 'fill', 'mixed', 'returned'))
    verify_fit(fit)
    verify_fill(fill)
    verify_fit(mixed)
    verify_elastic(read(result, "elastic").crop(BODY))
    assert not ImageChops.difference(mixed, returned).getbbox()
    print('PASS: collapsed and retained rows, negative lines, spanning and overlapping paint, fractional flex, collapsed margins and Back')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('exe', type=Path)
    parser.add_argument('--guest', action='store_true')
    args = parser.parse_args()
    execute(args.exe, args.guest, PAGES, SCRIPT, dict.fromkeys(PAGES, 1), assess, 'grid-vertical-repeat-desktop')
