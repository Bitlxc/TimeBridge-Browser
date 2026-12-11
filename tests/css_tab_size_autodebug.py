"""Verify author tab stops with Win98 screenshots, navigation and row probes."""
import argparse
from pathlib import Path
import re

from PIL import Image, ImageChops
from table_row_boundaries_autodebug import execute


HTML = b'''<!doctype html><meta charset="utf-8">
<style>section {tab-size:32px} .variable {--interval: 24px; tab-size:var(--interval)}
.normal {tab-size:4} .reset {tab-size:0}</style>
<h1>Author tab positions</h1>
<section><pre>\tFirst stop\n\t\t<a href="/target">Second stop</a>\nI\tMiddle stop</pre>
<pre class="variable">\tVariable stop</pre>
<pre class="normal">\tNumeric stop</pre><pre class="normal">    Space reference</pre>
<pre class="reset">\tZero stop</pre><pre>Origin reference</pre>
<pre style="width:54px;tab-size:48px">Q\tFollowing narrow text</pre></section>
<p>After all code</p>'''
MARKS = ('First stop', 'Second stop', 'Middle stop', 'Variable stop',
         'Numeric stop', 'Space reference', 'Zero stop', 'Origin reference')
COMMANDS = '\n'.join(f'ASSERT_VISIBLE "{m}"' for m in MARKS)
SCRIPT = f'''TBDEBUG 1
ON_FAILURE_SHOT failure
OPEN {{base}}/code
WAIT COMPLETE 15000
{COMMANDS}
ASSERT_TEXT "After all code"
SHOT before
CLICK_TEXT "Second stop"
WAIT COMPLETE 12000
ASSERT_VISIBLE "Next article"
BACK
WAIT COMPLETE 12000
{COMMANDS}
SHOT returned
JUMP "After all code"
ASSERT_VISIBLE "After all code"
EXIT
'''


def check(log, path):
    assert 'native-fallback' not in log and 'flow-fallback' not in log, log
    pattern = '|'.join(map(re.escape, MARKS))
    probes = re.findall(rf'layout-probe ({pattern}) rows=(\d+) pending=0 top=(\d+) '
                        r'line=(\d+) x=(\d+) y=(\d+) visible=1', log)
    before = probes[:len(MARKS)]
    assert [r[0] for r in before] == list(MARKS)
    assert probes[len(MARKS):] == [before[1], *before], probes
    x = {r[0]: int(r[4]) for r in before}
    base = x['Origin reference']
    assert x['First stop'] - base == x['Middle stop'] - base == 32, x
    assert x['Second stop'] - base == 64 and x['Variable stop'] - base == 24, x
    assert x['Numeric stop'] == x['Space reference'] > base and x['Zero stop'] == base, x
    images = []
    for name in ('before', 'returned'):
        source, = path.glob(f'*-{name}.bmp')
        with Image.open(source) as im:
            images.append(im.convert('RGB').crop((0, 90, 830, 710)))
    assert not ImageChops.difference(*images).getbbox()
    print('PASS authored pixel, numeric, zero, inherited and variable stops, narrow wrap, link and Back pixels')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('exe', type=Path)
    parser.add_argument('--guest', action='store_true')
    args = parser.parse_args()
    execute(args.exe, args.guest, {'/code': HTML, '/target': b'<h1>Next article</h1>'}, SCRIPT,
            {'/code': 1, '/target': 1}, check, 'css-tab-size')
