"""Check a padded auto-width Flex item using desktop or Win98 native lanes."""
import argparse
from pathlib import Path
import re

from PIL import Image, ImageChops
from table_row_boundaries_autodebug import execute

CSS = '''<style>
:root { --rail-size:200px; }
.wrapper { display:flex; gap:17px; width:520px; }
.wrapper.narrow { width:280px; }
nav { flex:0 0 var(--rail-size); width:var(--rail-size); position:sticky; }
main { flex-grow:1; min-width:0; padding:0 15px 0 45px; }
.skip { position:absolute; }
.handle { position:fixed; display:flex; width:9px; }
</style>'''
SKIP = '<a class="skip" href="/target">Skip remains available</a>'
HANDLE = '<div class="handle"></div>'
RAIL = '<nav><p>Sidebar marker</p></nav>'
BODY = ('<main><p><a href="/target">Main text marker</a></p>'
        '<p>Ordinary block in the main lane</p></main>')


def page(*parts, narrow=False):
    return ('<!doctype html><html><head>' + CSS + '</head><body><div class="wrapper' +
            (' narrow' if narrow else '') + '">' + ''.join(parts) + '</div></body></html>').encode('ascii')


PAGES = {
    '/right': page(SKIP, RAIL, HANDLE, BODY),
    '/left': page(SKIP, BODY, HANDLE, RAIL),
    '/narrow': page(RAIL, HANDLE, BODY, narrow=True),
    '/interposed': page(RAIL, '<div class="handle">Visible fixed note</div>', BODY),
    '/target': b'<h1>Linked destination</h1>',
}

SCRIPT = '''TBDEBUG 1
ON_FAILURE_SHOT unavailable
OPEN {base}/right
WAIT COMPLETE 15000
ASSERT_VISIBLE "Skip remains available"
ASSERT_VISIBLE "Sidebar marker"
ASSERT_VISIBLE "Main text marker"
ASSERT_VISIBLE "Ordinary block in the main lane"
SHOT before
CLICK_TEXT "Main text marker"
WAIT COMPLETE 15000
ASSERT_VISIBLE "Linked destination"
BACK
WAIT COMPLETE 15000
ASSERT_VISIBLE "Sidebar marker"
ASSERT_VISIBLE "Main text marker"
SHOT returned
OPEN {base}/left
WAIT COMPLETE 15000
ASSERT_VISIBLE "Sidebar marker"
ASSERT_VISIBLE "Main text marker"
OPEN {base}/narrow
WAIT COMPLETE 15000
ASSERT_VISIBLE "Sidebar marker"
ASSERT_VISIBLE "Main text marker"
OPEN {base}/interposed
WAIT COMPLETE 15000
ASSERT_VISIBLE "Sidebar marker"
ASSERT_VISIBLE "Visible fixed note"
ASSERT_VISIBLE "Main text marker"
EXIT
'''


def assess(log, result, baseline):
    points = [(name, int(x), int(y)) for name, x, y in re.findall(
        r'layout-probe (.*?) rows=\d+ pending=0 top=\d+ line=\d+ x=(\d+) y=(\d+) visible=1', log)]
    rail, main, child = points[1:4]
    left_rail, left_main, narrow_rail, narrow_main, mixed_rail, mixed_note, mixed_main = points[-7:]
    assert rail == points[6] and main == points[7], points
    if baseline:
        assert main[2] > rail[2] and left_rail[2] > left_main[2], points
        print('Reproduced: both padded pairs rendered as a single vertical stream')
    else:
        assert main[1] - rail[1] == 200 + 17 + 45 and main[2] == rail[2], points
        assert child[1] == main[1] and child[2] > main[2], points
        assert left_rail[1] - left_main[1] == 520 - 200 - 45 and left_rail[2] == left_main[2], points
        assert narrow_main[2] > narrow_rail[2], points
        assert mixed_main[2] > mixed_note[2] > mixed_rail[2], points
        print('PASS: both track orders, exact padding replacement, narrow/interposed fallback and Back pixels')
    before, after = [Image.open(next(result.glob(f'*-{name}.bmp'))).convert('RGB').crop((24, 100, 1000, 718))
                     for name in ('before', 'returned')]
    assert ImageChops.difference(before, after).getbbox() is None


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('exe', type=Path)
    parser.add_argument('--guest', action='store_true')
    parser.add_argument('--baseline', action='store_true')
    args = parser.parse_args()
    execute(args.exe, args.guest, PAGES, SCRIPT, {name: 1 for name in PAGES},
            lambda log, result: assess(log, result, args.baseline), 'flex-insets')
