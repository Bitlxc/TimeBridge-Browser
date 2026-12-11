"""Verify fixed auto-fill against explicit placement and width boundaries."""
import argparse
from pathlib import Path
import re

from PIL import ImageChops
from flex_align_content_wpt_pixels import BODY, bounds
from flex_wrap_wpt_pixels import read
from table_row_boundaries_autodebug import execute


STYLE = '''<!doctype html><style>
.grid {{display:grid;width:{width}px;grid-template-columns:repeat(auto-fill,100px);gap:10px}}
.grid>div {{padding:8px;font-size:16px;line-height:24px;color:#101010}}
.a {{background:#ff8080}} .b {{background:#80ff80}} .c {{background:#8080ff}}
.d {{background:#ffff80}} .e {{background:#88dddd}}
{placement}
</style>'''
CELLS = ('Alpha', 'Bravo', 'Charlie', 'Delta<br><a href=/next>Detail</a>', 'Echo')
PLACED = '''.a {grid-area:1/2} .b {grid-row:1} .c {grid-column:3}
.d {grid-column:2} .e {grid-row:3}'''
EXPLICIT = '''.a {grid-area:1/2} .b {grid-area:1/1} .c {grid-area:1/3}
.d {grid-area:2/2} .e {grid-area:3/1}'''
AUTO = '.a,.b {grid-column:span 2}'
MARKERS = ('Alpha', 'Bravo', 'Charlie', 'Delta', 'Detail', 'Echo')


def page(width, placement, items):
    elements = ''.join(f'<div class={"abcde"[i]}>{CELLS[i]}</div>' for i in items)
    return (STYLE.format(width=width, placement=placement) +
            f'<div class=grid>{elements}</div><div>After grid</div>').encode()


def assess(log, result):
    sections = re.split(r'fill-(normal|reference|collision|empty|wide|narrow) line', log)[1:]
    points = {name: {label: (int(x), int(y)) for label, x, y in re.findall(
        r'layout-probe (.*?) rows=.*? x=(\d+) y=(\d+) visible=1$', part, re.M)}
        for name, part in zip(sections[::2], sections[1::2], strict=True)}
    normal = points['normal']
    x, y = normal['Bravo']
    assert [normal[key] for key in MARKERS] == [(x+110,y), (x,y), (x+220,y),
                                                (x+110,y+50), (x+110,y+74), (x,y+124)], normal
    assert {key: normal[key] for key in MARKERS} == points['reference'], points
    initial = read(result, 'initial').crop(BODY)
    for shot in ('reference', 'returned'):
        assert not ImageChops.difference(initial, read(result, shot).crop(BODY)).getbbox(), shot
    flat = [points['collision'][key] for key in MARKERS]
    assert len({p[0] for p in flat}) == 1 and sorted(set(flat)) == flat, flat
    empty = points['empty']
    assert empty['Echo'][0] == empty['Alpha'][0] == normal['Bravo'][0] + 330, empty
    assert empty['Echo'][1] - empty['Alpha'][1] == 60, empty
    for name, placements in (('wide', ((0,0), (220,0), (0,50))),
                              ('narrow', ((0,0), (0,50), (220,50)))):
        shot = read(result, name).crop(BODY)
        boxes = [bounds(shot, color) for color in ((255,128,128), (128,255,128), (128,128,255))]
        x, y, _, _ = boxes[0]
        assert [(l-x,t-y,r-l,b-t) for l,t,r,b in boxes] == [
            (dx,dy,width,40) for (dx,dy), width in zip(placements, (210,210,100), strict=True)], boxes
    print('PASS: partially explicit sparse placement, empty tracks, fit boundary, collision, link, selection and Back')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('exe', type=Path)
    parser.add_argument('--guest', action='store_true')
    args = parser.parse_args()
    cases = {
        'normal': (320, PLACED, range(5)),
        'reference': (320, EXPLICIT, range(5)),
        'collision': (320, PLACED + '.e {grid-area:1/2}', range(5)),
        'empty': (430, '.a {grid-area:1/4} .e {grid-area:3/4}', (0,4)),
        'wide': (430, AUTO, (0,1,2)),
        'narrow': (429, AUTO, (0,1,2)),
    }
    pages = {f'/{name}': page(*case) for name, case in cases.items()}
    pages['/next'] = b'<!doctype html><h1>Detail destination</h1>'
    lines = ['TBDEBUG 1', 'ON_FAILURE_SHOT failed']
    for name, (_, _, items) in cases.items():
        lines.extend((f'OPEN {{base}}/{name}', 'WAIT COMPLETE 15000', f'LOG fill-{name}'))
        for i in items:
            for marker in (('Delta', 'Detail') if i == 3 else (CELLS[i],)):
                lines.append(f'ASSERT_VISIBLE "{marker}"')
        if name == 'normal':
            lines.extend(('SHOT initial', 'CLICK_READER 3 76', 'ASSERT_VISIBLE "Alpha"',
                          'DRAG_READER 116 60 166 85', 'ASSERT_SELECTED "Detail"',
                          'CLICK_TEXT "Detail"', 'WAIT COMPLETE 15000',
                          'ASSERT_VISIBLE "Detail destination"', 'BACK', 'WAIT COMPLETE 15000',
                          'SHOT returned'))
        if name in ('reference', 'wide', 'narrow'):
            lines.append(f'SHOT {name}')
    execute(args.exe, args.guest, pages, '\n'.join(lines + ['EXIT', '']), dict.fromkeys(pages, 1),
            assess, 'grid-fixed-auto-fill-desktop')
