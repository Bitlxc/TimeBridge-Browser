"""Compare icon fallbacks to visible labels through native layout and Back."""
import argparse
from pathlib import Path

from PIL import Image, ImageChops

from table_row_boundaries_autodebug import execute


PAGE = b'''<!doctype html><meta charset="utf-8"><h1>Platform notes</h1>
<p>For <label title="  Linux/macOS  "> &#xf17c/&#xf179 </label> use the first command.</p>
<p><a href="/target" aria-label="Windows reference" title="Wrong name">&#61818</a></p>
<p><label title="Preserve caption">Already readable</label><label hidden title="Hidden name">&#xf17a;</label></p>'''
REFERENCE = (PAGE.replace(b' &#xf17c/&#xf179 ', b'Linux/macOS ' )
                 .replace(b'&#61818', b'Windows reference'))
COMMANDS = '''TBDEBUG 1
ON_FAILURE_SHOT failure
OPEN {base}/icons
WAIT COMPLETE 15000
ASSERT_VISIBLE "For Linux/macOS use the first command."
ASSERT_VISIBLE "Windows reference"
ASSERT_VISIBLE "Already readable"
ASSERT_ABSENT "Wrong name"
ASSERT_ABSENT "Preserve caption"
ASSERT_ABSENT "Hidden name"
SHOT icons
CLICK_TEXT "Windows reference"
WAIT COMPLETE 15000
ASSERT_VISIBLE "Platform reference destination"
BACK
WAIT COMPLETE 15000
ASSERT_VISIBLE "Windows reference"
SHOT returned
OPEN {base}/reference
WAIT COMPLETE 15000
ASSERT_VISIBLE "Windows reference"
SHOT reference
EXIT
'''


def assess(log, result):
    def frame(name):
        shot, = result.glob(f'*-{name}.bmp')
        with Image.open(shot) as image:
            return image.convert('RGB').crop((24, 100, 1000, 694))

    icons = frame('icons')
    for name in ('returned', 'reference'):
        assert ImageChops.difference(icons, frame(name)).getbbox() is None, name
    print('PASS: visible icon labels equal literal text; click and Back restore pixels with no extra GET')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('exe', type=Path)
    parser.add_argument('--guest', action='store_true')
    args = parser.parse_args()
    pages = {'/icons': PAGE, '/reference': REFERENCE, '/target': b'<h1>Platform reference destination</h1>'}
    execute(args.exe, args.guest, pages, COMMANDS, dict.fromkeys(pages, 1), assess, 'icon-labels')
