"""Exercise fixed auto-fit with leading, interior and trailing empty tracks."""
import argparse
from pathlib import Path
import re

from PIL import ImageChops
from flex_align_content_wpt_pixels import BODY, bounds
from flex_wrap_wpt_pixels import read
from table_row_boundaries_autodebug import execute


STYLE = '''<!doctype html><style>
.grid {display:grid;width:760px;gap:10px}
.grid>div {padding:8px;font-size:16px;line-height:24px;color:#101010}
.alpha {grid-area:1/2;background:#ee9977}
.bravo {grid-area:1/5;background:#aadd99}
.charlie {grid-area:2/5/3/7;background:#aabbff}
.hidden {display:none;grid-area:1/1}
</style>'''
FIT = '''<div class=grid style='--tracks:repeat(auto-fit,100px);grid-template-columns:var(--tracks)'>'''
FILL = "<div class=grid style='grid-template-columns:repeat(auto-fill,100px)'>"
CONTENTS = '''<div class=hidden>Hidden cell</div>
<div class=alpha>Alpha</div><div class=bravo>Bravo<br><a href=/next>Detail</a></div>
<div class=charlie>Charlie</div></div><div>After grid</div>'''
MARKERS = ('Alpha', 'Bravo', 'Detail', 'Charlie', 'After grid')
COLORS = ((238,153,119), (170,221,153), (170,187,255))


def assess(log, result, baseline):
    segments = re.split(r'fixed-repeat-(fit|fill) line \d+\r?\n', log)
    phases = dict(zip(segments[1::2], segments[2::2], strict=True))
    points = {phase: {label: (int(x),int(y)) for label,x,y in re.findall(
        r'layout-probe (.*?) rows=.*? x=(\d+) y=(\d+) visible=1$', part, re.M)}
        for phase,part in phases.items()}
    for phase, offsets in (('fit', (0,110,110)), ('fill', (110,440,440))):
        actual = points[phase]
        origin = actual['After grid'][0] + 8  # Both cell probes begin after padding.
        if phase=='fit' and baseline:
            positions = [actual[label] for label in MARKERS]
            assert len({point[0] for point in positions[:-1]}) == 1, positions
            assert all(a[1] < b[1] for a,b in zip(positions,positions[1:])), positions
            print('BASELINE: fixed auto-fit items follow source order vertically')
            continue
        assert [actual[label][0]-origin for label in ('Alpha','Bravo','Charlie')] == list(offsets), actual
        assert actual['Alpha'][1] == actual['Bravo'][1]
        assert actual['Detail'][1] == actual['Bravo'][1]+24
        frame = read(result, phase).crop(BODY)
        a,b,c = [bounds(frame, color) for color in COLORS]
        assert b[0]-a[0] == c[0]-a[0] == offsets[1]-offsets[0], (a,b,c)
        assert [box[2]-box[0] for box in (a,b,c)] == [100,100,210], (a,b,c)
        assert c[1]-max(a[3],b[3]) == 10, (a,b,c)
    assert 'native-fallback' not in log and 'flow-fallback' not in log, log
    if not baseline:
        assert not ImageChops.difference(read(result, 'fit').crop(BODY),
                                         read(result, 'back').crop(BODY)).getbbox()
        print('PASS: fixed auto-fit collapses only wholly unused tracks, retains the spanning track and 10 px gutters, and preserves link, selection and Back')


if __name__ == '__main__':
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('exe', type=Path)
    cli.add_argument('--guest', action='store_true')
    cli.add_argument('--baseline', action='store_true')
    args = cli.parse_args()
    pages = {'/fit': (STYLE+FIT+CONTENTS).encode(), '/fill': (STYLE+FILL+CONTENTS).encode()}
    lines = ['TBDEBUG 1','ON_FAILURE_SHOT failed']
    for name in ('fit','fill'):
        lines.extend((f'OPEN {{base}}/{name}','WAIT COMPLETE 15000',f'LOG fixed-repeat-{name}'))
        lines.extend(f'ASSERT_VISIBLE "{label}"' for label in MARKERS)
        lines.extend(('ASSERT_ABSENT "Hidden cell"', f'SHOT {name}'))
        if name=='fit' and not args.baseline:
            pages['/next'] = b'<!doctype html><h1>Fixed repeat destination</h1>'
            lines.extend(('CLICK_READER 104 16','ASSERT_VISIBLE "Alpha"',
                          'DRAG_READER 118 12 175 45','ASSERT_SELECTED "Detail"',
                          'CLICK_TEXT "Detail"','WAIT COMPLETE 15000',
                          'ASSERT_VISIBLE "Fixed repeat destination"','BACK',
                          'WAIT COMPLETE 15000','SHOT back'))
    execute(args.exe, args.guest, pages, '\n'.join(lines+['EXIT','']), dict.fromkeys(pages,1),
            lambda log,result: assess(log,result,args.baseline), 'grid-fixed-auto-fit-desktop')
