"""Test CSS order on two reader lanes without changing source offsets."""
import argparse
from pathlib import Path
import re

from PIL import Image, ImageChops

from table_row_boundaries_autodebug import execute

PAGE = b'''<!doctype html><meta charset=utf-8><style>
.layout{display:flex;gap:11px}
.main{order:1;flex:1;min-width:0;margin-left:4px}
.guide{order:0;width:min(25vw,230px);flex-shrink:0;margin-right:5px}
</style><div class=layout><div class=main><h2>Main story starts</h2>
<p>Article paragraph begins here.</p><p>Second article paragraph.</p></div>
<div class=guide role=navigation><h2>Contents start</h2>
<p><a href=/target>Read the reference</a></p></div></div><p>Shared footer</p>'''

SCRIPT = '''TBDEBUG 1
ON_FAILURE_SHOT unavailable
OPEN {base}/ordered
WAIT FIRST_PAINT 15000
ASSERT_VISIBLE "Main story starts"
WAIT COMPLETE 15000
ASSERT_VISIBLE "Contents start"
ASSERT_VISIBLE "Article paragraph begins here"
ASSERT_VISIBLE "Read the reference"
ASSERT_VISIBLE "Shared footer"
SHOT before
CLICK_TEXT "Read the reference"
WAIT COMPLETE 10000
ASSERT_VISIBLE "Linked reference arrived"
BACK
WAIT COMPLETE 10000
ASSERT_VISIBLE "Main story starts"
ASSERT_VISIBLE "Contents start"
ASSERT_VISIBLE "Read the reference"
SHOT returned
EXIT
'''


def assess(log, result, old=False):
    points = dict((name, (int(x), int(y))) for name, x, y in re.findall(
        r'layout-probe (.*?) rows=\d+ pending=\d+ top=\d+ line=\d+ x=(\d+) y=(\d+) visible=1', log))
    main, sidebar = points['Main story starts'], points['Contents start']
    if old:
        assert main[0]-sidebar[0] == 4 and sidebar[1] > main[1], points
    else:
        assert main[0]-sidebar[0] == 250 and sidebar[1] == main[1], points
    assert points['Shared footer'][1] > points['Article paragraph begins here'][1], points
    shots = sorted(result.glob('*.bmp'))
    a, b = [Image.open(shot).convert('RGB').crop((0,90,1024,736)) for shot in shots]
    assert ImageChops.difference(a,b).getbbox() is None
    print('PASS', 'source order fallback' if old else 'physical flex order', points, flush=True)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('exe', type=Path)
    parser.add_argument('--guest', action='store_true')
    parser.add_argument('--baseline', action='store_true')
    args = parser.parse_args()
    execute(args.exe, args.guest, {'/ordered':PAGE, '/target':b'<h1>Linked reference arrived</h1>'},
            SCRIPT, {'/ordered':1,'/target':1}, lambda log,result:assess(log,result,args.baseline), 'sidebar-order')
