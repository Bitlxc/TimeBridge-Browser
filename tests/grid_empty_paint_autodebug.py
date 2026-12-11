"""Check geometry and native scrolling for grids with no source text."""
import argparse
from pathlib import Path
import re

from PIL import ImageChops
from flex_align_content_wpt_pixels import BODY, bounds
from flex_wrap_wpt_pixels import read
from table_row_boundaries_autodebug import execute

STYLE = '''<!doctype html><style>
.g {display:grid;width:530px;gap:12px 10px;margin:7px 0 11px;
    grid-template-columns:repeat(auto-fit,80px);background:#a4bcd4}
.a {height:37px;background:#cc6633;grid-area:1/2}
.b {height:61px;background:#447755;grid-area:1/5}
.c {height:40px;background:#445599;grid-area:2/5/3/7}
.tall div {height:180px}.last .a {background:#99cc55}
</style>'''
CELLS = '<div class=a></div><div class=b></div><div class=c></div>'
GRID = '<div class=g>' + CELLS + '</div>'
ELASTIC_STYLE = STYLE.replace('530px', '432px').replace('auto-fit,80px', 'auto-fit,minmax(80px,1fr)').replace(
    'grid-area:1/5', 'grid-area:1/4').replace('grid-area:2/5/3/7', 'grid-area:2/3/3/5')
ELASTIC_FILL = ELASTIC_STYLE.replace('auto-fit,minmax', 'auto-fill,minmax')
TALL = ''.join(f'<div class="g tall{ " last" if i==3 else "" }">{CELLS}</div>' for i in range(4))
PAGES = {
    '/pure': (STYLE+GRID).encode(),
    '/mixed': (STYLE+'<div>Text before</div>'+GRID+'<div><a href=/next>Text after</a></div>').encode(),
    '/tall': (STYLE+TALL).encode(),
    '/next': b'<!doctype html><h1>Grid destination</h1>',
}
SCRIPT = '''TBDEBUG 1
ON_FAILURE_SHOT failed
OPEN {base}/pure
WAIT COMPLETE 15000
LOG pure
SHOT pure
OPEN {base}/mixed
WAIT COMPLETE 15000
LOG mixed
ASSERT_VISIBLE "Text before"
ASSERT_VISIBLE "Text after"
SHOT mixed
CLICK_TEXT "Text after"
WAIT COMPLETE 15000
ASSERT_VISIBLE "Grid destination"
BACK
WAIT COMPLETE 15000
SHOT mixedback
OPEN {base}/tall
WAIT COMPLETE 15000
LOG tall
SHOT top
SCROLL 65535
SHOT bottom
OPEN about:blank
BACK
WAIT COMPLETE 15000
SHOT bottomback
EXIT
'''


def assess(log, result, elastic=False):
    assert not re.search(r'(native|flow|parse)-fallback', log), log
    assert 'parsed elapsed=' in log and 'bytes=0 total=' in log, log
    frames = {name: read(result, name).crop(BODY)
              for name in ('pure','mixed','mixedback','top','bottom','bottomback')}
    for name in ('pure','mixed', 'fill') if elastic else ('pure','mixed'):
        if name=='fill':
            frames[name] = read(result, name).crop(BODY)
        frame = frames[name]
        a,b,c = [bounds(frame, color) for color in ((204,102,51), (68,119,85), (68,85,153))]
        x,y = a[:2]
        widths, starts = ((100,100,211), (221,110)) if name=='fill' else (
            ((137,137,285), (295,147)) if elastic else ((80,80,170), (90,90)))
        assert a==(x,y,x+widths[0],y+37), a
        assert b==(x+starts[0],y,x+starts[0]+widths[1],y+61), b
        assert c==(x+starts[1],y+73,x+starts[1]+widths[2],y+113), c
        assert frame.getpixel((x+3,y+37))==(164,188,212), 'Shorter cell overpaints its height'
    for name, returned in (('mixed','mixedback'),('bottom','bottomback')):
        assert not ImageChops.difference(frames[name],frames[returned]).getbbox(), returned
    last_marker = (153,204,85)
    assert last_marker not in set(frames['top'].getdata())
    assert last_marker in set(frames['bottom'].getdata())
    print('PASS: unequal fixed heights, spanning width, following link, scroll and Back, no painted grid adds source text')


if __name__=='__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('exe', type=Path)
    parser.add_argument('--guest', action='store_true')
    parser.add_argument('--elastic', action='store_true')
    args = parser.parse_args()
    pages = PAGES.copy()
    script = SCRIPT
    if args.elastic:
        pages = {name: body.replace(STYLE.encode(), ELASTIC_STYLE.encode()) for name, body in pages.items()}
        pages['/fill'] = (ELASTIC_FILL + GRID).encode()
        script = script.replace('EXIT\n', 'OPEN {base}/fill\nWAIT COMPLETE 15000\nSHOT fill\nEXIT\n')
    execute(args.exe,args.guest,pages,script,dict.fromkeys(pages,1),
            lambda log, result: assess(log, result, args.elastic),
            'grid-elastic-paint-desktop' if args.elastic else 'grid-empty-paint-desktop')
