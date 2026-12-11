"""Compare fixed Flex wrap with source fallback and test paint-only height."""

import argparse
from pathlib import Path
import re

from PIL import Image, ImageChops
from table_row_boundaries_autodebug import execute


def sample(height, reverse=False):
    return f'''<!doctype html><style>
.axis {{ display:flex; flex-flow:var(--layout,{'wrap-reverse' if reverse else 'wrap'} row); width:180px;
 height:{height}px; gap:10px 20px; background:#e02030; }}
.axis div {{ width:80px; height:50px; background:#196230; color:white; }}
.axis .short {{ height:40px; background:#3a4c88; }}
a {{ color:white; }}
</style><div class=axis><div>First tile</div><div class=short>Second</div>
<div>Third tile</div><div><a href=/next>Fourth</a></div></div>
<div>After tiles</div>'''.encode('ascii')


PAGES = {'/fixed': sample(110), '/unmatched': sample(135),
         '/next': b'<!doctype html><h1>Link destination</h1>'}

SCRIPT = '''TBDEBUG 1
ON_FAILURE_SHOT unavailable
OPEN {base}/fixed
WAIT COMPLETE 15000
ASSERT_VISIBLE "First tile"
ASSERT_VISIBLE "Second"
ASSERT_VISIBLE "Third tile"
ASSERT_VISIBLE "Fourth"
ASSERT_VISIBLE "After tiles"
SHOT initial
CLICK_READER 110 98
ASSERT_VISIBLE "After tiles"
CLICK_TEXT "Fourth"
WAIT COMPLETE 15000
ASSERT_VISIBLE "Link destination"
BACK
WAIT COMPLETE 15000
ASSERT_VISIBLE "Fourth"
SHOT returned
OPEN {base}/unmatched
WAIT COMPLETE 15000
ASSERT_VISIBLE "First tile"
ASSERT_VISIBLE "Second"
ASSERT_VISIBLE "Third tile"
ASSERT_VISIBLE "Fourth"
EXIT
'''


def assess(log, path, reverse=False):
    found = re.findall(r'layout-probe (.*?) rows=\d+ pending=0 top=0 line=\d+ x=(\d+) y=(\d+) visible=1', log)
    (a, b, c, d, after), fallback = found[:5], found[-4:]
    assert c[2] == d[2], found
    if reverse:
        assert int(a[2])-int(c[2]) == 60 and int(b[2])-int(a[2]) == 10, found
    else:
        assert a[2] == b[2] and int(c[2])-int(a[2]) == 60, found
    assert int(b[1])-int(a[1]) == int(d[1])-int(c[1]) == 100, found
    assert int(after[2])-max(int(c[2]),int(a[2])) >= 50, found
    assert len({row[1] for row in fallback}) == 1 and len({row[2] for row in fallback}) == 4, fallback
    frames = []
    for label in ('initial', 'returned'):
        with Image.open(next(path.glob(f'*-{label}.bmp'))) as image:
            frame = image.convert('RGB')
            with frame.crop((24,104,992,700)) as body:
                red_pixels = [i for i, rgb in enumerate(body.getdata()) if rgb == (224,32,48)]
                assert red_pixels, 'Missing axis background'
                left = 24 + min(i % body.width for i in red_pixels)
                top = 104 + red_pixels[0] // body.width
                frames.append(frame.crop((left,top,left+180,top+122)))
    assert not ImageChops.difference(*frames).getbbox()
    green, blue, red = (25,98,48), (58,76,136), (224,32,48)
    probes = ((40,49,green), (120,49,green), (40,59,red), (120,69,red), (120,70,blue),
              (40,109,green), (120,109,blue)) if reverse else (
              (40,49,green), (120,39,blue), (120,40,red), (40,59,red), (40,109,green), (120,109,green))
    for x,y,color in probes:
        assert frames[0].getpixel((x,y)) == color, (x,y,frames[0].getpixel((x,y)))
    print('PASS exact row heights, nonselectable blank, gap and short-item paint, click, Back and unsupported cross allocation')


if __name__ == '__main__':
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('exe', type=Path)
    cli.add_argument('--guest', action='store_true')
    cli.add_argument('--reverse', action='store_true')
    args = cli.parse_args()
    pages, script = PAGES, SCRIPT
    if args.reverse:
        def short_sample(height):
            return sample(height, True).replace(b'First tile', b'First').replace(b'Third tile', b'Third')
        pages = {**PAGES, '/fixed': short_sample(110), '/unmatched': short_sample(135)}
        script = script.replace('First tile', 'First').replace('Third tile', 'Third')
        script = script.replace('CLICK_READER 110 98', '''CLICK_READER 110 66
ASSERT_VISIBLE "After tiles"
DRAG_READER 8 80 165 18
ASSERT_SELECTED "Second"
ASSERT_SELECTED "Third"
ASSERT_VISIBLE "First"
CLICK_READER 110 66''')
    execute(args.exe, args.guest, pages, script, dict.fromkeys(pages,1),
            lambda log, path: assess(log, path, args.reverse), 'flex-reverse-wrap' if args.reverse else 'flex-fixed-wrap')
