"""Check native wide-table line geometry, fallback and Back on Win98/desktop."""
import argparse
from pathlib import Path
import re

from PIL import Image, ImageChops
from table_row_boundaries_autodebug import execute

PAGE = b'''<!doctype html><meta charset="UTF-8"><h1>Wide table geometry</h1>
<table style="width:560px;font-size:16px;margin-left:24px"><thead><tr>
<th>Office address zone</th><th>Review chronology</th><th>Reference guidance</th>
<th>Time period</th><th>Contingency operations</th><th>Audit notes</th>
</tr></thead><tbody><tr>
<td>Aster</td><td>Signal drift before the rollover persists</td>
<td><a href="/target">Amber audit notice twelve</a></td><td>2024-06</td><td>South</td><td>Amber mark</td>
</tr><tr><td>Birch</td><td>Routine</td><td>Second reference</td><td>2025-07</td><td></td><td>Final mark</td></tr>
</tbody></table>
<h2>Unreadably narrow table</h2>
<table style="width:85px"><tr><td>Unbroken-alpha</td><td>Unbroken-beta</td><td>Unbroken-gamma</td></tr></table>
<h2>Simple grid follows</h2>
<table style="width:320px"><tr><th>Simple head</th><th>Second head</th></tr><tr><td>Simple tail</td><td>Last tail</td></tr></table>
'''

PROBES = '''ASSERT_VISIBLE "Aster"
ASSERT_VISIBLE "Signal"
ASSERT_VISIBLE "rollover"
ASSERT_VISIBLE "Amber audit"
ASSERT_VISIBLE "notice"
ASSERT_VISIBLE "2024-06"
ASSERT_VISIBLE "South"
ASSERT_VISIBLE "Amber mark"
ASSERT_VISIBLE "Birch"
ASSERT_VISIBLE "2025-07"
ASSERT_VISIBLE "Final mark"
'''
SCRIPT = '''TBDEBUG 1
ON_FAILURE_SHOT unavailable
OPEN {base}/page
WAIT COMPLETE 15000
''' + PROBES + '''SHOT before
DRAG_READER 245 157 295 178
ASSERT_SELECTED "audit notice"
SHOT selected
CLICK_READER 430 195
ASSERT_VISIBLE "Amber audit"
CLICK_TEXT "notice"
WAIT COMPLETE 10000
ASSERT_VISIBLE "Linked reference"
BACK
WAIT COMPLETE 10000
''' + PROBES + '''SHOT returned
ASSERT_TEXT "Unbroken-alpha | Unbroken-beta | Unbroken-gamma"
JUMP "Simple grid follows"
ASSERT_VISIBLE "Simple head"
ASSERT_VISIBLE "Last tail"
EXIT
'''


def assess(log, result):
    assert re.search(r'table-wrap rows=0-3 cols=6 min=\d+ width=560 font=14 fit=1$', log, re.M), log
    assert 'native-fallback' not in log and 'flow-fallback' not in log and 'table-wrap-fallback' not in log
    probes = {}
    for label, line, x, y in re.findall(r'layout-probe (.*?) rows=\d+ pending=0 top=\d+ line=(\d+) x=(\d+) y=(\d+) visible=1', log):
        probes.setdefault(label, []).append((int(line), int(x), int(y)))
    for label in re.findall(r'ASSERT_VISIBLE "(.*)"', PROBES):
        assert len(probes[label]) >= 2 and probes[label][0] == probes[label][-1], probes
    def xy(s):
        return probes[s][0][1:]
    top = ('Aster', 'Signal', 'Amber audit', '2024-06', 'South', 'Amber mark')
    points = [xy(name) for name in top]
    assert len({y for _, y in points}) == 1 and sorted(set(x for x, _ in points)) == [x for x, _ in points], probes
    assert xy('Signal')[0] <= xy('rollover')[0] < xy('Amber audit')[0] and xy('rollover')[1] > xy('Signal')[1], probes
    assert xy('Amber audit')[0] == xy('notice')[0] and xy('notice')[1] > xy('Amber audit')[1], probes
    for a, b in [('Aster', 'Birch'), ('2024-06', '2025-07'), ('Amber mark', 'Final mark')]:
        assert xy(a)[0] == xy(b)[0] and xy(b)[1] > xy('rollover')[1], probes
    frames = []
    for name in ('before', 'returned'):
        image, = result.glob(f'*-{name}.bmp')
        with Image.open(image) as img:
            frames.append(img.convert('RGB').crop((24, 100, 980, 690)))
    assert not ImageChops.difference(*frames).getbbox()
    selected, = result.glob('*-selected.bmp')
    with Image.open(selected) as img:
        diff = ImageChops.difference(frames[0], img.convert('RGB').crop((24, 100, 980, 690))).getbbox()
    assert diff and diff[1] < 180 and diff[3] > diff[1] + 20 and diff[2] - diff[0] < 120, diff
    print('PASS: six aligned tracks; two independent wraps; selection across wrapped lines; blank no hit; link on continuation; atomic fallback; Back pixels')


if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('exe', type=Path)
    p.add_argument('--guest', action='store_true')
    a = p.parse_args()
    execute(a.exe, a.guest, {'/page': PAGE, '/target': b'<h1>Linked reference</h1>'}, SCRIPT,
            {'/page': 1, '/target': 1}, assess, 'wide-cell-wrap')
