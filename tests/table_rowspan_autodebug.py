"""Check HTML row-spanning table occupancy, source offsets, paint and fallbacks."""
import argparse
from pathlib import Path
import re

from PIL import Image, ImageChops

from table_row_boundaries_autodebug import execute

PAGE = b'''<!doctype html><meta charset="UTF-8"><h1>Rowspan geometry</h1>
<table style="width:600px;font-size:16px;margin-left:24px">
<thead><tr><th>Area axis</th><th>Group axis</th><th>Mode axis</th><th>Result axis</th></tr></thead>
<tbody>
<tr><th rowspan="0" colspan="2">Spanning label</th><td rowspan="2">Fixed mode</td><td>Initial result</td></tr>
<tr><td><a href="/target">Next result link</a></td></tr>
<tr><td>Released mode</td><td>Third result</td></tr>
</tbody>
<tbody>
<tr><td>Reset left</td><td rowspan="2">Interior hold</td><td>Second mode</td><td>Group result</td></tr>
<tr><td>Interior left</td><td>Interior next</td><td>Interior result</td></tr>
</tbody></table>
<h2>Unsupported overlap</h2>
<table style="width:480px"><tr><td>Before overlap</td><td rowspan="2">Occupied</td><td>Other</td></tr>
<tr><td colspan="2">Overlapping cells</td><td>Still readable</td></tr></table>
<table style="width:590px;font-size:8px"><tr><td rowspan="2">Overlong hard row</td><td>''' + b'i' * 260 + b''' Thin glyph suffix</td></tr>
<tr><td>Long row tail</td></tr></table>
<h2>Ordinary next table</h2>
<table><tr><td>Simple left</td><td>Simple right</td></tr><tr><td>Next simple</td><td>Final marker</td></tr></table>
'''

SCRIPT = '''TBDEBUG 1
ON_FAILURE_SHOT unavailable
OPEN {base}/page
WAIT COMPLETE 15000
ASSERT_VISIBLE "Area axis"
ASSERT_VISIBLE "Group axis"
ASSERT_VISIBLE "Mode axis"
ASSERT_VISIBLE "Result axis"
ASSERT_VISIBLE "Spanning label"
ASSERT_VISIBLE "Fixed mode"
ASSERT_VISIBLE "Initial result"
ASSERT_VISIBLE "Next result link"
ASSERT_VISIBLE "Released mode"
ASSERT_VISIBLE "Third result"
ASSERT_VISIBLE "Reset left"
ASSERT_VISIBLE "Interior hold"
ASSERT_VISIBLE "Second mode"
ASSERT_VISIBLE "Interior left"
ASSERT_VISIBLE "Interior next"
ASSERT_VISIBLE "Interior result"
SHOT before
CLICK_READER 65 149
ASSERT_VISIBLE "Next result link"
DRAG_READER 215 149 505 174
ASSERT_SELECTED "Next result link"
ASSERT_SELECTED "Released mode"
CLICK_READER 65 149
CLICK_TEXT "Next result link"
WAIT COMPLETE 10000
ASSERT_VISIBLE "Linked reference"
BACK
WAIT COMPLETE 10000
ASSERT_VISIBLE "Next result link"
ASSERT_VISIBLE "Released mode"
ASSERT_VISIBLE "Interior next"
SHOT returned
JUMP "Unsupported overlap"
ASSERT_VISIBLE "Overlapping cells"
ASSERT_TEXT "Overlapping cells | Still readable"
ASSERT_TEXT "Overlong hard row | iiiiiiiiiiii"
ASSERT_VISIBLE "Thin glyph suffix"
ASSERT_VISIBLE "Long row tail"
ASSERT_VISIBLE "Simple right"
ASSERT_VISIBLE "Final marker"
SHOT fallback
EXIT
'''


def assess(log, result):
    assert re.search(r'table-rowspan rows=0-6 cols=4 fit=1$', log, re.M), log
    assert 'native-fallback' not in log and 'flow-fallback' not in log, log
    probes = {}
    for label, line, x, y in re.findall(r'layout-probe (.*?) rows=\d+ pending=0 top=\d+ line=(\d+) x=(\d+) y=(\d+) visible=1', log):
        probes.setdefault(label, []).append((int(line), int(x), int(y)))
    def x(label):
        return probes[label][0][1]
    assert x('Area axis') == x('Spanning label') == x('Reset left') == x('Interior left'), probes
    assert x('Group axis') == x('Interior hold') > x('Area axis'), probes
    assert x('Mode axis') == x('Fixed mode') == x('Released mode') == x('Interior next') > x('Group axis'), probes
    assert x('Result axis') == x('Initial result') == x('Next result link') == x('Third result') == x('Interior result'), probes
    assert x('Simple right') == x('Final marker'), probes
    for label in ('Next result link', 'Released mode', 'Interior next'):
        assert len(set(probes[label])) == 1 and len(probes[label]) >= 2, probes
    frame = None
    frames = []
    for name in ('before', 'returned'):
        shot, = result.glob(f'*-{name}.bmp')
        with Image.open(shot) as img:
            rgb = img.convert('RGB')
            frames.append(rgb.crop((24, 100, 980, 650)))
            if name == 'before':
                frame = rgb
    assert not ImageChops.difference(*frames).getbbox(), 'Back changed table pixels'
    def y(label):
        return probes[label][0][2] + 108
    start = x('Area axis') + 208
    edge = frame.getpixel((start, y('Area axis')))
    assert edge in ((232, 229, 227), (221, 225, 230)), edge
    verticals = [xx for xx in range(start, start+600) if frame.getpixel((xx, y('Area axis')+17)) == edge]
    left, inner, middle, right, outer = verticals
    assert left == start < inner < middle < right < outer
    for xx, expected in ((inner, False), (middle, True), (right, True)):
        assert (frame.getpixel((xx, y('Next result link')+12)) == edge) == expected, verticals
    for xx, expected in (((left+inner)//2, False), ((middle+right)//2, False), ((right+outer)//2, True)):
        assert (frame.getpixel((xx, y('Next result link')-1)) == edge) == expected, verticals
    assert frame.getpixel(((middle+right)//2, y('Released mode')-1)) == edge
    assert frame.getpixel(((left+inner)//2, y('Reset left')-1)) == edge
    print('PASS: zero/positive row spans, shared border pixels, drag/link hit, section reset, collision fallback and Back')


if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('exe', type=Path)
    p.add_argument('--guest', action='store_true')
    args = p.parse_args()
    execute(args.exe, args.guest, {'/page': PAGE, '/target': b'<h1>Linked reference</h1>'}, SCRIPT,
            {'/page': 1, '/target': 1}, assess, 'table-rowspan')
