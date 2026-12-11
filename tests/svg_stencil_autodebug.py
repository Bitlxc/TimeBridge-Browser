"""Exercise local SVG instancing and binary mask pixels on desktop/Win98."""
import argparse
from pathlib import Path

from PIL import Image, ImageChops
from table_row_boundaries_autodebug import execute

OPEN = b'<svg xmlns="http://www.w3.org/2000/svg" width="64" height="64">'
SVG = OPEN + b'''<defs>
  <mask id="trim"><rect width="64" height="64" fill="white"/>
    <rect id="hole" x="16" y="22" width="16" height="16"/>
    <use href="#hole" x="8"/>
  </mask>
  <g id="tile"><rect width="8" height="8"/></g>
</defs>
<g mask="url(#trim)">
  <path d="M8 10 H56 V56 H8 Z" fill="#d34327" stroke="#d34327" stroke-width="4" stroke-linejoin="round"/>
</g>
<use href="#tile" transform="translate(4 1)" fill="#138fbe"/>
</svg>'''
EXTERNAL = OPEN + b'<use href="/not-requested.svg#tile"/></svg>'
PAGES = {
    '/article': b'<h1>Stencil test article</h1><img src="/stencil.svg" alt="Unsupported stencil">'
                b'<p><a href="/next">Go to next article</a></p><img src="/external.svg" alt="External use rejected">',
    '/stencil.svg': (SVG, 'image/svg+xml'),
    '/external.svg': (EXTERNAL, 'image/svg+xml'),
    '/next': b'<h1>Next page title</h1>',
}
SCRIPT = '''TBDEBUG 1
ON_FAILURE_SHOT unavailable
OPEN {base}/article
WAIT COMPLETE 15000
LOG stencil-image
ASSERT_ABSENT "Unsupported stencil"
ASSERT_VISIBLE "External use rejected"
SHOT before
CLICK_TEXT "Go to next article"
WAIT COMPLETE 15000
ASSERT_VISIBLE "Next page title"
BACK
WAIT COMPLETE 15000
ASSERT_VISIBLE "Stencil test article"
SHOT returned
EXIT
'''


def assess(log, result):
    first, back = [Image.open(next(result.glob(f'*-{label}.bmp'))).convert('RGB').crop((24, 100, 1000, 718))
                   for label in ('before', 'returned')]
    assert ImageChops.difference(first, back).getbbox() is None
    red, blue, bg = (211, 67, 39), (19, 143, 190), (253, 252, 251)
    color = first.load()
    blue_pixels = [(x, y) for y in range(first.height) for x in range(first.width) if color[x, y] == blue]
    x0 = min(x for x, _ in blue_pixels) - 4
    y0 = min(y for _, y in blue_pixels) - 1
    assert len(blue_pixels) == 64
    for dx, dy, want in ((7, 32, red), (5, 32, bg), (12, 30, red), (18, 30, bg),
                         (26, 30, bg), (36, 30, bg), (42, 30, red), (26, 40, red)):
        assert color[x0 + dx, y0 + dy] == want, (dx, dy, color[x0 + dx, y0 + dy], want)
    assert 'IMG stencil.svg: decoded' in log and 'IMG external.svg: decode failed' in log
    print('PASS: instanced tile, same-color stroke, overlapping holes, no external SVG GET and identical Back pixels')


if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('exe', type=Path)
    p.add_argument('--guest', action='store_true')
    p.add_argument('--baseline', action='store_true')
    a = p.parse_args()
    if a.baseline:
        commands = SCRIPT.replace('ASSERT_ABSENT "Unsupported stencil"', 'ASSERT_VISIBLE "Unsupported stencil"')
        judge = lambda *_: print('Reproduced: unsupported image stayed as alt text')
    else:
        commands, judge = SCRIPT, assess
    execute(a.exe, a.guest, PAGES, commands, {path: 1 for path in PAGES}, judge, 'svg-stencil')
