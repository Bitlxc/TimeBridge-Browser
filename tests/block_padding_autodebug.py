"""Win98/desktop: vertical padding, color ancestry and independent Grid lanes."""
import argparse
from io import BytesIO
from pathlib import Path
import re

from PIL import Image, ImageChops
from table_row_boundaries_autodebug import Origin, execute

LABELS = ('Before box', 'Inset link', 'After box', 'Left lane', 'Right lane', 'After lanes', 'Clear child')
PROBES = ''.join(f'ASSERT_VISIBLE "{label}"\n' for label in LABELS)
PAGE = b'''<!doctype html><meta charset=utf-8><style>
div {font-size:16px;line-height:24px;margin:0}
.before {margin-bottom:7px}
.outer {width:360px;padding:12px 0 15px;margin:10px 0 12px;background:#bacddb}
.inner {width:241px;margin:6px 0 9px 14px;padding:5px 0 7px;background:#ffe094}
.follow {margin-top:8px}
.lanes {width:482px;display:grid;grid-template-columns:230px 230px;gap:22px}
.left {padding:0.25em 0 calc(6px + 3px);background:#b0d8b1}
.right {padding:13px 0 18px;background:#d5c4f3}
.ambient {width:370px;background:#acdca8}
.clear {padding:11px 0 16px}
</style><div class=before>Before box</div><div class=outer><div class=inner><a href=/next>Inset link</a></div></div>
<div class=follow>After box</div><div class=lanes><div class=left>Left lane</div><div class=right>Right lane</div></div>
<div>After lanes</div><div class=ambient><div class=clear>Clear child</div></div>'''
# At x=23 and y=54, the left edge of the inner box is real padding, not a link.
SCRIPT = '''TBDEBUG 1
ON_FAILURE_SHOT unavailable
OPEN {base}/box
WAIT COMPLETE 15000
''' + PROBES + '''SHOT box
CLICK_READER 23 54
ASSERT_VISIBLE "Inset link"
CLICK_TEXT "Inset link"
WAIT COMPLETE 15000
ASSERT_VISIBLE "Independent destination"
BACK
WAIT COMPLETE 15000
''' + PROBES + 'SHOT back\nEXIT\n'


def color_box(im, color):
    channels = ImageChops.difference(im, Image.new('RGB', im.size, color)).split()
    inp = ImageChops.lighter(channels[0], ImageChops.lighter(channels[1], channels[2]))
    return inp.point([255] + [0] * 255).getbbox()


def assess(log, result, baseline):
    probes = re.findall(r'layout-probe (.*?) rows=\d+ pending=0 top=\d+ line=\d+ '
                        r'x=(-?\d+) y=(-?\d+) visible=1', log)
    assert tuple(label for label, *_ in probes) == LABELS + ('Inset link', 'Inset link', 'Independent destination') + LABELS, probes
    assert probes[:len(LABELS)] == probes[-len(LABELS):], probes
    assert 'flow-fallback' not in log and 'native-fallback' not in log, log
    _, ay, by, ly, ry, zy, cy = [int(row[2]) for row in probes[:len(LABELS)]]
    yy = [int(row[2]) for row in probes[:len(LABELS)]]
    assert int(probes[4][1]) - int(probes[3][1]) == 252, probes
    with Image.open(next(result.glob('*-box.bmp'))) as im, Image.open(next(result.glob('*-back.bmp'))) as back:
        crop = (32, 106, 860, 545)
        rgb = im.convert('RGB').crop(crop)
        assert not ImageChops.difference(rgb, back.convert('RGB').crop(crop)).getbbox()
        bounds = [color_box(rgb, c) for c in ('#bacddb', '#ffe094', '#b0d8b1', '#d5c4f3', '#acdca8')]
    print('Label coordinates:', probes[:len(LABELS)], 'paint bounds:', bounds)
    outer, inner, left, right, ambient = bounds
    assert all(bounds)
    if baseline:
        assert ly == ry and outer[1] == inner[1] and outer[3] == inner[3]
        print('Reproduced: padding parsed but not laid out')
    else:
        assert ay - yy[0] == 24 + 10 + 12 + 6 + 5, yy
        assert by - ay == 24 + 7 + 9 + 15 + 12, yy
        assert ly - by == 24 + 4 and ry - ly == 13 - 4 and zy - ry == 24 + 18, yy
        assert outer[3] - outer[1] == 12 + 6 + 5 + 24 + 7 + 9 + 15, bounds
        assert inner[1] - outer[1] == 12 + 6 and outer[3] - inner[3] == 9 + 15, bounds
        assert inner[3] - inner[1] == 5 + 24 + 7, bounds
        assert left[1] == right[1] and left[3] - left[1] == 4 + 24 + 9, bounds
        assert right[3] - right[1] == 13 + 24 + 18, bounds
        assert cy - zy == 24 + 11 and ambient[3] - ambient[1] == 11 + 24 + 16, (yy, bounds)
        print('PASS: padding separates inner margins, owns its paint, and advances each lane independently')


CACHE_SCRIPT = '''TBDEBUG 1
ON_FAILURE_SHOT unavailable
OPEN {base}/vary
WAIT COMPLETE 15000
ASSERT_VISIBLE "Before sample"
ASSERT_VISIBLE "Inside sample"
ASSERT_VISIBLE "After sample"
SHOT original
OPEN about:blank
OPEN {base}/vary
WAIT COMPLETE 15000
ASSERT_VISIBLE "Before sample"
ASSERT_VISIBLE "Inside sample"
ASSERT_VISIBLE "After sample"
SHOT changed
EXIT
'''


class ChangingOrigin(Origin):
    def do_GET(self):
        self.server.hits[self.path] += 1
        top = 7 if self.server.hits[self.path] == 1 else 38
        data = (f'<!doctype html><style>div{{font-size:16px;line-height:24px;margin:0}}'
                f'.pad{{width:390px;background:#b2dfc0;padding:{top}px 0 11px}}</style>'
                '<div>Before sample</div><div class=pad>Inside sample</div><div>After sample</div>').encode('ascii')
        self.send_response(200)
        self.send_header('Content-Type', 'text/html')
        self.send_header('Content-Length', str(len(data)))
        self.send_header('Cache-Control', 'no-cache')
        self.end_headers()
        self.wfile.write(data)


def cache_assess(log, result):
    expected = [(name, str(y)) for ys in ((0, 31, 66), (0, 62, 97))
                for name, y in zip(('Before sample', 'Inside sample', 'After sample'), ys)]
    probes = re.findall(r'layout-probe (.*?) rows=\d+ pending=0 top=0 line=\d+ x=\d+ y=(\d+) visible=1', log)
    assert probes == expected, (probes, expected)
    for name, height in (('original', 42), ('changed', 73)):
        with Image.open(next(result.glob(f'*-{name}.bmp'))) as im:
            box = color_box(im.convert('RGB'), '#b2dfc0')
            assert box and box[3]-box[1] == height, (name, box)
    print('PASS: same URL, text and styles except padding; second GET replaces cached layout and paint')


IMAGE_SCRIPT = '''TBDEBUG 1
ON_FAILURE_SHOT unavailable
OPEN {base}/picture
WAIT COMPLETE 15000
ASSERT_VISIBLE "Before image"
ASSERT_VISIBLE "After image"
SHOT fitted
OPEN about:blank
BACK
WAIT COMPLETE 15000
ASSERT_VISIBLE "After image"
SHOT returned
EXIT
'''
IMAGE_PAGE = b'''<!doctype html><style>div{font-size:16px;line-height:24px;margin:0}
.photo{width:320px;padding:13px 0 17px;background:#bdd9ef}</style>
<div>Before image</div><div class=photo><img src=/photo.png alt="photo"></div><div>After image</div>'''


def image_case(exe, guest):
    png = BytesIO()
    Image.new('RGB', (64, 44), '#a030c2').save(png, format='PNG')

    def assess_image(log, result):
        assert 'flow-fallback' not in log and 'native-fallback' not in log
        with Image.open(next(result.glob('*-fitted.bmp'))) as im, Image.open(next(result.glob('*-returned.bmp'))) as back:
            crop = (32, 106, 860, 410)
            rgb = im.convert('RGB').crop(crop)
            assert not ImageChops.difference(rgb, back.convert('RGB').crop(crop)).getbbox()
            box = color_box(rgb, '#bdd9ef')
            pic = color_box(rgb, '#a030c2')
            assert box and pic and (pic[2]-pic[0], pic[3]-pic[1]) == (64, 44), (box, pic)
            assert pic[1]-box[1] == 13 and box[3]-pic[3] == 17, (box, pic)
        print('PASS: padding wraps a reserved image row without resizing the decoded image; Back pixels match')

    execute(exe, guest, {'/picture': IMAGE_PAGE, '/photo.png': (png.getvalue(), 'image/png')},
            IMAGE_SCRIPT, {'/picture': 1, '/photo.png': 1}, assess_image, 'block-padding-image')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('exe', type=Path)
    parser.add_argument('--guest', action='store_true')
    parser.add_argument('--baseline', action='store_true')
    modes = parser.add_mutually_exclusive_group()
    modes.add_argument('--cache', action='store_true')
    modes.add_argument('--image', action='store_true')
    args = parser.parse_args()
    if args.cache:
        execute(args.exe, args.guest, {'/vary': b''}, CACHE_SCRIPT, {'/vary': 2}, cache_assess,
                'block-padding-cache', origin=ChangingOrigin)
        raise SystemExit(0)
    if args.image:
        image_case(args.exe, args.guest)
        raise SystemExit(0)
    execute(args.exe, args.guest, {'/box': PAGE, '/next': b'<!doctype html><p>Independent destination</p>'},
            SCRIPT.replace('23 54', '23 8') if args.baseline else SCRIPT, {'/box': 1, '/next': 1}, lambda l, r: assess(l, r, args.baseline), 'block-padding')
