"""Compare a natural auto Grid track with the same explicitly sized track."""
import argparse
from pathlib import Path
import re

from PIL import ImageChops
from flex_align_content_wpt_pixels import BODY, bounds
from flex_wrap_wpt_pixels import read
from table_row_boundaries_autodebug import execute


COLORS = ((238, 150, 134), (154, 202, 152), (159, 186, 240))
TRACKS = {
    'fixed': '100px 160px 120px',
    'start': 'auto 160px 120px',
    'middle': '100px auto 120px',
    'end': '100px 160px auto',
    'narrow': '100px auto 120px',
    'multiple': 'auto auto 120px',
}


def page(tracks, width):
    return f'''<!doctype html><style>
.grid {{display:grid;width:{width}px;gap:20px;grid-template-columns:100px 160px 120px;
       grid-template-areas:'first middle last'}}
@media (min-width:900px) {{.grid {{grid-template-columns:{tracks}}}}}
.a {{grid-area:first;background:#ee9686}}
.b {{grid-area:middle;background:#9aca98}}
.c {{grid-area:last;background:#9fbaf0}}
.grid>div {{padding:8px;line-height:24px;font-size:16px;color:#222}}
</style><div class=grid><div class=a>Left cell</div>
<div class=b>Middle cell<br><a href=/next>Detail link</a><br>Final line</div>
<div class=c>Right cell</div></div><div>After grid</div>'''.encode('ascii')


def assess(log, result):
    phases = re.split(r'auto-(?:fixed|start|middle|end|narrow|multiple) line', log)[1:]
    assert len(phases) == len(TRACKS), log
    first = read(result, 'fixed').crop(BODY)
    regions = [bounds(first, color) for color in COLORS]
    x = regions[0][0]
    assert [(a-x, c-x) for a, _, c, _ in regions] == [(0, 100), (120, 280), (300, 420)], regions
    assert len({y for _, y, _, _ in regions}) == 1, regions
    for label in ('start', 'middle', 'end', 'back'):
        other = read(result, label).crop(BODY)
        assert not ImageChops.difference(first, other).getbbox(), label
    for phase in phases[-2:]:
        points = [tuple(map(int, match)) for match in re.findall(
            r'layout-probe (?:Left cell|Middle cell|Right cell) .* x=(\d+) y=(\d+) visible=1$', phase, re.M)]
        assert len(points) == 3 and len({x for x, _ in points}) == 1, points
        assert points[0][1] < points[1][1] < points[2][1], points
    print('PASS: all three auto positions match fixed paint, multiline selection, link and Back, narrow and multiple-auto fallback')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('exe', type=Path)
    parser.add_argument('--guest', action='store_true')
    args = parser.parse_args()
    pages = {f'/{name}': page(tracks, 280 if name == 'narrow' else 420) for name, tracks in TRACKS.items()}
    pages['/next'] = b'<!doctype html><h1>Detail destination</h1>'
    lines = ['TBDEBUG 1', 'ON_FAILURE_SHOT failed']
    for label in TRACKS:
        lines.extend((f'OPEN {{base}}/{label}', 'WAIT COMPLETE 15000', f'LOG auto-{label}',
                      'ASSERT_VISIBLE "Left cell"', 'ASSERT_VISIBLE "Middle cell"',
                      'ASSERT_VISIBLE "Detail link"', 'ASSERT_VISIBLE "Final line"',
                      'ASSERT_VISIBLE "Right cell"'))
        if label in ('fixed', 'start', 'middle', 'end'):
            lines.append(f'SHOT {label}')
        if label == 'middle':
            lines.extend(('DRAG_READER 129 15 229 64', 'ASSERT_SELECTED "Detail link"',
                          'ASSERT_SELECTED "Final line"', 'CLICK_TEXT "Detail link"', 'WAIT COMPLETE 15000',
                          'ASSERT_VISIBLE "Detail destination"', 'BACK', 'WAIT COMPLETE 15000', 'SHOT back'))
    execute(args.exe, args.guest, pages, '\n'.join(lines + ['EXIT', '']), dict.fromkeys(pages, 1),
            assess, 'grid-responsive-areas-desktop')
