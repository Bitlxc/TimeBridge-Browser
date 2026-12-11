"""Check bounded two-track Grid rows in the desktop or Win98 reader."""
import argparse
from pathlib import Path
import re

from PIL import Image, ImageChops
from table_row_boundaries_autodebug import execute


RED = '#b61e57'
CSS = '''<style>
.grid { display:grid; width:520px; grid-template-columns: 3fr 2fr;
        align-items:center; gap:19px 20px; line-height:28px; }
.narrow { width:80px; }
.reverse { order:-2; }
.picture { text-align:center; }
.single { grid-template-columns:1fr; }
</style>'''
ART = f'''<svg xmlns="http://www.w3.org/2000/svg" width="120" height="46">
<rect width="120" height="46" fill="{RED}"/></svg>'''.encode('ascii')


def html(items, classes='', extra=''):
    return (f'<!doctype html><html><head>{CSS}{extra}</head><body>'
            f'<div class="grid {classes}">{items}</div><div>After grid marker</div></body></html>').encode('ascii')


PAGES = {
    '/row': html('<div><div>Tall first line</div><div>Middle line</div><div>Tall last line</div></div>'
                 '<div class="picture"><img src="/picture.svg" alt="Missing tile"></div>'
                 '<div>Third tile</div><div><a href="/target">Fourth tile link</a></div><div>Fifth tile</div>'),
    '/reverse': html('<div>First in source</div><div class="reverse">Second in source</div>'),
    '/narrow': html('<div>Narrow first</div><div class="reverse">Narrow second</div>', 'narrow'),
    '/single': html('<div>Responsive first</div><div class="reverse">Responsive second</div>', '',
                    '<style>@media (max-width:1100px) {.grid {grid-template-columns:1fr}}</style>'),
    '/unsupported': html(''.join(f'<div>Quota tile {i}</div>' for i in range(1, 10))),
    '/picture.svg': (ART, 'image/svg+xml'),
    '/target': b'<h1>Grid link destination</h1>',
}

SCRIPT = '''TBDEBUG 1
ON_FAILURE_SHOT unavailable
OPEN {base}/row
WAIT COMPLETE 15000
ASSERT_VISIBLE "Tall first line"
ASSERT_VISIBLE "Middle line"
ASSERT_VISIBLE "Tall last line"
ASSERT_VISIBLE "Third tile"
ASSERT_VISIBLE "Fourth tile link"
ASSERT_VISIBLE "Fifth tile"
ASSERT_VISIBLE "After grid marker"
SHOT row
CLICK_TEXT "Fourth tile link"
WAIT COMPLETE 15000
ASSERT_VISIBLE "Grid link destination"
BACK
WAIT COMPLETE 15000
ASSERT_VISIBLE "Third tile"
ASSERT_VISIBLE "Fourth tile link"
SHOT returned
OPEN {base}/reverse
WAIT COMPLETE 15000
ASSERT_VISIBLE "First in source"
ASSERT_VISIBLE "Second in source"
OPEN {base}/narrow
WAIT COMPLETE 15000
ASSERT_VISIBLE "Narrow first"
ASSERT_VISIBLE "Narrow second"
OPEN {base}/single
WAIT COMPLETE 15000
ASSERT_VISIBLE "Responsive first"
ASSERT_VISIBLE "Responsive second"
OPEN {base}/unsupported
WAIT COMPLETE 15000
ASSERT_VISIBLE "Quota tile 1"
ASSERT_VISIBLE "Quota tile 2"
EXIT
'''


def assess(log, result, baseline):
    matches = re.findall(r'layout-probe (.*?) rows=\d+ pending=0 top=\d+ line=\d+ x=(\d+) y=(\d+) visible=1', log)
    p = {name: (int(x), int(y)) for name, x, y in matches}
    a, b, c, d, e = [p[k] for k in ('Tall first line', 'Tall last line', 'Third tile', 'Fourth tile link', 'Fifth tile')]
    shots = []
    for name in ('row', 'returned'):
        with Image.open(next(result.glob(f'*-{name}.bmp'))) as shot:
            shots.append(shot.convert('RGB').crop((24, 108, 992, 700)))
    assert not ImageChops.difference(*shots).getbbox()
    color = tuple(bytes.fromhex(RED[1:]))
    points = [(i % shots[0].width, i // shots[0].width) for i, px in enumerate(shots[0].getdata()) if px == color]
    assert len(points) == 120 * 46, len(points)
    left = min(x for x, _ in points)
    top = min(y for _, y in points)
    u, v = p['First in source'], p['Second in source']
    for key, other in (('Narrow first', 'Narrow second'), ('Responsive first', 'Responsive second'),
                       ('Quota tile 1', 'Quota tile 2')):
        assert p[key][0] == p[other][0] and p[key][1] < p[other][1], p
    if baseline:
        assert a[0] == c[0] == d[0] and a[1] < b[1] < top < c[1] < d[1] < e[1], (p, left, top)
        assert u[0] == v[0] and u[1] < v[1], p
        print('PASS baseline reproduction: centered and reordered Grid fall back to source stacks')
    else:
        assert a[0] == c[0] == e[0] and d[0] == c[0] + 320 and c[1] == d[1], p
        line = p['Middle line'][1] - a[1]
        assert b[1] - a[1] == 2 * line and top - a[1] == (3 * line - 46) // 2, (p, left, top)
        assert c[1] - a[1] == 3 * line + 19 and e[1] - c[1] == line + 19, p
        # The reader's 608 px editing surface is centered in the 1024 px capture.
        assert left == (1024 - 608) // 2 - 24 + d[0] + 40, (p, left)
        assert u[0] == v[0] + 320 and u[1] == v[1], p
        print(f'PASS two track sizes, pic center ({left},{top}), row spacing, reverse, fallback, link and Back')


if __name__ == '__main__':
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('exe', type=Path)
    cli.add_argument('--guest', action='store_true')
    cli.add_argument('--baseline', action='store_true')
    args = cli.parse_args()
    script = SCRIPT if args.baseline else SCRIPT.replace('SHOT row\n', '''SHOT row
DRAG_READER 0 114 488 114
ASSERT_SELECTED "Third tile"
ASSERT_SELECTED "Fourth tile link"
ASSERT_VISIBLE "Fifth tile"
CLICK_READER 210 114
''')
    execute(args.exe, args.guest, PAGES, script, {name: 1 for name in PAGES},
            lambda log, result: assess(log, result, args.baseline), 'grid-rows')
