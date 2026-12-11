"""Compare default labels of native HTML selects and retain the surrounding reader flow."""
import argparse
from pathlib import Path

from PIL import Image, ImageChops

from table_row_boundaries_autodebug import execute

DEBIAN = 'https://packages.debian.org/index'

BEFORE = '''ASSERT_ABSENT "Distribution:"
ASSERT_ABSENT "bullseye-backports"
'''
ORIGIN_BEFORE = '''ASSERT_TEXT "Search package directories"
ASSERT_ABSENT "Distribution:"
JUMP "Search package directories"
ASSERT_VISIBLE "Search package directories"
'''
ORIGIN_AFTER = '''ASSERT_TEXT "Distribution: trixie Section: any"
ASSERT_ABSENT "experimental any Section:"
JUMP "Distribution: trixie Section: any"
ASSERT_VISIBLE "Distribution: trixie Section: any"
'''

AFTER = '''ASSERT_TEXT "Distribution: trixie Section: any"
ASSERT_ABSENT "bullseye-backports"
JUMP "Distribution: trixie Section: any"
ASSERT_VISIBLE "Distribution: trixie Section: any"
'''

PAGE = b'''<!doctype html><title>Filter sample</title><h1>Filter directory</h1>
<form method=get action="/unexpected"><p>Distribution: <select name=suite>
<option>bullseye-backports
<optgroup disabled label="Old editions"><option>Archived edition</optgroup>
<option selected=false value="ignored">Obsolete choice
<option selected label="trixie">Overridden caption
</select> Section: <select><option disabled>Unavailable<option>any</select>
<a href="/target">Read package guide</a></p></form>
<p>Multi options: <select multiple><option>Indigo list<option>Jade list</select></p>
<p>Sized options: <select size=2><option>Large item<option>Second item</select></p>
<p>Escaped option: <select><option selected>A &amp; B</select></p>
<p>Hidden select: <select style="display:none"><option>Invisible option</select>Safe continuation</p>
<p>Selected disabled option: <select><option>Normal item<option selected disabled>Locked choice</select></p>
<p>Empty label: <select><option selected label="   ">Blanked option</select>After empty label</p>
<p>Group candidate: <select><optgroup disabled><option>Disabled group option</optgroup><optgroup><option>Open group option</optgroup></select></p>
<p>Trailing link boundary:</p>'''


def assess(log, result):
    shots = sorted(result.glob('*.bmp'))
    assert len(shots) == 2, shots
    box = (0, 90, 1024, 736)
    before, after = [Image.open(shot).convert('RGB').crop(box) for shot in shots]
    assert ImageChops.difference(before, after).getbbox() is None, log
    print('PASS: filter state and Back pixels', flush=True)


def run(exe, guest, origin, baseline):
    opening = f'OPEN {DEBIAN}' if origin else 'OPEN {base}/filters'
    additional = '' if origin or baseline else '''ASSERT_ABSENT "Archived edition"
ASSERT_ABSENT "Obsolete choice"
ASSERT_ABSENT "Overridden caption"
ASSERT_ABSENT "Unavailable"
ASSERT_ABSENT "Invisible option"
ASSERT_ABSENT "Blanked option"
ASSERT_ABSENT "Disabled group option"
ASSERT_TEXT "A & B"
ASSERT_TEXT "Locked choice"
ASSERT_TEXT "Open group option"
ASSERT_TEXT "Safe continuation"
ASSERT_TEXT "After empty label"
ASSERT_TEXT "Indigo list"
ASSERT_TEXT "Jade list"
ASSERT_TEXT "Large item"
ASSERT_TEXT "Second item"
'''
    navigate = ('OPEN https://packages.debian.org/trixie/' if origin else ('OPEN {base}/target' if baseline else 'CLICK_TEXT "Read package guide"'))
    destination = ('ASSERT_TEXT "List of sections"' if origin else 'ASSERT_VISIBLE "Package guide arrived"')
    probes = (ORIGIN_BEFORE if baseline else ORIGIN_AFTER) if origin else (BEFORE if baseline else AFTER)
    commands = (f'TBDEBUG 1\nON_FAILURE_SHOT unavailable\n{opening}\nWAIT COMPLETE 45000\nLOG filters\n'
                + probes + additional + f'SHOT before\n{navigate}\nWAIT COMPLETE 20000\n{destination}\nBACK\n'
                'WAIT COMPLETE 20000\n' + probes + 'SHOT returned\nEXIT\n')
    execute(exe, guest, {'/filters': PAGE, '/target': b'<h1>Package guide arrived</h1>'}, commands,
            {} if origin else {'/filters': 1, '/target': 1}, assess, 'select-reader')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('exe', type=Path)
    parser.add_argument('--guest', action='store_true')
    parser.add_argument('--origin', action='store_true')
    parser.add_argument('--baseline', action='store_true')
    options = parser.parse_args()
    run(options.exe, options.guest, options.origin, options.baseline)
