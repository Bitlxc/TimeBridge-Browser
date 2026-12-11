"""Check object fitting and position pixels, in-memory reuse and Back."""
import argparse
import io
from pathlib import Path

from PIL import Image, ImageChops
from grid_image_track_autodebug import COLORS, PNG, stripes
from table_row_boundaries_autodebug import execute

MATTE = (225, 232, 211)
PAGES = {
    '/shape.png': (PNG, 'image/png'),
    '/next': b'<h1>Position destination</h1>',
    '/position': b'''<!doctype html><style>
        body {background:#e1e8d3}
        img {display:block;width:60px;height:60px;object-fit:cover}
        .left {object-position:top left}
        .right {--focus:right;object-position:var(--focus)}
        .contain {width:150px;object-fit:contain;object-position:right 0% bottom 0%}
        .bottom {height:94px;width:60px;object-fit:contain;object-position:50% 87.5%}
    </style><p>Object position sample</p>
    <img class=left src=/shape.png alt="Left crop">
    <img class=right src=/shape.png alt="Right crop">
    <img class=contain src=/shape.png alt="Right matte">
    <img class=bottom src=/shape.png alt="Lower matte">
    <p><a href=/next>Open position destination</a></p>''',
}
DENSE = b'''<!doctype html><style>
    img {display:block; width:32px; height:48px; object-fit:cover}
    .short {width:30px; height:30px}
    .left {object-position:left}
    .right {object-position:right}
    .quarter {object-position:25% 50%}
</style><p>Object position sample</p>
<img class="short left" src=/shape.png>
<img class="short right" src=/shape.png>
<img class=left src=/shape.png>
<img class=right src=/shape.png>
<img class=quarter src=/shape.png>
<img src=/shape.png>
<img class=left src=/shape.png>
<img class=right src=/shape.png>
<p><a href=/next>Open position destination</a></p>'''
LENGTHS = b'''<!doctype html><style>
    body {background:#e1e8d3}
    img {display:block;width:60px;height:60px;object-fit:cover}
    .clipped-cover {object-position:-15px 10px}
    .right-cover {object-position:bottom 0 right -15px}
    .clipped-contain {width:150px;object-fit:contain;object-position:bottom 1px right 2px}
    .invisible {object-position:8191px 0}
</style><p>Object position sample</p>
<img class=clipped-cover src=/shape.png alt="Clipped cover">
<img class=right-cover src=/shape.png alt="Right cover">
<img class=clipped-contain src=/shape.png alt="Clipped contain">
<div style="background:#ffe22a"><img class=invisible src=/shape.png alt="Offscreen object"></div>
<p><a href=/next>Open position destination</a></p>'''
CALC = b'''<!doctype html><style>
    body {background:#e1e8d3}
    img {display:block;width:60px;height:60px;object-fit:cover}
    .clipped-cover {object-position:calc(25% + 1.25px) 7.75px}
    .right-cover {--inset:1.25px;object-position:bottom 0 right calc(25% + var(--inset))}
    .clipped-contain {width:150px;object-fit:contain;object-position:bottom .75px right calc(25% + 1.25px)}
</style><p>Object position sample</p>
<img class=clipped-cover src=/shape.png alt="Clipped cover">
<img class=right-cover src=/shape.png alt="Right cover">
<img class=clipped-contain src=/shape.png alt="Clipped contain">
<p><a href=/next>Open position destination</a></p>'''
NATURAL = b'''<!doctype html><style>
    body {background:#e1e8d3}
    img {display:block;width:60px;height:60px}
    .crop {object-fit:none;object-position:right -15px top 12px}
    .small {--fit:scale-down;object-fit:var(--fit);object-position:right bottom}
    .large {width:150px;height:80px;object-fit:scale-down;object-position:right bottom}
    .invisible {object-fit:none;object-position:right 61px bottom 0}
</style><p>Object position sample</p>
<img class=crop src=/shape.png alt="Natural crop">
<img class=small src=/shape.png alt="Scale down">
<img class=large src=/shape.png alt="Natural size in spare room">
<div style="background:#ffe22a"><img class=invisible src=/shape.png alt="Offscreen object"></div>
<p><a href=/next>Open position destination</a></p>'''
FILL = b'''<!doctype html><style>
    body {background:#e1e8d3}
    img {display:block;width:60px;height:60px}
    .auto {height:auto;--shift:7.25px;object-position:calc(150% + var(--shift)) 9px}
    .edges {object-fit:fill;object-position:bottom 1px right 2px}
    .percent {object-position:-130% 220%}
    .invisible {object-position:61px 0}
</style><p>Object position sample</p>
<img class=auto src=/shape.png alt="Auto-height positive shift">
<img class=edges src=/shape.png alt="Right and bottom offsets">
<img class=percent src=/shape.png alt="Unshifted percentages">
<img src=/shape.png alt="Unshifted with default position">
<div style="background:#ffe22a"><img class=invisible src=/shape.png alt="Offscreen object"></div>
<p><a href=/next>Open position destination</a></p>'''
SCRIPT = '''TBDEBUG 1
ON_FAILURE_SHOT unavailable
OPEN {base}/position
WAIT COMPLETE 15000
LOG position-ready
ASSERT_VISIBLE "Object position sample"
ASSERT_VISIBLE "Open position destination"
SHOT position
CLICK_TEXT "Open position destination"
WAIT COMPLETE 15000
ASSERT_VISIBLE "Position destination"
BACK
WAIT COMPLETE 15000
ASSERT_VISIBLE "Open position destination"
SHOT returned
EXIT
'''
ORIGIN = '''TBDEBUG 1
ON_FAILURE_SHOT unavailable
OPEN https://wpt.live/css/css-images/object-fit-cover-png-002i.html
WAIT COMPLETE 30000
LOG wpt-ready
SHOT position
OPEN about:blank
BACK
WAIT COMPLETE 30000
SHOT returned
EXIT
'''


def rgb(result, label):
    with Image.open(next(result.glob(f'*-{label}.bmp'))) as img:
        return img.convert('RGB').crop((24, 108, 992, 690))


def boxes(frame, expected, row=0):
    """Find exact RGB at locations whose selected scanline matches first."""
    width, height = expected.size
    pattern = expected.crop((0, row, width, row+1)).tobytes()
    hits = []
    for y in range(frame.height-height+1):
        scan = frame.crop((0, y+row, frame.width, y+row+1)).tobytes()
        at = scan.find(pattern)
        while at >= 0:
            if at%3 == 0:
                x = at//3
                if frame.crop((x, y, x+width, y+height)).tobytes() == expected.tobytes():
                    hits.append((x, y))
            at = scan.find(pattern, at+1)
    return hits


def raster(width, height, sample):
    im = Image.new('RGB', (width, height))
    im.putdata([sample(x, y) for y in range(height) for x in range(width)])
    return im


def check(log, result, sample):
    frame, back = (rgb(result, name) for name in ('position', 'returned'))
    assert ImageChops.difference(frame, back).getbbox() is None
    if sample.origin_fill:
        assert log.count('colors-16x8.png: fetch start') == 1, log
        colors = ((0, 0, 255), (0, 0, 0), (255, 128, 128), (0, 255, 0))
        fill = raster(48, 32, lambda x, y: colors[2*(y//16)+x//24])
        fills = boxes(frame, fill)
        x, y = fills[0]
        assert (x, y+32) in fills and (x, y+64) in fills, fills
        matte = frame.getpixel((x-6, y))
        offset = raster(48, 32, lambda u, v: fill.getpixel((u+2, v+1)) if u<46 and v<31 else matte)
        actual = frame.crop((x, y+96, x+48, y+128))
        if sample.baseline:
            assert ImageChops.difference(actual, fill).getbbox() is None
            print('Reproduced WPT fill: fourth image stays unshifted despite bottom 1px right 2px')
        else:
            assert ImageChops.difference(actual, offset).getbbox() is None
            print('PASS WPT fill: fourth image clips two pixels horizontally and one vertically')
        return
    if sample.origin_none or sample.origin_scale_down or sample.origin_none_svg:
        ext = 'svg' if sample.origin_none_svg else 'png'
        suffix = '-noSize' if sample.origin_none_svg == 'ratio' else ''
        assert log.count(f'colors-16x8{suffix}.{ext}: fetch start') == 1, log
        colors = ((0, 0, 255), (0, 0, 0), (255, 128, 128), (0, 255, 0))
        if sample.origin_none_svg == 'ratio':
            scaled = boxes(frame, raster(48, 24, lambda x, y: colors[2*(y//12)+x//24]))
            (x, y), *_ = scaled
            assert (x, y+40) in scaled and (x, y+66) in scaled, scaled
            print(f'PASS WPT viewBox-only SVG: fallback object size and fit offsets {scaled[:3]}')
            return
        natural = boxes(frame, raster(16, 8, lambda x, y: colors[2*(y//4)+x//8]))
        if sample.baseline:
            fills = boxes(frame, raster(48, 32, lambda x, y: colors[2*(y//16)+x//24]))
            x, y = fills[0]
            assert (x, y+32) in fills
            assert (x+32, y) not in natural and (x, y+56) not in natural
            print(f'Reproduced WPT natural-fit case: stretched 48x32 at {(x, y)} and {(x, y+32)}, natural positions missing')
        else:
            right, left, quarter = sorted(natural, key=lambda point: point[1])[:3]
            assert left == (right[0]-32, right[1]+56)
            assert quarter == (left[0]+8, right[1]+70)
            print(f'PASS WPT natural fit: natural-size top right, bottom left and quarter positions {right, left, quarter}')
        return
    if sample.origin_svg_range:
        assert log.count('colors-8x16.svg: fetch start') == 1, log
        colors = ((0, 0, 255), (0, 0, 0), (255, 128, 128), (0, 255, 0))
        tile = raster(10, 20, lambda x, y: colors[2*(y//10)+x//5])
        full = sorted(boxes(frame, tile), key=lambda point: point[1])
        (x, y), *_ = full
        assert [(x+d, y+r*20) for r, d in enumerate((0, 1, 4, 6, 7))] == full, full
        assert (x-1, y-20) in boxes(frame, tile.crop((1, 0, 10, 20)))
        assert (x+10, y+100) in boxes(frame, tile.crop((0, 0, 9, 20)))
        print(f'PASS WPT SVG contain: five full and two clipped positions, one fetch and exact Back: {full}')
        return
    if sample.origin_percent_range:
        colors = ((0, 0, 255), (0, 0, 0), (255, 128, 128), (0, 255, 0))
        tile = raster(20, 10, lambda x, y: colors[2*(y//5)+x//10])
        locations = boxes(frame, tile)
        assert log.count('colors-16x8.png: fetch start') == 1, log
        x, _ = next(point for point in locations if point[1] == 65)
        assert all((x, y) in locations for y in (21, 42, 65, 87, 108)), locations
        print(f'WPT percentage offsets, full 20x10 images at {locations}')
        if sample.baseline:
            assert (x, 5) in locations and (x, 125) in locations, locations
        else:
            assert (x, 0) in boxes(frame, tile.crop((0, 1, 20, 10)))
            assert (x, 131) in boxes(frame, tile.crop((0, 0, 20, 9)))
        return
    if sample.origin_contain:
        tile = raster(16, 32, lambda x, y: ((0, 0, 255), (0, 0, 0), (255, 128, 128), (0, 255, 0))[
            2*(y//16)+x//8])
        locations = boxes(frame, tile)
        assert log.count('colors-8x16.png: fetch start') == 1, log
        right, left, quarter = sorted(locations, key=lambda point: point[1])[:3]
        assert left == (right[0]-32, right[1]+32) and quarter == (left[0]+8, left[1]+32), locations
        # `bottom 1px right 2px` moves the image two left of the right
        # edge and one above the box. The top source row is clipped.
        clipped = boxes(frame, tile.crop((0, 1, 16, 32)))
        expected = (right[0]-2, right[1]+96)
        print(f'WPT contain positions {right}, {left}, {quarter}; length offset expected {expected}, matches {clipped}')
        if sample.baseline:
            assert (left[0]+16, expected[1]) in locations and expected not in clipped
        else:
            assert expected in clipped, (expected, clipped)
        return
    if sample.origin or sample.origin_svg:
        horizontal = sample.origin_svg == 'horizontal'
        shape = '16x8' if horizontal else '8x16'
        asset = f'colors-{shape}.' + ('svg' if sample.origin_svg else 'png')
        if sample.origin_svg and sample.baseline:
            assert f'IMG {asset}: decode failed' in log
            assert log.count(f'{asset}: fetch start') == 1
            print('Reproduced: the SVG was downloaded once and rejected by the decoder')
            return
        assert any(f'IMG {prefix}{asset}: decoded' in log for prefix in ('', 'support/')), log
        if horizontal:
            colors = ((0, 0, 255), (0, 0, 0), (255, 128, 128), (0, 255, 0))
            right, left = (boxes(frame, raster(48, 32, lambda x, y: colors[2*(y//16)+(x >= edge)]))
                           for edge in (16, 32))
            assert log.count(f'{asset}: fetch start') == 1, log
            assert any((x, y+32) in left for x, y in right), (right, left)
            print(f'PASS WPT horizontal cover: right {right}, left {left}, one fetch and exact Back pixels')
            return
        # Blue/black and pink/green halves of the public WPT's tall image.
        top = boxes(frame, raster(48, 32, lambda x, y: (0, 0, 255) if x < 24 else (0, 0, 0)))
        bottom = boxes(frame, raster(48, 32, lambda x, y: (255, 128, 128) if x < 24 else (0, 255, 0)))
        print(f'WPT {asset} whole RGB rectangles: top {top}, bottom {bottom}')
        assert log.count(f'{asset}: fetch start') == 1, log
        if sample.baseline:
            assert not top and not bottom
        else:
            assert any((x, y+32) in bottom for x, y in top), (top, bottom)
            print('PASS WPT 48x32 top and bottom crops in source order, one image fetch, and exact Back pixels')
        return
    if sample.dense:
        left = boxes(frame, raster(30, 30, lambda x, y: COLORS[x//15]))
        right = boxes(frame, raster(30, 30, lambda x, y: COLORS[2+x//15]))
        print(f'Dense gallery 30x30 crops: left {left}, right {right}')
        assert (not left and not right) if sample.baseline else left and right and left[0][1] < right[0][1]
        return
    if sample.fill:
        auto = raster(60, 30, lambda x, y: stripes(2*(x-7), 2*(y-9)) if x>=7 and y>=9 else MATTE)
        edges = raster(60, 60, lambda x, y: stripes(2*(x+2), y+1) if x<58 and y<59 else MATTE)
        plain = raster(60, 60, lambda x, y: stripes(x*2, y))
        empty = raster(60, 60, lambda x, y: (255, 226, 42))
        (x, y), *_ = boxes(frame, auto, 9)
        assert (x, y+30) in boxes(frame, edges)
        plain_positions = boxes(frame, plain)
        assert (x, y+90) in plain_positions and (x, y+150) in plain_positions
        assert ImageChops.difference(frame.crop((x,y+210,x+60,y+270)), empty).getbbox() is None
        assert log.count(f'shape.{sample.fill}: decoded (') == 4, log
        print(f'PASS fill {sample.fill}: auto height, both shift directions, full crop, four decodes for five images and exact Back')
        return
    if sample.natural:
        crop = raster(60, 60, lambda x, y: MATTE if y < 12 else stripes(x+45, y-12))
        smaller = raster(60, 60, lambda x, y: MATTE if y < 30 else stripes(x*2, (y-30)*2))
        larger = raster(150, 80, lambda x, y: MATTE if y < 20 or x < 30 else stripes(x-30, y-20))
        empty = raster(60, 60, lambda x, y: (255, 226, 42))
        rows = [boxes(frame, target, first) for target, first in
                ((crop, 12), (smaller, 30), (larger, 20))]
        print(f'Natural fit image boxes: {rows}')
        x, y = rows[0][0]
        assert (x, y+60) in rows[1] and (x-45, y+120) in rows[2], rows
        assert ImageChops.difference(frame.crop((x, y+200, x+60, y+260)), empty).getbbox() is None
        print('PASS natural crop, scale-down chooses both branches, empty intersection, one fetch and exact Back')
        return
    if sample.calc or sample.calc_svg:
        cover = raster(60, 60, lambda x, y: MATTE if y < 8 else stripes(x+14, y-8))
        right = raster(60, 60, lambda x, y: stripes(x+46, y))
        contain = raster(150, 60, lambda x, y: stripes(x-21, y+1) if 21 <= x < 141 and y < 59 else MATTE)
        results = [boxes(frame, cover, 8), boxes(frame, right), boxes(frame, contain)]
        print(f'Calc and fractional positions: {results}')
        if sample.baseline:
            center = boxes(frame, raster(60, 60, lambda x, y: stripes(x+30, y)))
            x, y = center[0]
            assert (x, y+60) in center
            assert (x, y) not in results[0] and (x, y+60) not in results[1] and (x-45, y+120) not in results[2]
            print('Reproduced: the old version centers both cover images and misses each expected box')
        else:
            assert all(results), results
            x, y = results[0][0]
            assert (x, y+60) in results[1] and (x-45, y+120) in results[2], results
            print('PASS calc with positive/negative slack, fractional px, CSS variables, shared fetch and exact Back')
        return
    if sample.lengths or sample.svg_cover:
        cover = raster(60, 60, lambda x, y: MATTE if y < 10 else stripes(x+15, y-10))
        right = raster(60, 60, lambda x, y: stripes(x+45, y))
        contain = raster(150, 60, lambda x, y: stripes(x-28, y+1) if 28 <= x < 148 and y < 59 else MATTE)
        results = [boxes(frame, cover, 10), boxes(frame, right), boxes(frame, contain)]
        print(f'Length offsets and clipped image rectangles: {results}')
        if sample.baseline and sample.svg_cover:
            (x, y), = results[2]
            assert (x+45, y-120) not in results[0] and (x+45, y-60) not in results[1], results
            print('Reproduced: contain matched, but neither SVG cover matched at its box position')
        elif sample.baseline:
            assert not results[0] and not results[2], results
        else:
            assert all(results), results
            x, y = results[0][0]
            assert (x, y+60) in results[1] and (x-45, y+120) in results[2], results
            matte = raster(60, 60, lambda x, y: (255, 226, 42))
            assert (x, y+180) in boxes(frame, matte)
            print('PASS signed offsets, crop and matte, one image request and exact Back')
        return
    if sample.baseline:
        center = raster(60, 60, lambda x, y: stripes(x+30, y))
        assert len(boxes(frame, center)) >= 2
        print('Reproduced: both edge requests show the centered crop')
        return
    left = raster(60, 60, stripes)
    right = raster(60, 60, lambda x, y: stripes(x+60, y))
    horizontal = raster(150, 60, lambda x, y: MATTE if x < 30 else stripes(x-30, y))
    vertical = raster(60, 94, lambda x, y: MATTE if not 56 <= y < 86 else COLORS[x//15])
    results = [boxes(frame, im, 60 if im.height == 94 else 0) for im in (left, right, horizontal, vertical)]
    print(f'Controlled whole RGB rectangles: {results}')
    assert all(results), results
    assert [hit[0][1] for hit in results] == sorted(hit[0][1] for hit in results), results
    print('PASS positioned cover and contain, a single shared PNG GET, links and exact Back pixels')


if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('exe', type=Path)
    p.add_argument('--guest', action='store_true')
    p.add_argument('--baseline', action='store_true')
    sample = p.add_mutually_exclusive_group()
    sample.add_argument('--origin', action='store_true')
    sample.add_argument('--origin-svg', nargs='?', const='vertical', choices=('vertical', 'horizontal'))
    sample.add_argument('--svg-cover', action='store_true')
    sample.add_argument('--dense', action='store_true')
    sample.add_argument('--lengths', action='store_true')
    sample.add_argument('--calc', action='store_true')
    sample.add_argument('--calc-svg', action='store_true')
    sample.add_argument('--origin-contain', action='store_true')
    sample.add_argument('--origin-percent-range', action='store_true')
    sample.add_argument('--origin-svg-range', action='store_true')
    sample.add_argument('--origin-none', action='store_true')
    sample.add_argument('--origin-fill', action='store_true')
    sample.add_argument('--origin-scale-down', action='store_true')
    sample.add_argument('--origin-none-svg', nargs='?', const='natural', choices=('natural', 'ratio'))
    sample.add_argument('--natural', choices=('png', 'gif', 'svg'))
    sample.add_argument('--fill', choices=('png', 'gif', 'svg'))
    a = p.parse_args()
    public = (a.origin or a.origin_contain or a.origin_percent_range or a.origin_svg or
              a.origin_svg_range or a.origin_none or a.origin_scale_down or a.origin_none_svg or a.origin_fill)
    pages = {} if public else dict(PAGES)
    if a.dense or a.lengths or a.svg_cover:
        pages['/position'] = DENSE if a.dense else LENGTHS
    if a.calc or a.calc_svg:
        pages['/position'] = CALC
    if a.natural:
        pages['/position'] = NATURAL
    if a.fill:
        pages['/position'] = FILL
    if a.natural == 'gif' or a.fill == 'gif':
        buf = io.BytesIO()
        with Image.open(io.BytesIO(PNG)) as img:
            img.save(buf, format='GIF')
        pages['/shape.gif'] = (buf.getvalue(), 'image/gif')
        del pages['/shape.png']
        pages['/position'] = pages['/position'].replace(b'/shape.png', b'/shape.gif')
    if a.svg_cover or a.calc_svg or a.natural == 'svg' or a.fill == 'svg':
        # The red band lies outside the root viewport. A positioned cover
        # with exposed matte must not show it above the nominal image.
        aspect = ' preserveAspectRatio="none"' if a.fill else ''
        svg = [f'<svg xmlns="http://www.w3.org/2000/svg" width="120" height="60" viewBox="0 0 120 60"{aspect}>',
               '<rect y="-10" width="120" height="10" fill="#ff0000"/>']
        for y in range(2):
            for x in range(4):
                ink = '%02x%02x%02x' % stripes(x * 30, y * 30)
                svg.append(f'<rect x="{x * 30}" y="{y * 30}" width="30" height="30" fill="#{ink}"/>')
        svg.append('</svg>')
        pages = {'/shape.svg': (''.join(svg).encode('ascii'), 'image/svg+xml'),
                 '/position': pages['/position'].replace(b'/shape.png', b'/shape.svg'),
                 '/next': PAGES['/next']}
    commands = ORIGIN if public else SCRIPT
    if a.origin_svg:
        commands = commands.replace('cover-png', 'cover-svg')
        if a.origin_svg == 'horizontal':
            commands = commands.replace('svg-002i.html', 'svg-001i.html')
    if a.origin_contain:
        commands = commands.replace('cover-png', 'contain-png')
    if a.origin_percent_range:
        commands = commands.replace('object-fit-cover-png-002i', 'object-position-png-001i')
    if a.origin_svg_range:
        commands = commands.replace('object-fit-cover-png-002i', 'object-position-svg-002i')
    if a.origin_none or a.origin_scale_down or a.origin_none_svg:
        mode = 'scale-down' if a.origin_scale_down else 'none'
        ext = 'svg' if a.origin_none_svg else 'png'
        case = '003' if a.origin_none_svg == 'ratio' else '001'
        commands = commands.replace('cover-png-002i', f'{mode}-{ext}-{case}i')
    if a.origin_fill:
        commands = commands.replace('cover-png-002i', 'fill-png-001i')
    execute(a.exe, a.guest, pages, commands, dict.fromkeys(pages, 1),
            lambda log, result: check(log, result, a),
            'object-position')
