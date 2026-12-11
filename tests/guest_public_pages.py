"""Run checked-in, site-independent reading checks on the enrolled Win98 guest."""
import argparse
from collections import Counter
from contextlib import ExitStack
from hashlib import sha256
import gzip
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
import re
import sys
import tempfile
from threading import Thread
import time

from PIL import Image, ImageChops
from grid_explicit_placement_pixels import check as check_grid_placement

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools/auto_debug'))
from server import Coordinator, Handler, PUBLISHER, atomic_text, queue


BITLXC = ('bitlxc-columns-origin', 'bitlxc-readme-origin')
LAZYGIT = ('lazygit-columns-origin', 'lazygit-readme-origin')
BASE = 'https://github.com/Bitlxc/TimeBridge-AI'
BIND = '192.168.64.1'
FRAGMENT_SAMPLES = ('linux-kernel-guide-origin', 'sphinx-primer-origin', 'sqlite-faq-fragment-origin')
ALIAS_SAMPLE = 'sqlite-core-functions-alias-origin'
MULTICOL_SAMPLE = 'sqlite-core-functions-multicol-origin'
MULTICOL_LONG = ('sqlite-c-api-multicol-origin', 'sqlite-c-api-columns-origin')
APG_WIDGET = 'wai-apg-widget-card-origin'
APG_GRID = 'wai-apg-widget-grid-origin'
PICO_GRID = 'pico-examples-grid-origin'
TAILWIND_GAP = 'tailwind-gap-origin'
TAILWIND_GAP_GRID = 'tailwind-gap-grid-origin'
TAILWIND_THEME = 'tailwind-gap-theme-origin'
GRID_PLACEMENT = 'grid-by-example-placement-origin'
GRID_AUTOMATIC = 'grid-by-example-automatic-origin'
GRID_LONGHAND = 'grid-by-example-longhand-origin'
GRID_SPANNING = 'grid-by-example-spanning-origin'
GRID_SPAN_AUTO_ROW = 'grid-by-example-span-auto-row-origin'
GRID_NAMED_LINES = 'grid-by-example-named-lines-origin'
GRID_TEMPLATE_AREAS = 'grid-by-example-template-areas-origin'
GRID_RESPONSIVE_AREAS = 'grid-by-example-responsive-areas-origin'
GRID_MULTILINE_AREAS = 'grid-by-example-multiline-areas-origin'
GRID_EXPLICIT_ROWS = 'grid-by-example-explicit-rows-origin'
GRID_FIXED_AUTO_FILL = 'grid-by-example-fixed-auto-fill-origin'
WPT_COLLAPSED_GUTTERS = 'wpt-grid-auto-fit-collapsed-gutters-origin'
WPT_FLEXIBLE_EMPTY = 'wpt-grid-auto-fit-flexible-empty-origin'
WPT_IMPLICIT_REPEAT = 'wpt-grid-auto-fit-implicit-repeat-origin'
WPT_POSITIONED_REPEAT = 'wpt-grid-auto-fit-positioned-repeat-origin'
WPT_VERTICAL_REPEAT = 'wpt-grid-auto-fit-vertical-repeat-origin'
WPT_VERTICAL_ELASTIC = 'wpt-grid-auto-fit-collapsed-rows-origin'
WPT_IMG_DIM = 'wpt-img-dim-origin'
WPT_REPEAT_PAINT = (WPT_COLLAPSED_GUTTERS, WPT_FLEXIBLE_EMPTY, WPT_IMPLICIT_REPEAT,
                    WPT_POSITIONED_REPEAT, WPT_VERTICAL_REPEAT)
GRID_SPAN_SAMPLES = (GRID_SPANNING, GRID_SPAN_AUTO_ROW, GRID_NAMED_LINES)


def assert_grid_span_paint(frame):
    body = frame.convert('RGB').crop((24, 100, 1000, 718))
    ink = (68, 68, 68)
    pix = body.load()

    def runs(values):
        start = None
        for pos, value in enumerate(values):
            if value == ink and start is None:
                start = pos
            elif value != ink and start is not None:
                yield start, pos
                start = None
        assert start is None, 'Fixture extends outside the reader viewport'

    def scan_row(y):
        return list(runs(pix[x, y] for x in range(body.width)))

    y = next(y for y in range(body.height) if scan_row(y))
    first = scan_row(y+8)
    x = first[0][0]
    assert first == [(x, x+210), (x+220, x+320)], first
    left = list(runs(pix[x+8, yy] for yy in range(body.height)))
    right = list(runs(pix[x+228, yy] for yy in range(body.height)))
    assert len(left) == 2 and left[1][0]-left[0][1] == 10, left
    assert right == [(left[0][0], left[1][1])], (left, right)
    assert scan_row(left[1][0]+8) == [(x, x+100), (x+110, x+210), (x+220, x+320)]
    print('PASS Grid spanning paint: A spans 210 px, B spans two rows and the 10 px row gap')


def assert_responsive_grid_paint(frame):
    body = frame.convert('RGB').crop((24, 100, 1000, 718))
    header = (153, 153, 153)
    dark, gap, light = (68, 68, 68), (255, 255, 255), (204, 204, 204)
    track_row = [dark]*120 + [gap]*20 + [dark]*320 + [gap]*20 + [light]*120
    rows = [list(body.crop((0, y, body.width, y+1)).getdata()) for y in range(body.height)]
    for y, row in enumerate(rows):
        if row.count(dark) != 440 or row.count(light) != 120:
            continue
        x = row.index(dark)
        if row[x:x+600] == track_row:
            break
    else:
        raise AssertionError('Missing 120/320/120 px track paint and two 20 px gaps')
    across = [i for i, row in enumerate(rows) if row.count(header) == 600
              and row[x:x+600] == [header]*600]
    assert across and across[0] < y < across[-1], 'Header and footer must both span the 600 px grid'
    print('PASS responsive Grid paint: 120/320/120 px tracks, 20 px gaps, 600 px header and footer')


def assert_fixed_auto_fill_paint(frame):
    body = frame.convert('RGB').crop((24, 100, 1000, 718))
    dark, white = (68, 68, 68), (255, 255, 255)
    patterns = [[dark]*210 + [white]*10 + [dark]*210,
                [dark]*100 + [white]*10 + [dark]*320,
                [dark]*430]
    rows = list(body.getdata())
    matches = [[], [], []]
    x = next(row.index(dark) for y in range(body.height)
             if (row := rows[y*body.width:(y+1)*body.width]).count(dark) == 420)
    for y in range(body.height):
        row = rows[y*body.width:(y+1)*body.width]
        for i, pattern in enumerate(patterns):
            if row.count(dark) == pattern.count(dark) and row[x:x+430] == pattern:
                matches[i].append(y)
    assert all(matches) and all(max(a)+11 == min(b) for a,b in zip(matches,matches[1:])), matches
    print('PASS fixed auto-fill paint: 210/210, 100/320, and 430 px spans with 10 px gaps')


def green_paint_bands(body):
    green = bytes((0, 128, 0))
    raw = body.tobytes()
    bands = []
    for y in range(body.height):
        line = raw[y * body.width * 3:(y + 1) * body.width * 3]
        xs = tuple(x for x in range(body.width) if line[x * 3:x * 3 + 3] == green)
        if not xs:
            continue
        if bands and bands[-1][2] == xs and bands[-1][1] == y:
            bands[-1] = bands[-1][0], y + 1, xs
        else:
            bands.append((y, y + 1, xs))
    return bands


def assert_collapsed_gutters_paint(frame, sample=WPT_COLLAPSED_GUTTERS):
    """The original WPT is text-free and uses fixed-height empty items."""
    body = frame.convert('RGB').crop((24, 100, 1000, 718))
    bands = green_paint_bands(body)
    print('WPT gutter paint bands:', [(top, end, len(xs)) for top, end, xs in bands], flush=True)
    assert len(bands) == 2, f'Expected two bands of green tiles, got {len(bands)}'
    expected = {
        WPT_COLLAPSED_GUTTERS: (((0,50),(60,50)), ((0,50),(80,50))),
        WPT_FLEXIBLE_EMPTY: (((0,120),(130,120),(260,120)), ((0,185),(195,185))),
        WPT_IMPLICIT_REPEAT: (((0,30),(40,50)), ((0,170),)),
        WPT_POSITIONED_REPEAT: (((60,50),), ((0,110),)),
        WPT_VERTICAL_REPEAT: (((0,50),), ((0,50),)),
    }[sample]
    left = bands[0][2][0]-expected[0][0][0]
    for (top, end, xs), row in zip(bands, expected, strict=True):
        assert end - top == 50
        assert xs == tuple(x for offset, width in row for x in range(left + offset, left + offset + width))
    assert bands[1][0] - bands[0][1] == 10, bands[:2]
    if sample==WPT_VERTICAL_REPEAT:
        grid_top=bands[0][0]
        gray=(211,211,211)
        assert body.getpixel((left,grid_top+55))==gray, 'Missing the row gutter'
        assert body.getpixel((left,grid_top+299))==gray, 'Missing the 300 px grid extent'
        assert body.getpixel((left,grid_top+300))!=gray, 'Grid exceeds 300 px'
    print('PASS: original WPT tiles match both rows and their gutters:', expected)


def assert_vertical_elastic_paint(body):
    bands = green_paint_bands(body)
    print('WPT repeated row bands:', [(top, end, len(xs)) for top, end, xs in bands], flush=True)
    assert len(bands)==4, f'Expected four row bands, got {len(bands)}'
    y0, _, xs = bands[0]
    left = xs[0]
    assert bands==[(y0+top,y0+end,tuple(range(left,left+50))) for top,end in
                   ((0,40),(50,90),(240,350),(360,470))]
    for offset in (45,229,355):
        assert body.getpixel((left,y0+offset))==(211,211,211)
    assert body.getpixel((left,y0+235))!=(211,211,211)
    print('PASS: fixed rows, flexible rows, collapsed gaps and 10 px inter-grid margin')


def assert_grid_area_paint(frame):
    body = frame.convert('RGB').crop((24, 100, 1000, 718))
    pixels = list(body.getdata())
    rows = [pixels[y:y + body.width] for y in range(0, len(pixels), body.width)]
    header_ink, body_ink = (153, 153, 153), (68, 68, 68)
    starts = set()
    for row in rows:
        if row.count(header_ink) == 250:
            left = row.index(header_ink)
            if (left >= 130 and row[left:left + 250] == [header_ink] * 250 and
                    row[left - 130:left] == [(255, 255, 255)] * 130):
                starts.add(left)
    header, = starts
    assert header >= 130, header
    sidebar_fill, content_fill = [body_ink] * 120, [body_ink] * 250
    assert any(row[header - 130:header - 10] == sidebar_fill and
               body_ink not in row[header - 10:header] and
               row[header:header + 250] == content_fill for row in rows), 'Missing 120 px and 250 px area fills'
    print('PASS Grid template areas: 250 px header and content, 120 px sidebar and 10 px column gap')


# Exact RGB fingerprints of the original passive SVG at the native image fit,
# also equivalent to the old decoder on normalized copies of the same inputs.
SVG_EXPORTS = {
    # 95x95 original WAI images (f4e0202d... and 8dab44f6...), independently
    # compared with Edge; entire native RGB region must survive navigation.
    'wai-apg-arc-origin': (95, 95, (33, 90, 156), 0, 0,
                           '0c968558383c7e96c5531ef64dcb8836653100b9f496221c53f7b213d264cadb'),
    'wai-apg-people-origin': (95, 95, (33, 90, 156), 0, 0,
                              '4cb71198ec2c853f38f4289be4ca76a0d00118ad3d6dbe5148a20e03b5cbfe6d'),
    # Public WAI art, intrinsic scaled to a 240 px height:
    'wai-apg-label-3-origin': (288, 240, (33, 90, 156), 55, 32,
                               '24a0d0abb2718ebd0e70001eb7d9bea2935cfbdef8c1bec8165ebb25af9b52c1'),
    'wai-apg-label-4-origin': (294, 240, (33, 90, 156), 0, 37,
                               'dc1816b20316f8bba990eee16d76c39951a5b9eb21ae0e4f5356632f82e5bb95'),
    'wai-apg-circles-origin': (288, 240, (33, 90, 156), 48, 62,
                               'addbb7913252cfa0aef0acd312d20fff0bd828af6cc12994e0334da49e7bc15e'),
    'wai-apg-widget-origin': (267, 240, (24, 90, 106), 20, 34,
                              '98db983a6a9f8b73fa86547beb784a70655eeab925440dd48ec48705140c530c'),
    'wai-apg-box-origin': (281, 240, (24, 90, 106), 93, 81,
                           'f7ff27e4599f06e9b7560da3e016cf15348c87ee67e40be50949febc47df7d05'),
    'python-icon-origin': (16, 16, (255, 237, 149), 6, 4,
                           'a346a7b741f8a575c8a27d8b854d21cad55e3fbb2606374e2e24bb867c444efd'),
    'freebsd-logo-origin': (608, 164, (255, 255, 255), 0, 1,
                            '58618ec30f2f2659cf41c73b3f5641d1b5dfd0cfcf22eaa9665627b50de26db1'),
}
GIF_EXPORTS = {
    'unicode-gif-first-origin': (144, 180, (221, 178, 83), 7, 8,
                                 '44fcaf4b8b67c6a07da815018d86f7e88f446c74d054c2e43aaa650c48e3e80c'),
    'w3c-legacy-layout-origin': (299, 202, (169, 169, 169), 6, 54,
                                 'd398f7ccd8655cbde654bb1472539702b41d264bd9d64db39a9311c1a1e7ca6d'),
}
MDN_NESTED_MEDIA = 'mdn-nested-media-origin'
IMAGE_WITHOUT_MARKERS = (MDN_NESTED_MEDIA, 'w3c-svg-origin', 'wai-dog-origin', 'w3c-eiffel-origin', 'unicode-gif-first-origin', WPT_IMG_DIM, *SVG_EXPORTS)


def assert_wpt_image_dimensions(frame):
    # The original test's image is a solid green 100x50 PNG. Measure each
    # vertical run of a given green width after the five independent fits.
    image = frame.convert('RGB').crop((24, 104, 992, 710))
    rows = []
    for y in range(image.height):
        width = image.crop((0, y, image.width, y + 1)).getcolors(image.width)
        count = next((n for n, rgb in width if rgb == (0, 255, 0)), 0)
        if count:
            if rows and rows[-1][0] + rows[-1][2] == y and rows[-1][1] == count:
                rows[-1][2] += 1
            else:
                rows.append([y, count, 1])
    sizes = [tuple(row[1:]) for row in rows]
    # The reader caps the natural first image to the 50 px paragraph.
    assert sizes == [(50, 25), (10, 5), (20, 10), (5, 3), (10, 5)], sizes
    print(f'WPT img-dim original PNG sizes {sizes}', flush=True)


def mdn_card_jpeg_rows(frame):
    # Sample dense image rows away from the headings and gutters in the
    # 1024x768 VM. The two original JPEGs are opaque; text doesn't meet this
    # coverage threshold. Check the visible rectangle, not a decode trace.
    pixels = frame.convert('RGB').load()
    bounds = []
    for left, right in ((230, 481), (544, 795)):
        start = end = None
        for y in range(150, 387):
            dense = sum(min(pixels[x, y]) < 225 for x in range(left, right, 3)) > 53
            if dense:
                if start is None:
                    start = y
                end = y + 1
            elif start is not None:
                break
        bounds.append((start, end))
    return bounds


def wai_dog_pixel_origin(frame):
    # RGB landmarks from the unscaled 148x149 public JPEG. Search the visible
    # content, not a fixed UI coordinate; allow small IDCT rounding differences.
    probes = ((0, 0, (113, 103, 67)), (10, 12, (91, 99, 50)), (60, 30, (250, 228, 207)),
              (121, 58, (158, 111, 91)), (54, 117, (229, 225, 216)),
              (12, 135, (254, 255, 249)), (146, 147, (69, 80, 48)))
    surface = frame.convert('RGB')
    pixels = surface.load()
    for y in range(104, 718 - 149 + 1):
        for x in range(24, 1000 - 148 + 1):
            if all(max(abs(a - b) for a, b in zip(pixels[x + dx, y + dy], expected)) <= 3
                   for dx, dy, expected in probes):
                return x, y
    return None


def w3c_eiffel_pixel_origin(frame):
    # Entire 163x240 reference from a separate signed IJG codec probe on the
    # frozen original (synthetic C tests additionally compare against no spill).
    surface = frame.convert('RGB')
    pixels = surface.load()
    expected = '308f8c197ff7f092b9e8c57535542694636eacd57c868ad9edaf70c0a3627517'
    for y in range(104, 718 - 240 + 1):
        for x in range(24, 1000 - 163 + 1):
            if (pixels[x, y] == (198, 189, 232) and pixels[x+12, y+201] == (147, 161, 102)
                    and sha256(surface.crop((x, y, x+163, y+240)).tobytes()).hexdigest() == expected):
                return x, y
    return None


def exact_picture(frame, w, h, anchor, ax, ay, expected):
    image = frame.convert('RGB').crop((24, 104, 992, 710))
    x = image.width
    y = image.height
    for i, rgb in enumerate(image.getdata()):
        if rgb == anchor:
            row, col = divmod(i, image.width)
            x, y = min(x, col), min(y, row)
    x, y = x - ax, y - ay
    if x < 0 or y < 0 or x + w > image.width or y + h > image.height:
        return None
    figure = image.crop((x, y, x + w, y + h))
    if sha256(figure.tobytes()).hexdigest() == expected:
        return x + 24, y + 104
    return None


def mdn_account_icon_origin(frame):
    surface = frame.convert('RGB').crop((24, 104, 992, 710))
    # Match the first fully black row, then the entire original raster.
    size, inset = 80, 10
    edge = b'\xff' * (3 * inset)
    ink_row = edge + b'\x00' * (3 * (size-2*inset)) + edge
    expected = 'e24113e4bbb2a559d2f1bbd939162c2045470070f96fa872b369055344bb0e31'
    for row in range(inset, surface.height - size + inset + 1):
        scanline = surface.crop((0, row, surface.width, row + 1)).tobytes()
        offset = scanline.find(ink_row)
        while offset >= 0:
            x, y = offset // 3, row - inset
            if offset % 3 == 0:
                icon = surface.crop((x, y, x + size, y + size))
                if sha256(icon.tobytes()).hexdigest() == expected:
                    return x + 24, y + 104
            offset = scanline.find(ink_row, offset + 1)
    return None


def tailwind_gap_tiles(frame):
    """Find the four caption ink boxes in the 1024 px Basic example capture."""
    gray = frame.convert('L')
    boxes = []
    for x, y in ((245, 331), (725, 331), (245, 371), (725, 371)):
        ink = gray.crop((x, y, x + 50, y + 24)).point(lambda p: 255 if p < 100 else 0).getbbox()
        if ink is None or not (12 <= ink[2] - ink[0] <= 24 and 12 <= ink[3] - ink[1] <= 19):
            return []
        boxes.append((x + ink[0], y + ink[1]))
    a, b, c, d = boxes
    if abs(a[1] - b[1]) > 1 or abs(c[1] - d[1]) > 1 or abs(a[0] - c[0]) > 1 or abs(b[0] - d[0]) > 1:
        return []
    return boxes


def tailwind_theme_tiles(frame):
    """Recover the four flat sRGB tiles and their inset light labels."""
    rgb = frame.convert('RGB')
    violet = (141, 84, 255)
    x_stops, bands = [], []
    for y in range(180, 530):
        cols = [x for x in range(35, 985) if rgb.getpixel((x, y)) == violet]
        if len(cols) < 300:
            continue
        if not bands or bands[-1][-1]+1 != y:
            bands.append([y])
            x_stops.append(cols)  # the top of each row has no label ink
        else:
            bands[-1].append(y)
    assert len(bands) == 2 and bands[1][0]-bands[0][-1]-1 == 16, bands
    assert x_stops[0] == x_stops[1]
    stops = x_stops[0]
    gaps = [i for i in range(1, len(stops)) if stops[i] != stops[i-1]+1]
    assert len(gaps) == 1, gaps
    split = gaps[0]
    assert stops[split]-stops[split-1]-1 == 16
    bounds = [(stops[0], stops[split-1]+1), (stops[split], stops[-1]+1)]
    result = []
    for band in bands:
        for left, right in bounds:
            top, bottom = band[0], band[-1]+1
            ink = rgb.crop((left+16, top, right-16, bottom)).convert('L')
            label = ink.point(lambda p: 255 if p > 220 else 0).getbbox()
            assert label and 8 <= label[2]-label[0] <= 25 and 7 <= label[3]-label[1] <= 18
            result.append((left, top, right-left, bottom-top))
    return result


def rustdoc_logo_origin(frame):
    # Full 48x48 RGB fingerprint from the native decoder on the original
    # 9a9549ea02d34dec... image, independently compared with a reference
    # browser. Use the initial screen, before the script jumps to the table.
    image = frame.convert('RGB')
    pixels = image.load()
    bg = (253, 252, 251)
    ink = (0, 0, 0)
    expected = '6b48b9aceb6538dc7d148ce34e8cd3ef497c7b02b83ba13d47f6a17f53b25a3b'
    for y in range(105, 310):
        for x in range(25, 465):
            if (pixels[x, y] == bg and pixels[x + 19, y + 1] == ink and
                    pixels[x + 47, y + 47] == bg and
                    sha256(image.crop((x, y, x + 48, y + 48)).tobytes()).hexdigest() == expected):
                return x, y
    return None


def wai_apg_late_pixels(frame):
    # The article supplies a white matte (stand-alone images use the theme).
    # Anchors pick candidates only; hashes compare all 9,025 RGB pixels each.
    fingerprints = {
        '89614ca833329792eda7024a4d8fa76eddef11e6e0f8eabd0fbe9640b985696b': 'nodes',
        'acd0902149b01d40a4d912d916b8ca8d7de58bb2b9ab0df871e52bdb2d0a017d': 'people',
    }
    image = frame.convert('RGB')
    pixels = image.load()
    blue = (33, 90, 156)
    hits = {}
    for y in range(104, 718-94):
        for x in range(24, 1000-94):
            if (pixels[x+47,y] == pixels[x,y+47] == pixels[x+94,y+47] == pixels[x+47,y+94] == blue):
                digest = sha256(image.crop((x,y,x+95,y+95)).tobytes()).hexdigest()
                if digest in fingerprints:
                    hits[fingerprints[digest]] = (x,y)
    return hits


def turtle_star_pixels(frame):
    # The 250x250 original (PNG SHA-256 b5528a56...347138) area-averaged
    # independently to the reader's 240x240 cap. Unscaled red stroke counts
    # are not a valid reference for the narrow, downsampled outlines.
    return exact_picture(frame, 240, 240, (251, 255, 0), 25, 39,
                         '479a1aeaa20a09735db5917d007b4989cfa9dac228f46b8f0b78a0fb781f2a7d')


def start_replay(stack):
    # Optional diagnostic only: saved response, rewriting resource addresses,
    # not layout. The normal tests never rewrite or proxy the public origin.
    build = ROOT / 'build'
    css = {'/styles/' + p.name: (gzip.compress(p.read_bytes(), mtime=0), 'text/css')
           for p in (build / 'bitlxc-css').glob('*.css')}
    if not css:
        raise FileNotFoundError('Saved stylesheet files missing from build/bitlxc-css')
    page = (build / 'bitlxc-repro.html').read_bytes()
    page = re.sub(rb'href="https://github\.githubassets\.com/assets/([^"/]+\.css)"', rb'href="/styles/\1"', page)
    page = re.sub(rb'(<img\b[^>]*?\bsrc=")https://avatars\.githubusercontent\.com/[^"<>]+', rb'\1/avatar', page)
    page = re.sub(rb'(<img\b[^>]*?\bsrc=")https://github\.com/Bitlxc/TimeBridge-AI/raw/[^"<>]+', rb'\1/screenshot', page)
    responses = {**css, '/repo': (page, 'text/html; charset=utf-8')}
    for name, route in (('avatar', '/avatar'), ('readme', '/screenshot')):
        image = (build / f'bitlxc-{name}-sample.png').read_bytes()
        responses[route] = (image, 'image/png' if image.startswith(b'\x89PNG') else 'image/jpeg')

    class Replay(BaseHTTPRequestHandler):
        def log_message(self, *_):
            pass

        def do_GET(self):
            self.server.hits[self.path] += 1
            if self.path not in responses:
                self.send_error(404)
                return
            body, kind = responses[self.path]
            self.send_response(200)
            self.send_header('Content-Type', kind)
            if kind == 'text/css':
                self.send_header('Content-Encoding', 'gzip')
            self.send_header('Content-Length', str(len(body)))
            self.end_headers()
            self.wfile.write(body)

    site = stack.enter_context(ThreadingHTTPServer((BIND, 0), Replay))
    site.hits = Counter()
    Thread(target=site.serve_forever, daemon=True).start()
    stack.callback(site.shutdown)
    return site


def pricing_card_row(markers):
    positions = {}
    for line in markers:
        m = re.match(r'(Premium|\$29/mo) .* x=(\d+) y=(\d+) visible=1$', line)
        if m:
            positions[m[1]] = (int(m[2]), int(m[3]))
    if positions.keys() != {'Premium', '$29/mo'}:
        return positions, False
    left,right = positions['Premium'], positions['$29/mo']
    return positions, left[1] == right[1] and right[0] > left[0]


def check(exe, names, replay=False, css_wait=8, allow_stacked_pricing=False, legacy_block_padding=False,
          grid_placement_baseline=False):
    home, device = ROOT / 'build/auto-debug-vm-acceptance', 'win98-vm'
    jobs = []
    ok = True
    with ExitStack() as stack:
        if replay:
            if any(name not in BITLXC for name in names):
                raise ValueError('The saved response is only for the two Bitlxc tests')
            site = start_replay(stack)
            stage = Path(stack.enter_context(tempfile.TemporaryDirectory(prefix='tb-repository-replay-')))
            print('SAVED RESPONSE ONLY: not a public HTTPS result', flush=True)
        server = stack.enter_context(Coordinator((BIND, 8089), home))
        Thread(target=server.serve_forever, daemon=True).start()
        try:
            for name in names:
                source = {APG_GRID: APG_WIDGET, TAILWIND_GAP_GRID: TAILWIND_GAP,
                          TAILWIND_THEME: TAILWIND_GAP}.get(name, name)
                script = ROOT / 'tests/auto-debug' / f'{source}.tbs'
                if replay:
                    body = script.read_text(encoding='utf-8').replace(BASE, f'http://{BIND}:{site.server_port}/repo')
                    script = stage / script.name
                    script.write_text(body, encoding='utf-8')
                job = Handler.find_job(home / device, queue(home, device, exe, script, PUBLISHER, css_wait))
                jobs.append(job)
                print(name, job, flush=True)
            for name, job in zip(names, jobs):
                result = job / 'result'
                deadline = time.monotonic() + 190
                while not (result / 'AGENT.LOG').is_file():
                    if time.monotonic() >= deadline:
                        raise TimeoutError(f'No result for {name}: {job.name}')
                    time.sleep(.4)
                report = (result / 'RESULT.TXT').read_text().splitlines()
                log = (result / 'DEBUG.LOG').read_text(errors='replace')
                print(name, report, log, sep='\n', flush=True)
                if report[0] == 'status=ok':
                    markers = [line.split('layout-probe ', 1)[1] for line in log.splitlines()
                               if 'layout-probe ' in line]
                    # Scripts with visible marker assertions must restore their coordinates.
                    # Stand-alone images and the LazyGit image script instead compare pixels.
                    if name in ('htmlreference-details-origin', 'pico-accordion-style-origin', 'chrome-named-details-origin'):
                        assert len(markers) == (5 if name == 'pico-accordion-style-origin' else 3), markers  # the first probe is the click, not a restored marker
                        markers = markers[1:]
                    if name in (*FRAGMENT_SAMPLES, ALIAS_SAMPLE):
                        assert len(markers) == 4, markers
                        markers = [markers[0], markers[3]]  # exclude click and target probes
                    if name == MULTICOL_SAMPLE:
                        assert len(markers) == 6, markers
                        left, right = (re.search(r' x=(\d+) y=(\d+) visible=1$', row) for row in markers[:2])
                        assert left and right and int(right[1]) - int(left[1]) >= 250 and left[2] == right[2], markers
                        markers = markers[:2] + markers[4:]  # exclude click and target
                        print('PASS SQLite native columns: first and 31st entries on the same visual row', flush=True)
                    if name == PICO_GRID:
                        assert len(markers) == 4, markers
                        positions = [re.search(r' x=(-?\d+) y=(-?\d+) visible=1$', row) for row in markers[:2]]
                        assert all(positions), markers
                        first_card, second_card = [tuple(map(int, match.groups())) for match in positions]
                        print(f'Pico card geometry (baseline, no Grid acceptance): {first_card}, {second_card}', flush=True)
                    if name in MULTICOL_LONG:
                        assert len(markers) == (6 if name == MULTICOL_LONG[0] else 4), markers
                        left, right = (re.search(r' x=(\d+) y=(\d+) visible=1$', row) for row in markers[:2])
                        assert left and right and int(right[1]) - int(left[1]) >= 250 and left[2] == right[2], markers
                        markers = markers[:2] + markers[-2:]
                        print('PASS SQLite C API: first and 154th entries in separate columns', flush=True)
                    if name == 'mediawiki-images-origin':
                        assert len(markers) == 3, markers
                        markers = markers[1:]  # separate section landmark from the two history points
                    if name == 'w3c-figures-float-origin':
                        assert len(markers) == 4, markers
                        positions = [re.search(r' x=(\d+) y=(\d+) visible=1$', row) for row in markers[:2]]
                        assert all(positions), markers
                        caption, body = [tuple(map(int, match.groups())) for match in positions]
                        aligned = caption[0] >= body[0]+150 and caption[1] > body[1]
                        print(f'W3C floating figure: caption {caption}, body {body}; aligned={aligned}', flush=True)
                        ok &= aligned and 'IMG eiffel.jpg: decoded' in log
                    if name == 'wai-irregular-tables-origin':
                        assert len(markers) == 6, markers
                        positions = [re.search(r' x=(\d+) y=(\d+) visible=1$', row) for row in markers[:3]]
                        assert all(positions), markers
                        header, first_cell, next_cell = [tuple(map(int, match.groups())) for match in positions]
                        aligned = header[0] < first_cell[0] == next_cell[0] and header[1] == first_cell[1] < next_cell[1]
                        print(f'WAI rowspan column X: {first_cell[0]}/{next_cell[0]}; aligned={aligned}', flush=True)
                        ok &= aligned
                    if name == 'python-module-index-origin':
                        assert len(markers) == 8, markers
                        coords = [re.search(r' x=(\d+) y=(\d+) visible=1$', row)
                                  for row in markers[:3] + markers[-2:]]
                        assert all(coords), markers
                        module, first_desc, next_desc, last_module, last_desc = [tuple(map(int, m.groups())) for m in coords]
                        aligned = (first_desc[0] > module[0] and first_desc[1] == module[1] < next_desc[1] and
                                   first_desc[0] == next_desc[0] == last_desc[0] > last_module[0] and
                                   last_desc[1] == last_module[1])
                        print(f'Python index description stops {first_desc[0]}/{next_desc[0]}/{last_desc[0]}: '
                              f'aligned={aligned}', flush=True)
                        ok &= aligned
                        markers = markers[:-2]  # the final row is measured after the Back comparison
                    if name == 'rustdoc-collections-origin':
                        assert len(markers) == 6, markers
                        positions = [re.search(r' x=(\d+) y=(\d+) visible=1$', row) for row in markers[:2]]
                        assert all(positions), markers
                        sidebar, body = [tuple(map(int, m.groups())) for m in positions]
                        aligned = body[0]-sidebar[0] >= 140 and abs(body[1]-sidebar[1]) <= 240
                        print(f'Rustdoc sidebar {sidebar}, body {body}: separate columns={aligned}', flush=True)
                        ok &= aligned
                        markers = markers[2:]
                    if name == 'iana-ipv4-special-origin':
                        assert len(markers) == 16, markers
                        coords = [re.search(r' x=(\d+) y=(\d+) visible=1$', row) for row in markers[:8]]
                        assert all(coords), markers
                        points = [tuple(map(int, m.groups())) for m in coords]
                        first, second = points[:4], points[4:]
                        assert [x for x, _ in first] == sorted({x for x, _ in first})
                        assert [x for x, _ in first] == [x for x, _ in second]
                        assert {y for _, y in first} == {first[0][1]} and {y for _, y in second} == {second[0][1]}
                        assert first[0][1] < second[0][1]
                        assert re.search(r'table-wrap rows=0-26 cols=10 min=\d+ width=\d+ font=\d+ fit=1', log)
                        assert 'table-wrap-fallback' not in log and 'flow-fallback' not in log
                        print(f'IANA address, name, RFC and date share four track stops: {first} / {second}', flush=True)
                    if name == 'govuk-details-style-origin':
                        assert len(markers) == 6, markers  # collapsed assertion and click precede both open pairs
                        markers = markers[2:]
                        # In addition to the 5 px open-state margin already checked by
                        # the old renderer, .govuk-details__text adds 15 px inside.
                        y = 32 if legacy_block_padding else 47
                        assert re.search(rf'We need to know your nationality .* y={y} visible=1$', markers[1]), markers
                        print(f'GOV.UK open details: first body row y={y}', flush=True)
                    if name == 'django-project-origin':
                        assert len(markers) == 2 and markers[0] == markers[1], markers
                        # The image-only jump/scroll does not alter the retained anchor pair.
                    midpoint = len(markers) // 2
                    assert (midpoint or name in (LAZYGIT[1], *WPT_REPEAT_PAINT, WPT_VERTICAL_ELASTIC, *IMAGE_WITHOUT_MARKERS)) and markers[:midpoint] == markers[midpoint:], markers
                    if name in (GRID_PLACEMENT, GRID_AUTOMATIC, GRID_LONGHAND, *GRID_SPAN_SAMPLES):
                        check_grid_placement(log, baseline=grid_placement_baseline,
                                             automatic=name == GRID_AUTOMATIC, spanning=name in GRID_SPAN_SAMPLES)
                    if name == GRID_TEMPLATE_AREAS:
                        assert midpoint == 3 and 'flow-fallback' not in log and 'native-fallback' not in log, log
                        header, sidebar, content = [tuple(map(int, re.search(r' x=(\d+) y=(\d+) visible=1$', m).groups()))
                                                    for m in markers[:midpoint]]
                        if grid_placement_baseline:
                            assert header[0] == sidebar[0] == content[0] and header[1] < sidebar[1] < content[1]
                            print(f'BASELINE: template areas still stacked: {header}, {sidebar}, {content}', flush=True)
                        else:
                            assert header[0] == content[0] == sidebar[0] + 130, (header, sidebar, content)
                            assert header[1] < sidebar[1] == content[1], (header, sidebar, content)
                            print(f'PASS Grid template area placement: {header}, {sidebar}, {content}', flush=True)
                    if name == GRID_RESPONSIVE_AREAS:
                        assert midpoint == 6 and 'flow-fallback' not in log and 'native-fallback' not in log, log
                        points = [tuple(map(int, re.search(r' x=(\d+) y=(\d+) visible=1$', m).groups()))
                                  for m in markers[:midpoint]]
                        header, left, middle, right, extra, footer = points
                        if grid_placement_baseline:
                            assert len({x for x, _ in points}) == 1 and len({y for _, y in points}) == len(points), points
                            print(f'BASELINE: responsive areas still stacked: {points}', flush=True)
                        else:
                            assert header[0] == left[0] == footer[0] and middle[0] == extra[0] == left[0] + 140, points
                            assert right[0] == left[0] + 480 and header[1] < left[1] == middle[1] == right[1] < extra[1] < footer[1], points
                            print(f'PASS responsive Grid template area placement: {points}', flush=True)
                    if name == GRID_MULTILINE_AREAS:
                        assert midpoint == 5 and 'flow-fallback' not in log and 'native-fallback' not in log, log
                        points = [tuple(map(int, re.search(r' x=(\d+) y=(\d+) visible=1$', m).groups()))
                                  for m in markers[:midpoint]]
                        header, left, middle, extra, footer = points
                        assert left[0] == footer[0] and header[0] == middle[0] == extra[0] == left[0] + 130, points
                        assert header[1] < left[1] == middle[1] < extra[1] < footer[1], points
                        print(f'PASS fixed Grid template areas with an empty corner and multiline item: {points}', flush=True)
                    if name == GRID_EXPLICIT_ROWS:
                        assert midpoint == 5 and 'flow-fallback' not in log and 'native-fallback' not in log, log
                        top = [tuple(map(int, re.search(r' top=(\d+) line=\d+ x=\d+ y=(\d+) visible=1$', m).groups()))
                               for m in markers[:midpoint]]
                        first, second, third, ad_one, ad_two = top
                        if grid_placement_baseline:
                            assert first < second < third < ad_one < ad_two, top
                            print(f'BASELINE explicit Grid rows follow source order: {top}', flush=True)
                        else:
                            assert first < ad_one < second < ad_two < third, top
                            print(f'PASS explicit Grid rows reorder five visible items: {top}', flush=True)
                    if name == GRID_FIXED_AUTO_FILL:
                        assert midpoint == 5 and 'flow-fallback' not in log and 'native-fallback' not in log, log
                        points = [tuple(map(int, re.search(r' x=(\d+) y=(\d+) visible=1$', m).groups()))
                                  for m in markers[:midpoint]]
                        a, b, c, d, e = points
                        if grid_placement_baseline:
                            assert len({x for x, _ in points}) == 1, points
                            assert all(left[1] < right[1] for left, right in zip(points, points[1:])), points
                            print(f'BASELINE fixed auto-fill spans still stacked: {points}', flush=True)
                        else:
                            assert a[0] == c[0] == e[0] and b[0] == a[0] + 220 and d[0] == c[0] + 110, points
                            assert a[1] == b[1] < c[1] == d[1] < e[1], points
                            print(f'PASS fixed auto-fill spans on three rows: {points}', flush=True)
                    if name == 'mdn-card-layout-origin':
                        assert midpoint == 2 and 'flow-fallback' not in log and 'native-fallback' not in log, log
                        left, right = [tuple(map(int, re.search(r' x=(\d+) y=(\d+) visible=1$', m).groups()))
                                       for m in markers[:midpoint]]
                        assert left[1] == right[1] and right[0] - left[0] >= 200, (left, right)
                        print(f'MDN adaptive card tracks: {left}, {right}', flush=True)
                    if name == 'mdn-cookbook-grid-origin':
                        assert midpoint == 3 and 'flow-fallback' not in log and 'native-fallback' not in log, log
                        points = [tuple(map(int, re.search(r' x=(\d+) y=(\d+) visible=1$', m).groups()))
                                  for m in markers[:midpoint]]
                        left, right, next_row = points
                        assert left[1] == right[1] and left[0] + 220 <= right[0], points
                        assert next_row[0] == left[0] and next_row[1] > left[1], points
                        print(f'MDN Layout Cookbook: two tracks then another row: {points}', flush=True)
                    if name == 'daisyui-pricing-card-origin':
                        positions, aligned = pricing_card_row(markers[:midpoint])
                        print(f'DaisyUI Pricing Card: {positions}; same row: {aligned}', flush=True)
                        ok &= aligned or allow_stacked_pricing
                    frames = sorted(result.glob('*.bmp'))
                    if name == 'django-project-origin':
                        assert len(frames) == 4, frames
                        posthog_colors = ((240, 191, 77), (226, 91, 40), (41, 73, 245))
                        posthog_copy = ROOT / 'build/django-posthog-guest.bmp'
                        heart_copy = ROOT / 'build/django-heart-guest.bmp'
                        import shutil
                        shutil.copyfile(frames[0], posthog_copy)
                        shutil.copyfile(frames[1], heart_copy)
                        with Image.open(frames[0]) as shot:
                            pixels = Counter(shot.convert('RGB').crop((24, 100, 1000, 718)).getdata())
                        observed = {color: pixels[color] for color in posthog_colors}
                        print(f'Django PostHog original logo color pixels: {observed}', flush=True)
                        assert all(count >= 12 for count in observed.values()), observed
                        assert 'decoded responsive thumbnail' in log and 'fundraising-heart' in log, log
                        heart_colors = ((217, 25, 92), (238, 33, 120), (173, 29, 69))
                        with Image.open(frames[1]) as shot:
                            pixels = Counter(shot.convert('RGB').crop((24, 100, 1000, 718)).getdata())
                        observed = {color: pixels[color] for color in heart_colors}
                        print(f'Django fundraising SVG color pixels: {observed}', flush=True)
                        assert all(count >= 8 for count in observed.values()), observed
                        frames = frames[2:]
                    if name in (*FRAGMENT_SAMPLES, ALIAS_SAMPLE, MULTICOL_SAMPLE):
                        assert len(frames) == 3 and frames[1].name.endswith('-target.bmp'), frames
                        frames = [frames[0], frames[2]]
                    if name in (ALIAS_SAMPLE, MULTICOL_SAMPLE):
                        navigations = re.findall(r'resource NAV fetch ', log)
                        assert len(navigations) == 1 and 'resource NAV received ' in log, log
                        print('PASS SQLite same-document alias: one document fetch across click and Back', flush=True)
                    if name == 'govuk-details-style-origin':
                        assert len(frames) == 3, frames
                        frames = frames[1:]
                        assert any(event.startswith('resource CSS govuk-frontend-') and ': OK ' in event
                                   for event in re.findall(r'resource CSS [^\n]+', log)), log
                    if name in ('rustdoc-collections-origin', 'rustdoc-collections-reading-origin'):
                        assert len(frames) == 3 and frames[0].name.endswith('-initial.bmp'), frames
                        if name == 'rustdoc-collections-origin':
                            with Image.open(frames[0]) as shot:
                                logo = rustdoc_logo_origin(shot)
                            print('Rustdoc original 48x48 RGB:', logo, flush=True)
                            ok &= logo is not None and 'IMG rust-logo-9a9549ea.svg: decoded (3297 bytes)' in log
                        frames=frames[1:]
                    first, returned = frames
                    if name == 'mdn-media-objects-origin':
                        assert 'IMG sharp-account_box-24px.svg: decoded' in log, log
                        assert 'IMG balloon-sq2.jpg: decoded' in log, log
                        assert 'native-fallback' not in log and 'flow-fallback' not in log, log
                        body_x, body_y = map(int, re.search(r' x=(\d+) y=(\d+) visible=1$', markers[0]).groups())
                        assert body_x == 221 and body_y == 0, markers
                        with Image.open(first) as frame:
                            origin = mdn_account_icon_origin(frame)
                            photo = frame.convert('RGB').crop((209, 108, 409, 308))
                        assert origin is not None, 'missing 80 px MDN account icon pixels'
                        assert sha256(photo.tobytes()).hexdigest() == (
                            'e1ebe7cd5efa4f691d8755415a250bd892b1554dee02a13eab3b4c4c48448c4f'
                        ), 'original MDN photo does not fill the left 200 px track'
                        print(f'MDN 200 px original JPEG beside the paragraph, account SVG at {origin}', flush=True)
                    if name == MDN_NESTED_MEDIA:
                        assert 'native-fallback' not in log and 'flow-fallback' not in log, log
                        nested = re.findall(r'nested-media-grid start=(\d+) tail=(\d+) track=(\d+)', log)
                        assert len(nested) == 2 and nested[0] == nested[1], log
                        assert int(nested[0][0]) < int(nested[0][1]) and nested[0][2] == '200', log
                        assert 'IMG balloon-sq2.jpg: reused nested surface' in log, log
                        with Image.open(first) as frame:
                            body = frame.convert('RGB').crop((209, 108, 409, 696))
                        expected = 'e1ebe7cd5efa4f691d8755415a250bd892b1554dee02a13eab3b4c4c48448c4f'
                        matches = [y + 108 for y in range(body.height - 199)
                                   if body.getpixel((0, y)) == (52, 119, 164)
                                   and sha256(body.crop((0, y, 200, y + 200)).tobytes()).hexdigest() == expected]
                        assert len(matches) == 1, matches
                        print(f'MDN original outer Grid at {nested[0][0]}, nested column 200 px, 200x200 JPEG on row {matches[0]}', flush=True)
                    if name == 'mdn-card-rows-origin':
                        assert all(f'IMG {image}: decoded' in log for image in ('balloons.jpg', 'balloons2.jpg')), log
                        with Image.open(first) as frame:
                            spans = mdn_card_jpeg_rows(frame)
                        assert spans[0] == spans[1] and spans[0][0] is not None and spans[0][1]-spans[0][0] == 200, spans
                        print(f'MDN first-row originals are each 200 px high: {spans}', flush=True)
                    if name in (APG_WIDGET, APG_GRID):
                        assert 'IMG index-2.svg: decoded (7106 bytes)' in log, log
                        with Image.open(first) as shot:
                            if name == APG_GRID:
                                # Independent white-matte exports of the same original.
                                # Calculated insets change the available track width.
                                origin = exact_picture(shot, 258, 232, (233, 208, 71), 17, 2,
                                    '3ce8468aa02584e9de42cff5ebb1a1f11b007436fdf82251f6c277e7799c1cdc')
                                size = '258x232'
                                if origin is None:
                                    origin = exact_picture(shot, 218, 196, (233, 208, 71), 15, 85,
                                        'e9c3975d47bb93d9a0fe00e7227877f6f4798814dd3d34e8b447c853fdf447cc')
                                    size = '218x196'
                                assert origin is not None, 'missing original fitted to the Grid track'
                                heading = re.search(r' x=(\d+) y=(\d+) visible=1$', markers[0])
                                assert heading is not None, markers
                                # Layout probes are relative to the 608 px reading surface.
                                x, y = map(int, heading.groups())
                                x, y = x + 208, y + 108
                                assert 240 <= origin[0] - x <= 340, (origin, x)
                                assert 0 <= origin[1] - y <= 100, (origin, y)
                                print(f'APG Grid heading {(x, y)} beside {size} RGB {origin}', flush=True)
                            else:
                                origin = exact_picture(shot, 267, 240, (233, 208, 71), 18, 2,
                                    '0253173d00ed5744f952cbb7cdc17d1e3b0693f40c40cc494d8b0929af402e6a')
                                assert origin is not None, 'missing original in the article viewport'
                                print(f'APG widget card original 267x240 RGB: {origin}', flush=True)
                    if name == 'wai-apg-late-pictures-origin':
                        with Image.open(first) as frame:
                            hits = wai_apg_late_pixels(frame)
                        print(f'APG viewport original 95x95 RGB: {hits}', flush=True)
                        initial, late = log.split('late-picture mark=', 1)
                        ok &= (set(hits) == {'nodes', 'people'} and hits['nodes'][1] < hits['people'][1]
                               and 'resource LATE' not in initial
                               and 'LATE index-6.svg: decoded (786 bytes)' in late
                               and 'LATE index-7.svg: decoded (1696 bytes)' in late)
                    if name == 'w3c-figures-float-origin':
                        with Image.open(first) as frame:
                            # The page's width with auto height yields 136x201, not the
                            # direct image's 163x240 or the intrinsic file dimensions.
                            origin = exact_picture(frame, 136, 201, (199, 190, 234), 0, 0,
                                '35fd3802abb30a061c87dd2d2d0d3538ddd2f6f18cf7bb1c85fda6b74bbaff3a')
                        print(f'W3C floating original image exact RGB: {origin}', flush=True)
                        ok &= origin is not None and origin[0] > body[0]+208
                    with Image.open(first) as a, Image.open(returned) as b:
                        assert a.size == b.size == (1024, 768)
                        assert not ImageChops.difference(a.convert('RGB'), b.convert('RGB')).crop((24, 100, 1000, 718)).getbbox(), name
                        if name in GRID_SPAN_SAMPLES and not grid_placement_baseline:
                            assert_grid_span_paint(a)
                        if name == GRID_TEMPLATE_AREAS and not grid_placement_baseline:
                            assert_grid_area_paint(a)
                        if name == GRID_RESPONSIVE_AREAS and not grid_placement_baseline:
                            assert_responsive_grid_paint(a)
                        if name == GRID_FIXED_AUTO_FILL and not grid_placement_baseline:
                            assert_fixed_auto_fill_paint(a)
                        if name in WPT_REPEAT_PAINT:
                            assert_collapsed_gutters_paint(a, name)
                        if name == WPT_VERTICAL_ELASTIC:
                            assert_vertical_elastic_paint(a.convert('RGB').crop((24,100,1000,718)))
                        if name == WPT_IMG_DIM:
                            assert 'flow-fallback' not in log and 'native-fallback' not in log, log
                            assert len(re.findall(r'resource NET receive role=IMG ', log)) == 1, log
                            assert re.search(r'resource SMALL green\.png: decoded ', log), log
                            assert_wpt_image_dimensions(a)
                        if name in (TAILWIND_GAP, TAILWIND_GAP_GRID):
                            tiles = tailwind_gap_tiles(a)
                            print(f'Tailwind Basic example caption ink: {tiles}', flush=True)
                            if name == TAILWIND_GAP_GRID:
                                assert re.search(r'resource CSS [^\n]+: OK \(\d+ bytes\)', log), log
                                if not tiles:
                                    print(f'Tailwind Basic example theme tiles: {tailwind_theme_tiles(a)}', flush=True)
                        if name == TAILWIND_THEME:
                            assert len(re.findall(r'resource CSS [^\n]+: OK \(\d+ bytes\)', log)) >= 2, log
                            print(f'Tailwind Basic example theme tiles: {tailwind_theme_tiles(a)}', flush=True)
                    print(f'PASS {name}: identical layout coordinates and content pixels after Back', flush=True)
                    if name in (BITLXC[0], LAZYGIT[0]):
                        files, about = markers[:midpoint]
                        left_x, left_y = map(int, re.search(r' x=(-?\d+) y=(-?\d+)', files).groups())
                        right_x, right_y = map(int, re.search(r' x=(-?\d+) y=(-?\d+)', about).groups())
                        print('File row and About:', (left_x, left_y), (right_x, right_y), flush=True)
                        ok &= right_x - left_x >= 200 and abs(right_y - left_y) < 400
                    if name == 'bitlxc-readme-origin':
                        with Image.open(first) as frame:
                            crop = frame.convert('RGB').crop((24, 100, 1000, 718))
                            teal = sum(count for count, color in crop.getcolors(crop.width * crop.height)
                                       if color == (0, 128, 128))
                        print(f'Original README image: {teal} teal desktop pixels', flush=True)
                        ok &= teal > 500
                    if name == LAZYGIT[1]:
                        # The README PNG's terminal palette:
                        # count three saturated block colors, not the page/toolbar skin.
                        with Image.open(first) as frame:
                            crop = frame.convert('RGB').crop((24, 100, 1000, 718))
                            colors = Counter(crop.getdata())
                            counts = [colors[color] for color in ((42, 212, 127), (255, 102, 255), (51, 255, 255))]
                        print(f'Original README logo (green, magenta, cyan pixels): {counts}', flush=True)
                        ok &= min(counts) >= 200
                    if name == 'linux-kernel-guide-origin':
                        first_load = log.split('kernel-linked-document line', 1)[0]
                        css_ok = all(f'resource CSS {sheet}: OK' in first_load for sheet in
                                     ('pygments.css', 'alabaster.css', 'basic.css', 'custom.css'))
                        ok &= css_ok
                        print(f'Kernel guide external styles: {css_ok}', flush=True)
                    if name == 'w3c-mediaqueries-origin':
                        required = all(f'resource CSS {name}: OK' in log for name in ('W3C-WD', 'base.css'))
                        no_dark = 'resource CSS dark.css:' not in log
                        ok &= required and no_dark
                        print(f'W3C stylesheet/import accepted: {required}; no dark request: {no_dark}', flush=True)
                    if name == 'sqlite-language-origin':
                        ok &= 'resource CSS sqlite.css: OK' in log
                    if name in ('curl-logo-origin', 'w3c-svg-origin'):
                        y_end = 141 if name == 'curl-logo-origin' else 500
                        with Image.open(first) as frame:
                            region = frame.convert('RGB').crop((24, 100, 992, y_end))
                            colors = Counter(region.getdata())
                        if name == 'curl-logo-origin':
                            white = colors[(255, 255, 255)]
                            # Count glyph pixels bracketed by original #093754 on the
                            # same scanline; a dark region elsewhere must not pass.
                            on_navy = sum(all(any(region.getpixel((v, y)) == (9, 55, 84)
                                                  for v in range(max(0, x + a), min(region.width, x + b)))
                                              for a, b in ((-20, 0), (1, 21)))
                                          for y in range(region.height) for x in range(region.width)
                                          if region.getpixel((x, y)) == (255, 255, 255))
                            print(f'curl header SVG pure white pixels: {white}; on author navy: {on_navy}', flush=True)
                            ok &= white > 100 and on_navy > 100
                            ok &= 'IMG curl-white-symbol.svg: decoded' in log
                        else:
                            blue = colors[(0, 90, 156)]
                            print(f'W3C standalone SVG solid blue pixels: {blue}', flush=True)
                            ok &= blue > 40
                    if name == 'iana-logo-origin':
                        with Image.open(first) as frame:
                            colors = Counter(frame.convert('RGB').crop((24, 100, 992, 215)).getdata())
                            blue, green = colors[(6, 115, 186)], colors[(17, 161, 78)]
                        print(f'IANA header SVG solid pixels: blue {blue}, green {green}', flush=True)
                        ok &= blue > 500 and green > 200
                        ok &= bool(re.search(r'IMG iana-logo-header\.[^:]+: decoded \(\d+ bytes\)', log))
                    if name == 'postgresql-logo-origin':
                        # Measure the first band of the elephant's opaque ink.
                        # Later #336791 links and the wide release banner do not
                        # belong to it. 2rem at a 16px root fits to 31x32 pixels
                        # before removing the transparent/non-blue silhouette.
                        with Image.open(first) as frame:
                            header = frame.convert('RGB').crop((24, 104, 992, 350))
                            ink = header.load()
                            band = []
                            for y in range(header.height):
                                row = [(x, y) for x in range(header.width) if ink[x, y] == (51, 103, 145)]
                                if row:
                                    band.extend(row)
                                elif band:
                                    break
                        w = h = 0
                        if band:
                            xs, ys = zip(*band)
                            w, h = max(xs) - min(xs) + 1, max(ys) - min(ys) + 1
                        print(f'PostgreSQL elephant opaque blue: {len(band)} px, {w}x{h} bounds', flush=True)
                        ok &= (len(band) >= 130 and 22 <= w <= 31 and 22 <= h <= 32 and
                               bool(re.search(r'IMG elephant\.png: decoded \(\d+ bytes\)', log)))
                    if name in SVG_EXPORTS:
                        with Image.open(first) as frame:
                            origin = exact_picture(frame, *SVG_EXPORTS[name])
                        print(f'{name}: exact RGB reference at {origin}', flush=True)
                        ok &= origin is not None
                    if name in GIF_EXPORTS:
                        with Image.open(first) as frame:
                            origin = exact_picture(frame, *GIF_EXPORTS[name])
                        print(f'{name}: exact RGB first-frame reference at {origin}', flush=True)
                        ok &= origin is not None
                        if name == 'w3c-legacy-layout-origin':
                            ok &= 'IMG anon-block.gif: decoded (3116 bytes)' in log
                    if name == 'unicode-emoji-counts-origin':
                        coordinates = [re.search(r' x=(\d+) y=(\d+) visible=1$', item) for item in markers[:midpoint]]
                        if len(coordinates) == 3 and all(coordinates):
                            points = [tuple(map(int, match.groups())) for match in coordinates]
                            print(f'Unicode count table headings: {points}', flush=True)
                            aligned = len({y for _, y in points}) == 1 and points[0][0] < points[1][0] < points[2][0]
                        else:
                            aligned = False
                        ok &= aligned
                    if name == 'freebsd-basics-origin':
                        coordinates = [re.search(r' x=(\d+) y=(\d+) visible=1$', item) for item in markers[:midpoint]]
                        if len(coordinates) == 2 and all(coordinates):
                            (x1, y1), (x2, y2) = (tuple(map(int, match.groups())) for match in coordinates)
                            aligned = y1 == y2 and x2 >= x1 + 40
                            print(f'FreeBSD table row: command ({x1}, {y1}), summary ({x2}, {y2})', flush=True)
                        else:
                            aligned = False
                        ok &= aligned
                    if name == 'python-turtle-origin':
                        with Image.open(first) as frame:
                            figure = turtle_star_pixels(frame)
                        print(f'Python turtle original star: exact 240x240 RGB reference at {figure}', flush=True)
                        ok &= figure is not None and 'IMG turtle-star.png: decoded' in log
                    if name == 'gimp-crop-origin':
                        # Colors in the three original crop-grow diagrams, not text or UI.
                        with Image.open(first) as frame:
                            colors = Counter(frame.convert('RGB').crop((24, 104, 992, 710)).getdata())
                        cyan, dark, purple = [colors[c] for c in ((147, 241, 231), (73, 120, 115), (110, 17, 110))]
                        print(f'GIMP original diagram ink: cyan {cyan}, dark {dark}, purple {purple}', flush=True)
                        ok &= cyan >= 13000 and dark >= 7000 and purple >= 200
                        expected_imgs = ('tool-options-crop', 'crop-grow-1', 'crop-grow-2', 'crop-grow-3')
                        ok &= all(f'IMG {image}.png: decoded' in log for image in expected_imgs)
                    if name == 'w3c-eiffel-origin':
                        with Image.open(first) as frame:
                            origin = w3c_eiffel_pixel_origin(frame)
                        print(f'W3C original 163x240 JPEG exact RGB: {origin}', flush=True)
                        ok &= origin is not None
                    if name in ('wai-dog-origin', 'wai-informative-origin'):
                        with Image.open(first) as frame:
                            origin = wai_dog_pixel_origin(frame)
                        print(f'WAI original 148x149 JPEG pixel landmarks: {origin}', flush=True)
                        ok &= origin is not None
                        if name == 'wai-informative-origin':
                            ok &= bool(re.search(r'IMG dog\.jpg: decoded \(\d+ bytes\)', log))
                    if name == 'lua-manual-origin':
                        with Image.open(first) as frame:
                            crop = frame.convert('RGB').crop((24, 100, 1000, 718))
                            pixels = sum(color == (0, 0, 124) for color in crop.getdata())
                        print(f'Original Lua logo: {pixels} navy pixels', flush=True)
                        ok &= pixels > 500
                        for resource in ('lua.css', 'index.css'):
                            ok &= f'resource CSS {resource}: OK' in log
                shot_count = 4 if name == 'django-project-origin' else 3 if name in (*FRAGMENT_SAMPLES, ALIAS_SAMPLE, MULTICOL_SAMPLE, 'govuk-details-style-origin', 'rustdoc-collections-origin', 'rustdoc-collections-reading-origin') else 2
                ok &= (report[0] == 'status=ok' and f'screenshots={shot_count}' in report and
                       (result / 'AGENT.LOG').read_text().splitlines() == ['state=exited', 'exit=0'])
        finally:
            for job in jobs:
                if not (job / 'result/AGENT.LOG').is_file():
                    atomic_text(job / 'cancel', 'cancel\n')
            server.shutdown()
        if replay:
            print('Replay source counts:', dict(site.hits), flush=True)
            ok &= site.hits['/screenshot'] == site.hits['/avatar'] == site.hits['/repo'] == len(names)
    return ok


if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('exe', type=Path)
    p.add_argument('samples', nargs='*', choices=('gnu-make-origin', 'curl-doc-origin',
                                                 'expat-issue-origin', 'expat-pull-origin',
                                                 *BITLXC, *LAZYGIT, 'lua-manual-origin', 'sqlite-language-origin',
                                                 'iana-reserved-origin', 'iana-logo-origin', 'iana-ipv4-special-origin', 'rustdoc-collections-origin', 'rustdoc-collections-reading-origin',
                                                 'curl-logo-origin', 'w3c-svg-origin', 'w3c-mediaqueries-origin', 'w3c-figures-float-origin', 'w3c-eiffel-origin', 'mediawiki-images-origin', 'pngsuite-origin',
                                                 'postgresql-tutorial-origin', 'postgresql-logo-origin',
                                                 'django-project-origin', 'wai-apg-home-origin', APG_WIDGET, APG_GRID, 'wai-apg-late-pictures-origin', 'wai-informative-origin', 'wai-dog-origin', 'gimp-crop-origin',
                                                 'python-turtle-origin', 'python-module-index-origin', 'freebsd-basics-origin', 'wai-irregular-tables-origin', *FRAGMENT_SAMPLES, ALIAS_SAMPLE, MULTICOL_SAMPLE, *MULTICOL_LONG,
                                                 'unicode-emoji-counts-origin', 'emojipedia-keycap-origin',
                                                 'enclosed-alphanumerics-origin', 'unicode-circled-origin', 'wpt-details-closed-origin',
                                                 'htmlreference-details-origin', 'pico-accordion-style-origin', PICO_GRID,
                                                 TAILWIND_GAP, TAILWIND_GAP_GRID, TAILWIND_THEME, 'garth-css-var-origin',
                                                 'daisyui-pricing-card-origin', 'mdn-card-layout-origin', 'mdn-cookbook-grid-origin', 'mdn-card-rows-origin', 'mdn-media-objects-origin', MDN_NESTED_MEDIA, 'mdn-sticky-footer-origin', 'mdn-flex-sticky-footer-origin',
                                                 'govuk-details-style-origin', 'chrome-named-details-origin', 'wpt-flex-flow-wrap-origin', 'wpt-flex-flow-reverse-origin',
                                                 'wpt-flex-align-content-origin', 'wpt-flex-align-around-origin', 'wpt-flex-align-center-origin',
                                                 'wpt-grid-align-between-origin', *WPT_REPEAT_PAINT, WPT_VERTICAL_ELASTIC, WPT_IMG_DIM,
                                                 GRID_PLACEMENT, GRID_AUTOMATIC, GRID_LONGHAND, *GRID_SPAN_SAMPLES, GRID_TEMPLATE_AREAS, GRID_RESPONSIVE_AREAS, GRID_MULTILINE_AREAS, GRID_EXPLICIT_ROWS, GRID_FIXED_AUTO_FILL,
                                                 *SVG_EXPORTS, *GIF_EXPORTS))
    p.add_argument('--css-wait-seconds', type=int, choices=range(8, 31), default=8, metavar='8..30',
                   help='override the stylesheet wait only for queued test jobs (default: 8)')
    p.add_argument('--replay-bitlxc', action='store_true', help='diagnostic against saved repository responses only')
    p.add_argument('--legacy-block-padding', action='store_true',
                   help='accept the historical y=32 GOV.UK details baseline only')
    p.add_argument('--allow-stacked-pricing-row', action='store_true',
                   help='allow the old stacked DaisyUI price only for baseline diagnostics')
    p.add_argument('--grid-placement-baseline', action='store_true',
                   help='require a stacked Grid by Example baseline instead of the correct placement')
    args = p.parse_args()
    default = BITLXC if args.replay_bitlxc else ('gnu-make-origin', 'curl-doc-origin')
    if args.css_wait_seconds != 8:
        print(f'DIAGNOSTIC ONLY: CSS wait override {args.css_wait_seconds} s', flush=True)
    raise SystemExit(not check(args.exe, args.samples or default, replay=args.replay_bitlxc,
                               css_wait=args.css_wait_seconds, allow_stacked_pricing=args.allow_stacked_pricing_row,
                               legacy_block_padding=args.legacy_block_padding,
                               grid_placement_baseline=args.grid_placement_baseline))
