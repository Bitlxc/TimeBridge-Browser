"""Verify author float boxes, a resumed paragraph, clearance and retained reading position."""
import argparse
from io import BytesIO
from pathlib import Path
import re

from PIL import Image, ImageChops

from table_row_boundaries_autodebug import execute

COLOR = (34, 165, 107)
CSS = '''<style>
body {font-size: 16px} p,figure,figcaption {margin:0}
figure {display:block;width:35%;padding:0 9px;text-align:center}
.right {float:right} .left {float:left} .clear {clear:left}
</style>'''
FIG = '<figure class="{side}"><a href="/image-target"><img src="/color.png" width="160" height="144" alt="Figure alternate"></a><figcaption>{side} caption</figcaption></figure>'
PROSE = ('<p><a href="/target">Opening prose link</a> with readable words that flow beside the colored image. '
         + 'Soft wraps continue the same paragraph through the whole lane. ' * 7
         + 'Paragraph wrap tail. There is no hard break here.</p><p>Full width marker.</p>')
TAIL = '<p>Lower document section</p>' * 31


def html(body):
    return ('<!doctype html><meta charset="UTF-8">' + CSS + '<body>' + body).encode()


def pages():
    buf = BytesIO()
    Image.new('RGB', (160, 144), COLOR).save(buf, 'PNG')
    return {
        '/right': html('<h1>Right sample</h1>' + FIG.format(side='right') + PROSE + TAIL),
        '/left': html('<h1>Left sample</h1>' + FIG.format(side='left') + PROSE + TAIL),
        '/clear': html('<h1>Clear sample</h1>' + FIG.format(side='left')
                       + '<p>Short lane prose</p><p class="clear">Cleared marker</p>'
                       + '<div style="width:160px">' + FIG.format(side='right') + '<p>Narrow readable prose</p></div>'),
        '/broken': html('<h1>Broken sample</h1>' + FIG.format(side='right').replace('/color.png', '/bad.png')
                        + '<p>Fallback body prose</p>'),
        '/color.png': (buf.getvalue(), 'image/png'), '/bad.png': (b'not a png', 'image/png'),
        '/target': html('<h1>Destination article</h1>'),
        '/image-target': html('<h1>Image link destination</h1>'),
    }


SCRIPT = '''TBDEBUG 1
ON_FAILURE_SHOT failure
OPEN {base}/right
WAIT COMPLETE 18000
JUMP "Right sample"
ASSERT_VISIBLE "right caption"
ASSERT_VISIBLE "Opening prose link"
ASSERT_VISIBLE "Paragraph wrap tail"
ASSERT_VISIBLE "Full width marker"
ASSERT_ABSENT "Figure alternate"
SHOT right
CLICK_READER 380 99
ASSERT_VISIBLE "Opening prose link"
DRAG_READER 432 247 225 100
ASSERT_SELECTED "right caption"
ASSERT_SELECTED "Opening prose link"
CLICK_READER 380 99
CLICK_TEXT "Opening prose link"
WAIT TEXT 15000 "Destination article"
BACK
WAIT COMPLETE 18000
ASSERT_VISIBLE "Opening prose link"
ASSERT_VISIBLE "Paragraph wrap tail"
SHOT returned
CLICK_READER 470 120
WAIT TEXT 15000 "Image link destination"
BACK
WAIT COMPLETE 18000
ASSERT_VISIBLE "Opening prose link"
OPEN {base}/left
WAIT COMPLETE 18000
JUMP "Left sample"
ASSERT_VISIBLE "left caption"
ASSERT_VISIBLE "Opening prose link"
ASSERT_VISIBLE "Paragraph wrap tail"
ASSERT_VISIBLE "Full width marker"
SHOT left
OPEN {base}/clear
WAIT COMPLETE 18000
LOG clearance
ASSERT_VISIBLE "left caption"
ASSERT_VISIBLE "Short lane prose"
ASSERT_VISIBLE "Cleared marker"
ASSERT_VISIBLE "right caption"
ASSERT_VISIBLE "Narrow readable prose"
OPEN {base}/broken
WAIT COMPLETE 18000
LOG broken
ASSERT_VISIBLE "Figure alternate"
ASSERT_VISIBLE "Fallback body prose"
EXIT
'''


def assess(log, result):
    assert 'native-fallback' not in log and 'flow-fallback' not in log, log
    phases = log.split(' clearance line ')[0].split('float-figure side=0')
    assert len(phases) == 3 and 'float-figure side=1' in phases[0], log
    def probes(label):
        return [tuple(map(int, xy)) for xy in re.findall(re.escape(label) + r' rows=\d+ .*? x=(\d+) y=(\d+) visible=1', log)]
    right, = probes('right caption')[:1]
    left, = probes('left caption')[:1]
    ro, blank, click, back, image_back, lo = probes('Opening prose link')
    assert ro == blank == click == back == image_back
    rt, restored, lt = probes('Paragraph wrap tail')
    rw, lw = probes('Full width marker')
    assert rt == restored and rw[0] == lw[0] == ro[0], (rt, lt, rw, lw, ro, lo)
    assert ro[0] < right[0] and left[0] < lo[0] and lo[0] >= lw[0] + 100
    assert ro[1] < right[1] < rt[1] <= rw[1] and lo[1] < left[1] < lt[1] <= lw[1]
    assert lt == rt and rt[0] > lo[0] + 100, 'same paragraph must regain the same full line after either float'
    clear, = probes('Cleared marker')
    cprose, = probes('Short lane prose')
    narrow, = probes('Narrow readable prose')
    assert cprose[0] > clear[0] and clear[1] > probes('left caption')[1][1]
    assert narrow[1] > probes('right caption')[1][1], 'narrow parent should stack the content'
    assert probes('Fallback body prose')[0][1] > probes('Figure alternate')[0][1]
    def bitmap(label):
        with Image.open(next(result.glob(f'*-{label}.bmp'))) as img:
            return img.convert('RGB').crop((24, 100, 999, 694))
    right_frame, left_frame = bitmap('right'), bitmap('left')
    assert not ImageChops.difference(right_frame, bitmap('returned')).getbbox()
    def picture(im):
        coords = [(i % im.width, i // im.width) for i, p in enumerate(im.getdata()) if p == COLOR]
        assert len(coords) == 160*144
        return min(x for x, _ in coords), min(y for _, y in coords)
    rx, ry = picture(right_frame)
    lx, ly = picture(left_frame)
    assert rx-lx > 200 and ry == ly
    print('PASS: right/left image pixels, intersecting text, tail rewrap, clear, narrow/bad-image fallback and Back')


if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('exe', type=Path)
    p.add_argument('--guest', action='store_true')
    args = p.parse_args()
    routes = {'/right': 1, '/left': 1, '/clear': 1, '/broken': 1, '/target': 1, '/image-target': 1, '/color.png': 3, '/bad.png': 1}
    execute(args.exe, args.guest, pages(), SCRIPT, routes, assess, 'figure-wrap')
