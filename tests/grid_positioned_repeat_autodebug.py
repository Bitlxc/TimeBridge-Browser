"""Check positioned paint against collapsed live and vacant grid tracks."""
import argparse
from pathlib import Path

from PIL import ImageChops
from flex_align_content_wpt_pixels import BODY, bounds
from flex_wrap_wpt_pixels import read
from table_row_boundaries_autodebug import execute


STYLE = """<!doctype html><style>
.grid { display:grid; position:relative; width:300px; gap:10px;
        grid-template-columns:repeat(auto-fit,50px); background:#eeeeee }
.tile { height:50px; background:#cc6655 }
.short { height:30px }
.overlay { position:absolute; inset:0px 0; background:#447755 }
.empty { background:#224488 }
</style>"""
GRID = """<div class=grid>
<div class=overlay style='grid-column:3/4'></div>
<div class='overlay empty' style='grid-column:4/5'></div>
<div class='tile short' style='grid-column:3'></div>
<div class=tile style='grid-column:5'></div>
</div>"""
PAGES = {
    '/paint': (STYLE+GRID).encode(),
    '/mix': (STYLE+'<div>Before this grid</div>'+GRID+
             '<div><a href=/next>Continue reading</a></div>').encode(),
    '/next': b'<!doctype html><h1>Reading destination</h1>',
}
SCRIPT = """TBDEBUG 1
ON_FAILURE_SHOT unavailable
OPEN {base}/paint
WAIT COMPLETE 15000
LOG paint
SHOT paint
OPEN {base}/mix
WAIT COMPLETE 15000
LOG mix
ASSERT_VISIBLE "Before this grid"
ASSERT_VISIBLE "Continue reading"
SHOT mixed
CLICK_TEXT "Continue reading"
WAIT COMPLETE 15000
ASSERT_VISIBLE "Reading destination"
BACK
WAIT COMPLETE 15000
SHOT returned
EXIT
"""


def verify_geometry(frame):
    green, red, blue = (68, 119, 85), (204, 102, 85), (34, 68, 136)
    a, b = bounds(frame, green), bounds(frame, red)
    x, y = a[:2]
    assert a == (x, y, x+50, y+50), a
    assert b == (x+60, y, x+110, y+50), b
    assert frame.getpixel((x+55, y+25)) == (238, 238, 238)
    assert blue not in set(frame.getdata()), 'A positioned box kept a vacant track open'


def assess(log, result):
    assert not any(f'{mode}-fallback' in log for mode in ('parse', 'native', 'flow')), log
    pure = read(result, 'paint').crop(BODY)
    mixed = read(result, 'mixed').crop(BODY)
    verify_geometry(pure)
    verify_geometry(mixed)
    assert not ImageChops.difference(mixed, read(result, 'returned').crop(BODY)).getbbox()
    print('PASS: direct overlay, document paint order, zero-width collapsed box, reading link and Back')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('exe', type=Path)
    parser.add_argument('--guest', action='store_true')
    args = parser.parse_args()
    execute(args.exe, args.guest, PAGES, SCRIPT, dict.fromkeys(PAGES, 1), assess, 'grid-positioned-desktop')
