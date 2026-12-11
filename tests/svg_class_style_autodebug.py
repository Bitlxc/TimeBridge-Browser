"""Replay a saved Go Packages icon and isolate its SVG styling inputs."""
import argparse
import re
from pathlib import Path

from PIL import Image, ImageChops

from table_row_boundaries_autodebug import execute


def icon_patches(frame):
    target = (0x45, 0x5A, 0x64)
    region = frame.crop((24, 90, 700, 680))
    columns = {}
    for y in range(region.height):
        for x in range(region.width):
            if region.getpixel((x, y)) == target:
                columns.setdefault(x, []).append(y)
    bands = []
    for x in sorted(columns):
        if not bands or x > bands[-1][-1] + 1:
            bands.append([])
        bands[-1].append(x)
    patches = []
    for band in bands:
        y = min(min(columns[x]) for x in band)
        bottom = max(max(columns[x]) for x in band)
        assert (band[-1] - band[0] + 1, bottom - y + 1) == (18, 18), (y, bottom, band)
        x = band[0]
        patches.append(region.crop((x - 3, y - 3, x + 21, y + 21)))
    return patches


def run(exe, guest, source, baseline):
    raw = source.read_bytes()
    start = raw.index(b'<style')
    end = raw.index(b'</style>', start) + len(b'</style>')
    inline = (raw[:start] + raw[end:]).replace(b'class="st0"', b'fill="none"').replace(
        b'class="st1"', b'fill="#455A64"')
    old = b'style="enable-background:new 0 0 24 24;"'
    new = b'enable-background="new 0 0 24 24"'
    assert raw.count(old) == 1 and inline != raw and b'class="st' not in inline
    cases = {'original': raw, 'inline': inline, 'attribute': raw.replace(old, new),
             'both': inline.replace(old, new)}
    pages = {f'/{key}.svg': (svg, 'image/svg+xml') for key, svg in cases.items()}
    pages['/icons'] = b'<h1>External link icon replay</h1>' + b''.join(
        f'<img src="/{key}.svg" width="24" height="24" alt="{key} icon missing">'.encode('ascii')
        for key in cases) + b'<p><a href="/target">Icon destination</a></p>'
    pages['/target'] = b'<h1>After the icons</h1>'
    script = '''TBDEBUG 1
ON_FAILURE_SHOT failure
OPEN {base}/icons
WAIT COMPLETE 12000
LOG class-icon-replay
SHOT reference
CLICK_TEXT "Icon destination"
WAIT COMPLETE 12000
ASSERT_VISIBLE "After the icons"
BACK
WAIT COMPLETE 12000
ASSERT_VISIBLE "External link icon replay"
SHOT returned
EXIT
'''

    def assess(log, result):
        for key, svg in cases.items():
            expected = 'decode failed' if baseline and key != 'both' else 'decoded'
            assert f'IMG {key}.svg: {expected} ({len(svg)} bytes)' in log, key
        frames = []
        for label in ('reference', 'returned'):
            path, = result.glob(f'*-{label}.bmp')
            with Image.open(path) as image:
                frames.append(image.convert('RGB'))
        patches = icon_patches(frames[0])
        assert len(patches) == (1 if baseline else 4), len(patches)
        assert all(not ImageChops.difference(patches[-1], p).getbbox() for p in patches)
        assert not ImageChops.difference(*(im.crop((24, 90, 700, 680)) for im in frames)).getbbox()
        print(f'PASS {len(patches)} matching 24x24 icon areas and Back pixels')
        print('PASS SVG class styling replay' if not baseline else
              'PASS baseline: stylesheet with classes and inline enable-background are two blockers')

    execute(exe, guest, pages, script, dict.fromkeys(pages, 1), assess, 'svg-class-replay')


def asset_test(exe, guest, sample, replay=None):
    if sample == 'go':
        url = 'https://pkg.go.dev/static/shared/icon/launch_gm_grey_24dp.svg'
        target, ink, size = (0x45, 0x5A, 0x64), 121, 618
    else:
        url = ('https://upload.wikimedia.org/wikipedia/commons/6/6a/'
               'Intel_logo_%282020%2C_dark_blue%29.svg')
        target, ink, size = (0x00, 0x68, 0xB5), 27 * 27, 2841
    if replay is not None:
        url = '/sample.svg'
    pages = {'/origin': (f'<h1>SVG assets</h1><p><a href="{url}">Open SVG asset</a></p>').encode('ascii')}
    if replay is not None:
        pages[url] = (replay.read_bytes(), 'image/svg+xml')
    script = '''TBDEBUG 1
ON_FAILURE_SHOT failure
OPEN {base}/origin
WAIT COMPLETE 12000
SHOT links
CLICK_TEXT "Open SVG asset"
WAIT FIRST_PAINT 25000
LOG svg-first
WAIT COMPLETE 35000
LOG svg-complete
SHOT image
BACK
WAIT COMPLETE 12000
ASSERT_VISIBLE "SVG assets"
SHOT returned
EXIT
'''

    def assess(log, result):
        assert len(re.findall(rf'NAV received elapsed=\d+ ms bytes={size} total={size}', log)) == 1, log
        frames = {}
        for label in ('links', 'image', 'returned'):
            path, = result.glob(f'*-{label}.bmp')
            with Image.open(path) as image:
                frames[label] = image.convert('RGB').crop((0, 90, 998, 725))
        colors = {color: n for n, color in frames['image'].getcolors(650000)}
        assert colors.get(target, 0) == ink, colors.get(target, 0)
        assert not ImageChops.difference(frames['links'], frames['returned']).getbbox()
        print(f'PASS {sample} SVG, one image document response, Back pixels, solid ink={colors[target]}')

    execute(exe, guest, pages, script, dict.fromkeys(pages, 1), assess, 'svg-class-asset', timeout=100)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('exe', type=Path)
    parser.add_argument('source', type=Path, nargs='?')
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument('--public', choices=('go', 'intel'))
    mode.add_argument('--intel-replay', type=Path)
    parser.add_argument('--guest', action='store_true')
    parser.add_argument('--baseline', action='store_true')
    args = parser.parse_args()
    if args.public:
        asset_test(args.exe, args.guest, args.public)
    elif args.intel_replay:
        asset_test(args.exe, args.guest, 'intel', args.intel_replay)
    else:
        if args.source is None:
            parser.error('source is required for local replay')
        run(args.exe, args.guest, args.source, args.baseline)
