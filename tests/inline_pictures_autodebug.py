"""Consecutive native pictures: bottom alignment, wrapping, links and Back."""
import argparse
from pathlib import Path

from PIL import Image, ImageChops

from packed_gallery_autodebug import asset
import table_row_boundaries_autodebug as harness

COLORS = [(205, 38, 74), (29, 149, 66), (51, 86, 213), (221, 111, 28)]
SIZES = [(28, 20), (30, 30), (27, 21), (29, 25)]


def img(i, style=''):
    w, h = SIZES[i]
    return f'<img src="/i{i}.png" width="{w}" height="{h}" alt="Alt image {i}"{style}>'


def pages():
    assets = {f'/i{i}.png': asset(color, size) for i, (color, size) in enumerate(zip(COLORS, SIZES))}
    assets['/gallery'] = ('<h1>Inline gallery</h1>' + f'<a href="/red">{img(0)}</a> \n <a href="/green">{img(1)}</a>'
                          + '<br>' + img(2) + img(3) + '<p>Selection bridge</p>').encode('ascii')
    assets['/narrow'] = ('<h1>Narrow gallery</h1><div style="width:66px;text-align:right">' + ''.join(map(img, range(4)))
                         + '</div><p>After narrow gallery</p>').encode('ascii')
    assets['/fallback'] = ('<h1>Fallback gallery</h1>' + img(0) + '<img width="25" height="25" src="/missing" alt="Missing card">'
                           + img(1) + img(2, ' style="display:block"') + '<p>After fallback</p>').encode('ascii')
    assets['/red'] = b'<h1>Red destination</h1>'
    assets['/green'] = b'<h1>Green destination</h1>'
    return assets


HEAD = '''TBDEBUG 1
ON_FAILURE_SHOT failed
OPEN {base}/gallery
WAIT COMPLETE 15000
ASSERT_VISIBLE "Inline gallery"
ASSERT_VISIBLE "Selection bridge"
SHOT wide
'''
# Pointer actions below address the reader, not the outer window.
ACTIONS = '''CLICK_READER {gap} 112
ASSERT_VISIBLE "Selection bridge"
CLICK_READER 10 95
ASSERT_VISIBLE "Selection bridge"
DRAG_READER 50 110 270 153
ASSERT_SELECTED "Selection bridge"
ASSERT_VISIBLE "Selection bridge"
CLICK_READER 50 110
WAIT COMPLETE 12000
ASSERT_VISIBLE "Green destination"
BACK
WAIT COMPLETE 12000
ASSERT_VISIBLE "Selection bridge"
CLICK_READER 10 110
WAIT COMPLETE 12000
ASSERT_VISIBLE "Red destination"
BACK
WAIT COMPLETE 12000
ASSERT_VISIBLE "Selection bridge"
SHOT returned
'''
TAIL = '''OPEN {base}/narrow
WAIT COMPLETE 15000
ASSERT_VISIBLE "After narrow gallery"
SHOT narrow
OPEN {base}/fallback
WAIT COMPLETE 15000
ASSERT_VISIBLE "Missing card"
ASSERT_VISIBLE "After fallback"
SHOT fallback
EXIT
'''


def frame(result, stage):
    with Image.open(next(result.glob(f'*-{stage}.bmp'))) as img:
        return img.convert('RGB').crop((209, 108, 800, 696))


def box(image, i):
    rgb = COLORS[i]
    picks = [(p % image.width, p // image.width) for p, c in enumerate(image.getdata()) if c == rgb]
    w, h = SIZES[i]
    assert len(picks) == w * h, (i, len(picks), w, h)
    xs, ys = zip(*picks)
    rect = (min(xs), min(ys), max(xs)+1, max(ys)+1)
    assert rect[2]-rect[0] == w and rect[3]-rect[1] == h, rect
    return rect


def assess(log, result, probe):
    assert 'flow-fallback' not in log and 'native-fallback' not in log, log
    wide = [box(frame(result, 'wide'), i) for i in range(4)]
    narrow = [box(frame(result, 'narrow'), i) for i in range(4)]
    fallback = [box(frame(result, 'fallback'), i) for i in range(3)]
    print('wide', wide, 'narrow', narrow, 'fallback', fallback, flush=True)
    if probe:
        return
    assert wide[0][3] == wide[1][3] and 0 < wide[1][0]-wide[0][2] < 12, wide
    assert wide[2][3] == wide[3][3] and wide[2][2] == wide[3][0], wide
    assert wide[3][1] == wide[1][3], wide  # One <br>, not a second blank line.
    assert not ImageChops.difference(frame(result, 'wide'), frame(result, 'returned')).getbbox()
    assert narrow[0][3] == narrow[1][3] and narrow[2][3] == narrow[3][3], narrow
    assert narrow[0][2] == narrow[1][0] and narrow[2][2] == narrow[3][0], narrow
    assert narrow[2][1] >= narrow[1][3] and narrow[1][2] == narrow[3][2], narrow
    assert fallback[0][3] < fallback[1][1] and fallback[1][3] <= fallback[2][1], fallback
    print('PASS: native inline pictures, exact dimensions, collapsed whitespace, wrap, <br> and fallback', flush=True)


CACHE_SCRIPT = '''TBDEBUG 1
ON_FAILURE_SHOT failed
OPEN {base}/alternating
WAIT COMPLETE 15000
ASSERT_VISIBLE "Cache gallery"
SHOT inline
OPEN about:blank
OPEN {base}/alternating
WAIT COMPLETE 15000
ASSERT_VISIBLE "Cache gallery"
SHOT broken
OPEN about:blank
OPEN {base}/alternating
WAIT COMPLETE 15000
ASSERT_VISIBLE "Cache gallery"
SHOT inline-again
EXIT
'''


class Alternating(harness.Origin):
    def do_GET(self):
        if self.path != '/alternating':
            return super().do_GET()
        links = self.server.hits
        separator = '<br>' if links[self.path] % 2 else ''
        data = ('<h1>Cache gallery</h1>' + img(0) + separator + img(1) + '<p>Cache footer</p>').encode('ascii')
        links[self.path] += 1
        self.send_response(200)
        self.send_header('Cache-Control', 'no-store')
        self.send_header('Content-Type', 'text/html')
        self.send_header('Content-Length', str(len(data)))
        self.end_headers()
        self.wfile.write(data)


def assess_cache(log, result):
    first, broken, last = (frame(result, stage) for stage in ('inline', 'broken', 'inline-again'))
    a, b = (box(first, i) for i in range(2))
    c, d = (box(broken, i) for i in range(2))
    assert a[3] == b[3] and a[2] == b[0], (a, b)
    assert c[3] == d[1] and c[0] == d[0], (c, d)
    assert not ImageChops.difference(first, last).getbbox()
    print('PASS: same URL and native text, changed adjacency invalidates row bank', flush=True)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('exe', type=Path)
    parser.add_argument('--guest', action='store_true')
    modes = parser.add_mutually_exclusive_group()
    modes.add_argument('--probe', action='store_true')
    modes.add_argument('--cache', action='store_true')
    args = parser.parse_args()
    if args.cache:
        harness.Origin = Alternating
        harness.execute(args.exe, args.guest, pages(), CACHE_SCRIPT,
                        {'/alternating': 3, '/i0.png': 3, '/i1.png': 3}, assess_cache, 'inline-pictures-cache')
        raise SystemExit(0)
    expected = {'/gallery': 1, '/narrow': 1, '/fallback': 1, '/missing': 1,
                **{f'/i{i}.png': 3 if i < 3 else 2 for i in range(4)}}
    if not args.probe:
        expected.update({'/red': 1, '/green': 1})
    actions = ACTIONS.format(gap=30 if args.guest else 35)
    harness.execute(args.exe, args.guest, pages(), HEAD + ('' if args.probe else actions) + TAIL,
            expected, lambda log, result: assess(log, result, args.probe), 'inline-pictures')
