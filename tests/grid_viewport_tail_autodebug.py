"""Exercise definite-height Grid or Flex, measured pixels, Back and natural overflow."""

import argparse
from pathlib import Path
import re

from PIL import Image, ImageChops

from table_row_boundaries_autodebug import execute


def page(middle, outer='', flex=False, main=''):
    axis = 'display:flex;flex-direction:column' if flex else 'display:grid;grid-template-rows:auto 1fr auto'
    return (f'''<!doctype html><html><head><meta charset=utf-8><style>
html,body,section{{height:100%;margin:0}}
div,header,main,footer{{font-size:16px;line-height:24px}}
.whole{{min-height:var(--fill,100%);{axis}}}
header,footer{{background:#423150;padding:8px;color:#fff}}
main{{background:#e4eaca;padding:6px;{main}}}
</style></head><body><section {outer}><div class=whole>
<header>Page header</header><main>{middle}</main>
<footer><a href=/next>Page endpoint</a></footer></div></section></body></html>''').encode('ascii')


SHORT = '<div>Body beginning</div>'
def long_page():
    return SHORT + ''.join(
        f'<div{styles}>Natural content row {n:03d}</div>'
        for n in range(700)
        for styles in [f' style="font-size:{18 + n % 2}px"' if 16 <= n < 240 else '']
    ) + '<div>Body ending</div>'


LONG = long_page()


def pages(flex):
    return {'/short': page(SHORT, flex=flex, main='flex:var(--grow,1)'),
            '/broken': page(SHORT, flex=flex, main='flex-grow:1;max-height:80px') if flex else
            page(SHORT, 'style="height:75%"'),
            '/long': page(LONG, flex=flex, main='flex-grow:1'),
            '/long-control': page(LONG, 'style="height:auto"', flex=flex, main='flex-grow:1'),
            '/next': b'<!doctype html><h1>Destination reached</h1>'}


SCRIPT = '''TBDEBUG 1
ON_FAILURE_SHOT unavailable
OPEN {base}/short
WAIT COMPLETE 15000
ASSERT_VISIBLE "Page header"
ASSERT_VISIBLE "Body beginning"
ASSERT_VISIBLE "Page endpoint"
SHOT whole
READER_HEIGHT 360
ASSERT_VISIBLE "Page endpoint"
SHOT shorter
READER_HEIGHT 580
ASSERT_VISIBLE "Page endpoint"
SHOT original
CLICK_READER 40 300
ASSERT_VISIBLE "Body beginning"
CLICK_TEXT "Page endpoint"
WAIT COMPLETE 15000
ASSERT_VISIBLE "Destination reached"
BACK
WAIT COMPLETE 15000
ASSERT_VISIBLE "Page endpoint"
SHOT back
OPEN {base}/broken
WAIT COMPLETE 15000
ASSERT_VISIBLE "Page endpoint"
SHOT broken
OPEN {base}/long
WAIT FIRST_PAINT 15000
ASSERT_VISIBLE "Page header"
ASSERT_UNLAID "Page endpoint"
WAIT COMPLETE 15000
JUMP "Body ending"
ASSERT_VISIBLE "Body ending"
ASSERT_VISIBLE "Page endpoint"
SHOT longtail
OPEN {base}/long-control
WAIT COMPLETE 15000
JUMP "Body ending"
ASSERT_VISIBLE "Body ending"
ASSERT_VISIBLE "Page endpoint"
SHOT controltail
EXIT
'''


def color_span(im, x, rgb):
    pixels = im.load()
    return [y for y in range(108, 689) if pixels[x, y] == rgb]


def assess(log, result):
    assert not re.search(r'(?:flow|native)-fallback', log), log
    images = {}
    for name in ('whole', 'shorter', 'original', 'back', 'broken', 'longtail', 'controltail'):
        with Image.open(next(result.glob(f'*-{name}.bmp'))) as frame:
            images[name] = frame.convert('RGB')
    footer = {name: color_span(im, 232, (66, 49, 80))[-1] for name, im in images.items()}
    print('Last footer pixels:', footer)
    assert footer['whole'] == footer['back'] == footer['original'] == 687, footer
    height = int(re.search(r'reader-height requested=360 actual=(\d+)', log)[1])
    assert abs(height-360) < 24 and footer['shorter'] == 107 + height and footer['broken'] < 300, footer
    assert images['whole'].getpixel((232, 400)) == (228, 234, 202)
    assert images['shorter'].getpixel((232, 400)) == (228, 234, 202)
    for mode in ('back', 'original'):
        assert not ImageChops.difference(images['whole'].crop((209,108,815,688)),
                                         images[mode].crop((209,108,815,688))).getbbox(), mode
    assert not ImageChops.difference(images['longtail'].crop((209,108,815,688)),
                                     images['controltail'].crop((209,108,815,688))).getbbox()
    found = re.findall(r'layout-probe (Body ending|Page endpoint) rows=\d+ pending=0 top=[1-9]\d* line=\d+ x=\d+ y=(\d+) visible=1', log)
    assert [name for name, _ in found] == ['Body ending', 'Page endpoint'] * 2, found
    a, b, c, d = (int(y) for _, y in found)
    assert (a,b) == (c,d) and b>a, found
    print('PASS actual short-page geometry, middle paint, resize, blank hit, link, Back, fallback and natural overflow')


if __name__ == '__main__':
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('exe', type=Path)
    cli.add_argument('--guest', action='store_true')
    cli.add_argument('--flex', action='store_true', help='exercise vertical Flex instead of Grid')
    args = cli.parse_args()
    fixture = pages(args.flex)
    execute(args.exe, args.guest, fixture, SCRIPT, dict.fromkeys(fixture, 1), assess,
            ('flex' if args.flex else 'grid') + '-viewport-tail')
