"""Verify repeated image references reuse the four decoded article surfaces."""
import argparse
from collections import Counter
from io import BytesIO
from pathlib import Path

from PIL import Image, ImageChops

from table_row_boundaries_autodebug import execute


COLORS = [(23, 91, 177), (207, 57, 83), (39, 151, 96), (231, 178, 31)]
ENTRIES = [0, 1, 2, 3, 0, 1]


def png(color):
    stream = BytesIO()
    Image.new('RGB', (48, 40), color).save(stream, 'PNG')
    return stream.getvalue(), 'image/png'


def page_set():
    assets = {f'/image{i}.png': png(color) for i, color in enumerate(COLORS)}
    html = '<h1>Repeated image surface check</h1>'
    for index, image in enumerate(ENTRIES):
        html += (f'<img src="/image{image}.png" width="48" height="40" '
                 f'alt="Image reference {index}">')
    html += '<p><a href="/target">Open history target</a></p>'
    assets['/repeated'] = (html.encode('ascii'), 'text/html; charset=utf-8')
    assets['/target'] = b'<h1>History target reached</h1>'
    return assets


SCRIPT = '''TBDEBUG 1
ON_FAILURE_SHOT failure
OPEN {base}/repeated
WAIT COMPLETE 18000
ASSERT_VISIBLE "Repeated image surface check"
ASSERT_VISIBLE "Open history target"
SHOT repeated
CLICK_TEXT "Open history target"
WAIT TEXT 10000 "History target reached"
BACK
WAIT COMPLETE 18000
ASSERT_VISIBLE "Repeated image surface check"
SHOT back
EXIT
'''


def assess(log, result):
    with Image.open(next(result.glob('*-repeated.bmp'))) as image:
        before = image.convert('RGB').crop((24, 100, 998, 696))
    with Image.open(next(result.glob('*-back.bmp'))) as image:
        back = image.convert('RGB').crop((24, 100, 998, 696))
    assert ImageChops.difference(before, back).getbbox() is None
    pixels = list(before.getdata())
    for index, color in enumerate(COLORS):
        expected = ENTRIES.count(index) * 48 * 40
        assert pixels.count(color) == expected, (color, pixels.count(color), expected)
    print('PASS four image fetches, repeated pixels and pixel-exact Back')


def run(exe, guest):
    expected = {'/repeated': 1, '/target': 1}
    expected.update({f'/image{i}.png': 1 for i in range(4)})
    execute(exe, guest, page_set(), SCRIPT, Counter(expected), assess, 'repeated-image')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('exe', type=Path)
    parser.add_argument('--guest', action='store_true')
    args = parser.parse_args()
    run(args.exe, args.guest)
