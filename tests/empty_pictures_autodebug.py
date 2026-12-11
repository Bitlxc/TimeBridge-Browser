"""Missing consecutive thumbnails compact without erasing image-link fallbacks."""
import argparse
from io import BytesIO
from pathlib import Path
import re

from PIL import Image, ImageChops
from table_row_boundaries_autodebug import execute


def png(color):
    buf = BytesIO()
    Image.new('RGB', (32, 32), color).save(buf, 'PNG')
    return buf.getvalue(), 'image/png'


COLORS = ((32, 181, 77), (74, 109, 217))

def picture(src, alt=''):
    return f'<img width="32" height="32" src="/{src}.png" alt="{alt}">'


def pages():
    return {'/gallery': ('<h1>Thumbnails and fallback</h1><p><a href="#missing">Go to missing group</a></p>'
                         '<p>Gallery begins</p>' + picture('green') + picture('bad1') + picture('blue') +
                         '<a id="missing"></a>' + picture('bad2') + ''.join(picture('skip%d' % i) for i in range(24)) +
                         '<p>Footer after thumbnails</p><a href="/target">' + picture('linked') + '</a>' +
                         picture('caption', 'Explicit alternate label') + '<p>Last paragraph</p>').encode('ascii'),
            '/green.png': png(COLORS[0]), '/blue.png': png(COLORS[1]),
            '/bad1.png': (b'invalid', 'image/png'), '/bad2.png': (b'invalid', 'image/png'),
            '/target': b'<h1>Image link destination</h1>'}


SCRIPT = '''TBDEBUG 1
ON_FAILURE_SHOT failure
OPEN {base}/gallery
WAIT COMPLETE 15000
ASSERT_VISIBLE "Gallery begins"
ASSERT_VISIBLE "Footer after thumbnails"
ASSERT_VISIBLE "Open image link"
ASSERT_VISIBLE "Explicit alternate label"
ASSERT_VISIBLE "Last paragraph"
SHOT before
CLICK_TEXT "Open image link"
WAIT COMPLETE 10000
ASSERT_VISIBLE "Image link destination"
BACK
WAIT COMPLETE 10000
ASSERT_VISIBLE "Gallery begins"
ASSERT_VISIBLE "Footer after thumbnails"
SHOT returned
CLICK_TEXT "Go to missing group"
ASSERT_VISIBLE "Image unavailable"
ASSERT_VISIBLE "Footer after thumbnails"
SHOT anchor
EXIT
'''
OLD = '''TBDEBUG 1
ON_FAILURE_SHOT failure
OPEN {base}/gallery
WAIT COMPLETE 15000
ASSERT_VISIBLE "Gallery begins"
SHOT before
JUMP "Footer after thumbnails"
ASSERT_VISIBLE "Footer after thumbnails"
SHOT returned
JUMP "Last paragraph"
ASSERT_VISIBLE "Last paragraph"
SHOT anchor
EXIT
'''


def assess(log, result, baseline):
    assert 'native-fallback' not in log and 'flow-fallback' not in log, log
    rows = int(re.search(r'layout-probe Gallery begins rows=(\d+)', log)[1])
    def frame(label):
        with Image.open(next(result.glob(f'*-{label}.bmp'))) as img:
            return img.convert('RGB').crop((24, 100, 998, 696))
    before = frame('before')
    for color in COLORS:
        assert sum(p == color for p in before.getdata()) == 1024, color
    if baseline:
        assert rows >= 30, rows
    else:
        assert rows < 20, rows
        assert not ImageChops.difference(before, frame('returned')).getbbox()
    print('PASS: visible decoded small images; rows=', rows, 'baseline=', baseline)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('exe', type=Path)
    parser.add_argument('--guest', action='store_true')
    parser.add_argument('--baseline', action='store_true')
    parser.add_argument('--four-only', action='store_true', help='replay the pre-packed-gallery build')
    args = parser.parse_args()
    hits = {'/gallery': 1, '/green.png': 1, '/blue.png': 1, '/bad1.png': 1, '/bad2.png': 1}
    if not args.baseline:
        hits['/target'] = 1
        if not args.four_only:
            hits.update({f'/skip{i}.png': 1 for i in range(16)})
    execute(args.exe, args.guest, pages(), OLD if args.baseline else SCRIPT, hits,
            lambda log, result: assess(log, result, args.baseline), 'empty-pictures')
