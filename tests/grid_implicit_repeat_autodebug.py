"""Check repeated-grid line resolution and fixed implicit column geometry."""
import argparse
from pathlib import Path

from PIL import ImageChops
from flex_align_content_wpt_pixels import BODY, bounds
from flex_wrap_wpt_pixels import read
from table_row_boundaries_autodebug import execute


COLORS = ((204, 102, 51), (68, 119, 85), (68, 85, 153), (153, 204, 85))
STYLE = """<!doctype html><style>
.grid {display:grid;width:399px;column-gap:9px;row-gap:7px;
       --implicit:35px;grid-auto-columns:var(--implicit);
       grid-template-columns:repeat(auto-fit,minmax(80px,1fr))}
.fill {width:435px;grid-template-columns:repeat(auto-fill,minmax(80px,1fr))}
.a {grid-area:1/-6;height:22px;background:#cc6633}
.b {grid-area:1/-2;height:30px;background:#447755}
.c {grid-area:1/5;height:19px;background:#445599}
.d {grid-area:2/-6/3/2;height:15px;background:#99cc55}
.all {width:320px;column-gap:0;grid-template-columns:repeat(auto-fit,minmax(10px,1fr))}
.all .a {grid-row:1;grid-column:1/-1}
</style>"""
ITEMS = '<div class=a></div><div class=b></div><div class=c></div><div class=d></div>'
PAGES = {
    '/fit': (STYLE + '<div class=grid>' + ITEMS + '</div>').encode(),
    '/fill': (STYLE + '<div class="grid fill">' + ITEMS + '</div>').encode(),
    '/all': (STYLE + '<div class="grid all"><div class=a></div></div>').encode(),
}
SCRIPT = """TBDEBUG 1
ON_FAILURE_SHOT unavailable
OPEN {base}/fit
WAIT COMPLETE 15000
LOG fit
SHOT fit
OPEN {base}/fill
WAIT COMPLETE 15000
LOG fill
SHOT fill
OPEN {base}/all
WAIT COMPLETE 15000
LOG all
SHOT all
BACK
WAIT COMPLETE 15000
SHOT fillback
EXIT
"""


def assess(log, result):
    assert not any(f'{mode}-fallback' in log for mode in ('parse', 'native', 'flow')), log
    for name, expected in (
        ('fit', ((0, 0, 35, 22), (204, 0, 151, 30), (364, 0, 35, 19), (0, 37, 195, 15))),
        ('fill', ((0, 0, 35, 22), (311, 0, 80, 30), (400, 0, 35, 19), (0, 37, 124, 15))),
    ):
        image = read(result, name).crop(BODY)
        actual = [bounds(image, color) for color in COLORS]
        x, y = actual[0][:2]
        assert actual == [(x+dx, y+dy, x+dx+w, y+dy+h) for dx,dy,w,h in expected], (name, actual)
    all_columns = read(result, 'all').crop(BODY)
    x, y, right, bottom = bounds(all_columns, COLORS[0])
    assert (right-x, bottom-y) == (320, 22), (x, y, right, bottom)
    assert not ImageChops.difference(read(result, 'fill').crop(BODY),
                                     read(result, 'fillback').crop(BODY)).getbbox()
    print('PASS: negative lines, implicit columns on both sides, crossing span, fit/fill gutters, 32-column mask and Back')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('exe', type=Path)
    parser.add_argument('--guest', action='store_true')
    args = parser.parse_args()
    execute(args.exe, args.guest, PAGES, SCRIPT, dict.fromkeys(PAGES, 1), assess, 'grid-implicit-repeat-desktop')
