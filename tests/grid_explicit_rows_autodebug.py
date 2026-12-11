"""Check visual row ordering while hit tests and selections use source offsets."""
import argparse
from pathlib import Path
import re

from PIL import ImageChops
from flex_align_content_wpt_pixels import BODY, bounds
from flex_wrap_wpt_pixels import read
from table_row_boundaries_autodebug import execute


CELLS = {
    'a': '<div class=a>Section alpha</div>',
    'b': '<div class=b>Callout starts<br><a href=/next>Callout link</a></div>',
    'c': '<div class=c>Section middle</div>',
    'd': '<div class=d>Second callout</div>',
    'e': '<div class=e>Section final</div>',
}
MARKERS = ('Section alpha', 'Callout starts', 'Callout link', 'Section middle',
           'Second callout', 'Section final', 'After grid')
STYLE = '''<!doctype html><style>
.grid {{display:grid;width:{width}px;row-gap:6px;background:#ccddee}}
.grid>div, .after {{line-height:24px;font-size:16px}}
.a {{grid-row:1/2}} .b {{grid-row:var(--callout);--callout:2/3;
    padding:4px 10px;margin:7px 0 9px;background:#95d8aa}}
.c {{grid-row:3/span 1}} .e {{grid-row:7/6}}
{extra}
</style>'''


def make(order, width=360, extra=''):
    return (STYLE.format(width=width, extra=extra) + '<div class=grid>'
            + ''.join(CELLS[key] for key in order) + '</div><div class=after>After grid</div>').encode()


def assess(log, result):
    sections = re.split(r'explicit-(?:normal|reference|collision|narrow) line', log)[1:]
    assert len(sections) == 4, log

    def points(section):
        pairs = re.findall(r'layout-probe (.*?) rows=.*?line=(\d+) x=(\d+) y=(\d+) visible=1$', section, re.M)
        return {text: tuple(map(int, (line, x, y))) for text, line, x, y in pairs}

    normal, reference, collision, narrow = map(points, sections)
    assert all(normal[key][1:] == reference[key][1:] for key in MARKERS), (normal, reference)
    assert sorted(MARKERS, key=lambda key: normal[key][0]) == [MARKERS[i] for i in (0, 3, 5, 1, 2, 4, 6)], normal
    assert [normal[key][2] - normal[MARKERS[0]][2] for key in MARKERS] == [0, 41, 65, 108, 138, 174, 198], normal
    for flat in (collision, narrow):
        ys = [flat[MARKERS[i]][2] for i in (0, 3, 5, 1, 2, 4, 6)]
        assert all(a < b for a, b in zip(ys, ys[1:])), flat
    first = read(result, 'initial').crop(BODY)
    for label in ('reference', 'returned'):
        assert not ImageChops.difference(first, read(result, label).crop(BODY)).getbbox(), label
    gx, gy, gr, gb = bounds(first, (204,221,238))
    cx, cy, cr, cb = bounds(first, (149,216,170))
    assert (gr-gx, gb-gy) == (360,198), (gx, gy, gr, gb)
    assert (cx, cy, cr, cb) == (gx, gy+37, gr, gy+93), (cx, cy, cr, cb)
    assert 'native-fallback' not in log and 'flow-fallback' not in log, log
    print('PASS: row geometry, empty track gap, margin edges, source selection, link, Back and readable fallback')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('exe', type=Path)
    parser.add_argument('--guest', action='store_true')
    args = parser.parse_args()
    pages = {'/normal': make('acebd'), '/reference': make('abcde'),
             '/collision': make('acebd', extra='.b {grid-row:3/4}'),
             '/narrow': make('acebd', extra='.grid {grid-template-columns:45px}'),
             '/next': b'<!doctype html><h1>Callout destination</h1>'}
    lines = ['TBDEBUG 1', 'ON_FAILURE_SHOT failed']
    for label in ('normal', 'reference', 'collision', 'narrow'):
        lines.extend((f'OPEN {{base}}/{label}', 'WAIT COMPLETE 15000', f'LOG explicit-{label}'))
        lines.extend(f'ASSERT_VISIBLE "{marker}"' for marker in MARKERS)
        if label == 'normal':
            lines.extend(('SHOT initial', 'DRAG_READER 1 8 265 67',
                          'ASSERT_SELECTED "Section middle"', 'ASSERT_SELECTED "Section final"',
                          'ASSERT_SELECTED "Callout link"', 'CLICK_TEXT "Callout link"', 'WAIT COMPLETE 15000',
                          'ASSERT_VISIBLE "Callout destination"', 'BACK', 'WAIT COMPLETE 15000', 'SHOT returned'))
        if label == 'reference':
            lines.append('SHOT reference')
    execute(args.exe, args.guest, pages, '\n'.join(lines + ['EXIT', '']), dict.fromkeys(pages, 1),
            assess, 'grid-explicit-rows-desktop')
