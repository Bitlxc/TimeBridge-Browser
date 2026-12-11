"""Sparse author-capped thumbnails reuse existing pixels, without changing fit."""
import argparse
from collections import Counter
from io import BytesIO
from pathlib import Path
import re

from PIL import Image, ImageChops

from table_row_boundaries_autodebug import execute


COLORS = [(23, 73, 157), (198, 45, 70), (43, 141, 93), (224, 159, 28)]
LOGO = (170, 45, 202)
HEART = (209, 39, 130)
TALL = (19, 151, 196)


def png(color, width, height):
    out = BytesIO()
    Image.new('RGB', (width, height), color).save(out, 'PNG')
    return out.getvalue(), 'image/png'


def page(extra):
    base = ''.join(f'<img src="/base{i}.png" width="84" height="32" alt="Base {i}">'
                   for i in range(4))
    return ('<!doctype html><meta charset="utf-8"><style>'
            '.panel{width:280px}.panel img{width:100%;max-width:72px}'
            '.panel img.heart{max-width:64px}</style>'
            '<h1>Photo directory</h1>' + base + '<div class="panel">' + extra +
            '</div><p><a href="/target">Open directory entry</a></p>'
            + '<p>Additional catalogue text</p>' * 35).encode('ascii')


def run(exe, guest, baseline):
    assets = {
        '/positive': page('<img src="/extra.png" alt="Logo fallback">'
                          '<img class="heart" src="/heart.svg" alt="Heart fallback">'),
        '/negative': page('<img src="/tall.png" alt="Tall fallback">'
                          '<img style="max-width:none" src="/uncapped.svg" alt="Wide fallback">'),
        '/extra.png': png(LOGO, 144, 96),
        '/tall.png': png(TALL, 72, 152),
        '/heart.svg': (b'<svg xmlns="http://www.w3.org/2000/svg" width="128" height="80">'
                       b'<rect width="128" height="80" fill="#d12782"/></svg>', 'image/svg+xml'),
        '/target': b'<h1>Entry destination</h1>',
    }
    assets.update({f'/base{i}.png': png(color, 84, 32) for i, color in enumerate(COLORS)})
    verb = 'ASSERT_VISIBLE' if baseline else 'ASSERT_ABSENT'
    script = f'''TBDEBUG 1
ON_FAILURE_SHOT failure
OPEN {{base}}/positive
WAIT FIRST_PAINT 15000
LOG sparse-first
WAIT COMPLETE 18000
LOG sparse-complete
ASSERT_VISIBLE "Photo directory"
ASSERT_VISIBLE "Open directory entry"
SHOT before
CLICK_TEXT "Open directory entry"
WAIT TEXT 10000 "Entry destination"
BACK
WAIT COMPLETE 15000
SHOT back
OPEN {{base}}/negative
WAIT COMPLETE 18000
ASSERT_VISIBLE "Photo directory"
SHOT negative
EXIT
'''
    hits = Counter({'/positive': 1, '/negative': 1, '/target': 1})
    hits.update({f'/base{i}.png': 2 for i in range(3)})
    if not baseline:
        hits.update(('/extra.png', '/heart.svg', '/tall.png'))

    def assess(log, result):
        def frame(label):
            with Image.open(next(result.glob(f'*-{label}.bmp'))) as image:
                return image.convert('RGB').crop((24, 100, 998, 696))
        before, back, negative = (frame(label) for label in ('before', 'back', 'negative'))
        assert ImageChops.difference(before, back).getbbox() is None
        colors = Counter(before.getdata())
        rejected = Counter(negative.getdata())
        for color in COLORS[:3]:
            assert colors[color] == rejected[color] == 84 * 32, (color, colors[color], rejected[color])
        assert colors[LOGO] == (0 if baseline else 72 * 48), colors[LOGO]
        if not baseline:
            assert re.search(r'resource SMALL heart\.svg: decoded responsive thumbnail', log)
        assert rejected[TALL] in (0, 72 * 152)
        for label in ('first', 'complete'):
            assert re.search(rf'^(\d+) ms .* sparse-{label}', log, re.M), label
        print('PASS: unchanged base and Back pixels, native CSS fit, bounded requests and oversized fallback')

    execute(exe, guest, assets, script, hits, assess, 'responsive-picture-tail')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('exe', type=Path)
    parser.add_argument('--guest', action='store_true')
    parser.add_argument('--baseline', action='store_true')
    args = parser.parse_args()
    run(args.exe, args.guest, args.baseline)
