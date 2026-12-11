"""Compare bounded fit-content image grids with their stacked fallback."""
import argparse
from pathlib import Path
import re

from PIL import ImageChops
from flex_align_content_wpt_pixels import BODY, bounds
from flex_wrap_wpt_pixels import read
from png_adam7_reference import png
from table_row_boundaries_autodebug import execute


LARGE, SMALL = (209, 26, 86), (23, 137, 93)
STYLE = '''<!doctype html><meta charset=utf-8><style>
.grid {display:grid; grid-template-columns:fit-content(120px) 1fr;
       grid-template-rows:1fr auto; grid-template-areas:"photo copy" "photo foot";
       gap:12px; font-size:16px; line-height:24px}
.flip {grid-template-columns:1fr fit-content(100px);
       grid-template-areas:"copy photo" "foot photo"}
.photo {grid-area:photo} .copy {grid-area:copy} .foot {grid-area:foot}
img {max-width:100%}
</style>'''


def page(src, css='', width=0, footer='Footer text'):
    image = f'<div class=photo><img src="{src}" alt="Sample photo"></div>'
    body = ('<div class=copy><a href=/next>Continue reading</a></div>'
            f'<div class=foot>{footer}</div>')
    grid = f'<div class="grid {css}">{image}{body}</div>'
    if width:
        grid = f'<div style="width:{width}px">{grid}</div>'
    return (STYLE + grid).encode('ascii')


PAGES = {
    '/left': page('/large.png'),
    '/right': page('/small.png', 'flip'),
    '/narrow': page('/narrow.png', width=144),
    '/empty': page('/empty.png', 'flip', footer=''),
    '/next': b'<!doctype html><p>Reading destination</p>',
    '/large.png': (png(180, 180, 2, 8, lambda x, y: LARGE, False), 'image/png'),
    '/small.png': (png(24, 24, 2, 8, lambda x, y: SMALL, False), 'image/png'),
    '/narrow.png': (png(128, 64, 2, 8, lambda x, y: LARGE, False), 'image/png'),
    '/empty.png': (png(160, 160, 2, 8, lambda x, y: SMALL, False), 'image/png'),
}
SCRIPT = '''TBDEBUG 1
ON_FAILURE_SHOT unavailable
OPEN {base}/left
WAIT COMPLETE 15000
ASSERT_VISIBLE "Continue reading"
ASSERT_VISIBLE "Footer text"
SHOT left
CLICK_TEXT "Continue reading"
WAIT COMPLETE 15000
ASSERT_VISIBLE "Reading destination"
BACK
WAIT COMPLETE 15000
ASSERT_VISIBLE "Continue reading"
SHOT back
OPEN {base}/right
WAIT COMPLETE 15000
ASSERT_VISIBLE "Continue reading"
ASSERT_VISIBLE "Footer text"
SHOT right
OPEN {base}/narrow
WAIT COMPLETE 15000
ASSERT_VISIBLE "Continue reading"
ASSERT_VISIBLE "Footer text"
SHOT narrow
OPEN {base}/empty
WAIT COMPLETE 15000
ASSERT_VISIBLE "Continue reading"
SHOT empty
EXIT
'''


def assess(log, result):
    assert 'flow-fallback' not in log and 'native-fallback' not in log, log
    points = [tuple(map(int, row)) for row in re.findall(
        r'layout-probe (?:Continue reading|Footer text).* x=(\d+) y=(\d+) visible=1', log)]
    assert len(points) == 9, points
    left, foot, click, back, right, right_foot, narrow, narrow_foot, empty = points
    assert left == click == back == (right[0] + 132, 0), points
    # The last 24 px of the spanning image share the auto footer row.
    assert foot == (left[0], 96), points
    assert right[1] == 0 and right_foot == (right[0], 36), points
    assert narrow == (right[0], 64) and narrow_foot[1] > narrow[1], points
    assert empty == right, points
    frames = {label: read(result, label).crop(BODY) for label in ('left', 'back', 'right', 'narrow', 'empty')}
    assert not ImageChops.difference(frames['left'], frames['back']).getbbox()
    for label, color, size in [('left', LARGE, (120, 120)), ('right', SMALL, (24, 24)),
                               ('narrow', LARGE, (128, 64)), ('empty', SMALL, (100, 100))]:
        x, y, end_x, end_y = bounds(frames[label], color)
        assert (end_x - x, end_y - y) == size, (label, x, y, end_x, end_y)
    assert bounds(frames['right'], SMALL)[2] == bounds(frames['empty'], SMALL)[2]
    print('PASS image caps, mirrored 24 px intrinsic column, flexible first row, narrow fallback, empty footer and Back')


NESTED_STYLE = STYLE + '<style>.small{grid-template-columns:fit-content(60px) 1fr}' \
    '.blocked{grid-template-columns:fit-content(112px) 1fr}</style>'


def nested_page(inner_class, wrapped_width=0, peer="", peer_first=False):
    html = f"""<div class=grid>
    <a class=photo><img src=/parent.png alt="Parent image"></a>
    <div class=copy>Outer copy</div><div class=foot></div>
    {peer if peer_first else ''}<div class="grid {inner_class}">
      <a class=photo><img src=/child.png alt="Child image"></a>
      <div class=copy><a href=/next>Inner link</a></div><div class=foot></div>
    </div>{'' if peer_first else peer}</div><p>After both grids</p>"""
    if wrapped_width:
        html = f'<main style="width:{wrapped_width}px">{html}</main>'
    return (NESTED_STYLE + html).encode('ascii')


NESTED_PAGES = {
    '/nested': nested_page('small'),
    '/blocked': nested_page('blocked'),
    '/all-narrow': nested_page('blocked', 144),
    '/parent.png': PAGES['/large.png'],
    '/child.png': (png(160, 64, 2, 8, lambda x, y: SMALL, False), 'image/png'),
    '/next': PAGES['/next'],
}

NESTED_SCRIPT = """TBDEBUG 1
ON_FAILURE_SHOT unavailable
OPEN {base}/nested
WAIT COMPLETE 15000
ASSERT_VISIBLE "Outer copy"
ASSERT_VISIBLE "Inner link"
ASSERT_VISIBLE "After both grids"
SHOT nested
CLICK_TEXT "Inner link"
WAIT COMPLETE 10000
ASSERT_VISIBLE "Reading destination"
BACK
WAIT COMPLETE 10000
ASSERT_VISIBLE "Outer copy"
ASSERT_VISIBLE "Inner link"
SHOT nested-back
OPEN {base}/blocked
WAIT COMPLETE 15000
ASSERT_VISIBLE "Outer copy"
ASSERT_VISIBLE "Inner link"
SHOT blocked
OPEN {base}/all-narrow
WAIT COMPLETE 15000
ASSERT_VISIBLE "Outer copy"
ASSERT_VISIBLE "Inner link"
SHOT all-narrow
EXIT
"""


def assess_nested(log, result):
    assert 'flow-fallback' not in log and 'native-fallback' not in log, log
    coords = [tuple(map(int, row)) for row in re.findall(
        r'layout-probe (?:Outer copy|Inner link).* x=(\d+) y=(\d+) visible=1', log)]
    assert len(coords) == 9, coords
    outer, inner, click, back_outer, back_inner, blocked_outer, blocked_inner, narrow_outer, narrow_inner = coords
    assert (outer, inner) == (back_outer, back_inner) and click == inner, coords
    assert outer[0] - narrow_outer[0] >= 132 and outer[1] == 0, coords
    assert blocked_outer == outer and blocked_inner[0] < inner[0] and blocked_inner[1] > inner[1], coords
    assert narrow_outer[1] > outer[1] and narrow_inner[1] > narrow_outer[1], coords
    images = {key: read(result, key).crop(BODY) for key in ('nested', 'nested-back', 'blocked', 'all-narrow')}
    assert not ImageChops.difference(images['nested'], images['nested-back']).getbbox()
    for key, source, expected_width in [('nested', LARGE, 120), ('nested', SMALL, 60),
                                       ('blocked', LARGE, 120), ('blocked', SMALL, 120),
                                       ('all-narrow', LARGE, 144), ('all-narrow', SMALL, 144)]:
        x, y, end_x, end_y = bounds(images[key], source)
        assert end_x - x == expected_width, (key, source, x, y, end_x, end_y)
    outer_box, inner_box = (bounds(images['nested'], color) for color in (LARGE, SMALL))
    assert outer_box[0] == inner_box[0] and inner_box[1] - outer_box[3] == 12, (outer_box, inner_box)
    print(f'PASS nested Grid coordinates {coords}, fitted image pixels, local fallback and Back')


def extra_page(photo, flip=False, narrow=False, overflow=False):
    grid = (f'<div class="grid {"flip" if flip else ""}">'
            f'<div class=photo><img src="{photo}" alt="Sample photo"></div>'
            '<div class=copy>Original copy</div><div class=foot>Original footer</div>'
            '<div>Left item</div><div><a href=/next>Right item</a></div>'
            + ('<div>Out of rows</div>' if overflow else '') + '</div>')
    return (STYLE + (f'<main style="width:144px">{grid}</main>' if narrow else grid)).encode('ascii')


EXTRA_PAGES = {
    '/extra-left': extra_page('/large.png'),
    '/extra-right': extra_page('/small.png', flip=True),
    '/extra-narrow': extra_page('/large.png', narrow=True),
    '/extra-overflow': extra_page('/large.png', overflow=True),
    **{key: PAGES[key] for key in ('/large.png', '/small.png', '/next')},
}
EXTRA_PROBE = ('ASSERT_VISIBLE "Original copy"\nASSERT_VISIBLE "Original footer"\n'
               'ASSERT_VISIBLE "Left item"\nASSERT_VISIBLE "Right item"\n')
EXTRA_SCRIPT = ('TBDEBUG 1\nON_FAILURE_SHOT unavailable\n'
                'OPEN {base}/extra-left\nWAIT COMPLETE 15000\n' + EXTRA_PROBE + 'SHOT auto-left\n'
                'CLICK_TEXT "Right item"\nWAIT COMPLETE 10000\nASSERT_VISIBLE "Reading destination"\n'
                'BACK\nWAIT COMPLETE 15000\n' + EXTRA_PROBE + 'SHOT auto-back\n'
                'OPEN {base}/extra-right\nWAIT COMPLETE 15000\n' + EXTRA_PROBE + 'SHOT auto-right\n'
                'OPEN {base}/extra-narrow\nWAIT COMPLETE 15000\n' + EXTRA_PROBE + 'SHOT auto-narrow\n'
                'OPEN {base}/extra-overflow\nWAIT COMPLETE 15000\n' + EXTRA_PROBE
                + 'ASSERT_VISIBLE "Out of rows"\nEXIT\n')


def assess_extra(log, result, baseline):
    assert 'flow-fallback' not in log and 'native-fallback' not in log, log
    coords = [tuple(map(int, row)) for row in re.findall(
        r'layout-probe (?:Original copy|Original footer|Left item|Right item|Out of rows).* x=(\d+) y=(\d+) visible=1', log)]
    assert len(coords) == 22, coords
    left, click, back, right, narrow, overflow = coords[:4], coords[4], coords[5:9], coords[9:13], coords[13:17], coords[17:]
    assert left == back and click == left[-1], coords
    images = {key: read(result, f'auto-{key}').crop(BODY) for key in ('left', 'back', 'right', 'narrow')}
    assert not ImageChops.difference(images['left'], images['back']).getbbox()
    for points in (narrow, overflow, *((left, right) if baseline else ())):
        assert len({x for x, _ in points}) == 1 and all(a[1] < b[1] for a, b in zip(points, points[1:])), points
    if baseline:
        print(f'REPRODUCED two automatic items force stacking, coordinates {coords}')
        return
    lx, ly, lr, lb = bounds(images['left'], LARGE)
    rx, ry, rr, rb = bounds(images['right'], SMALL)
    assert (lr-lx, lb-ly, rr-rx, rb-ry) == (120, 120, 24, 24)
    assert left[0] == (left[2][0]+132, 0) and left[3] == (left[0][0], 132), left
    assert left[2][1] == left[3][1], left
    assert right[0] == (right[2][0], 0) and right[2][1] == right[3][1], right
    assert right[3][0] > right[2][0] and rx-lx == right[3][0]-left[2][0], (right, lx, rx)
    assert right[3][1] == 72, right
    print(f'PASS sparse two-column automatic items, mirrored fitted track, fallback and Back, coordinates {coords}')


PEER = ('<div><a href=/next>Peer link</a><br>First detail<br>Second detail<br>Third detail'
        '<br>Fourth detail<br>Fifth detail<br>Last detail</div>')
PEER_PAGES = {'/peer': nested_page('small', peer=PEER),
              '/narrow-peer': nested_page('blocked', peer=PEER),
              **{key: NESTED_PAGES[key] for key in ('/parent.png', '/child.png', '/next')}}
PEER_PROBE = ('ASSERT_VISIBLE "Outer copy"\nASSERT_VISIBLE "Inner link"\n'
              'ASSERT_VISIBLE "Peer link"\nASSERT_VISIBLE "Last detail"\nASSERT_VISIBLE "After both grids"\n')
PEER_SCRIPT = ('TBDEBUG 1\nON_FAILURE_SHOT unavailable\nOPEN {base}/peer\nWAIT COMPLETE 15000\n'
               + PEER_PROBE + 'SHOT peer\nCLICK_TEXT "Peer link"\nWAIT COMPLETE 15000\n'
               'ASSERT_VISIBLE "Reading destination"\nBACK\nWAIT COMPLETE 15000\n'
               + PEER_PROBE + 'SHOT peer-back\nOPEN {base}/narrow-peer\nWAIT COMPLETE 15000\n'
               + PEER_PROBE + 'SHOT peer-narrow\nEXIT\n')


def assess_peer(log, result, baseline):
    assert 'flow-fallback' not in log and 'native-fallback' not in log, log
    coords = [tuple(map(int, row)) for row in re.findall(
        r'layout-probe (?:Outer copy|Inner link|Peer link|Last detail|After both grids).* x=(\d+) y=(\d+) visible=1', log)]
    assert len(coords) == 16, coords
    outer, child, peer, last, after = coords[:5]
    assert coords[5] == peer and coords[6:11] == coords[:5], coords
    frame, back, narrow = (read(result, key).crop(BODY) for key in ('peer', 'peer-back', 'peer-narrow'))
    assert not ImageChops.difference(frame, back).getbbox()
    if baseline:
        assert outer[1] > 0 and child[1] < peer[1] and peer[0] == after[0], coords
        print(f'REPRODUCED nested Grid followed by peer loses the outer columns, coordinates {coords}')
        return
    assert outer[1] == 0 and child[1] == peer[1] == 132 and child[0] < peer[0] == outer[0], coords
    assert last[0] == peer[0] and after[1] > last[1], coords
    outer_box, child_box = (bounds(frame, rgb) for rgb in (LARGE, SMALL))
    assert outer_box[0] == child_box[0] and child_box[1] - outer_box[3] == 12
    assert outer_box[2] - outer_box[0] == 120 and child_box[2] - child_box[0] == 60
    n_outer, n_child, n_peer, n_last, n_after = coords[11:]
    assert n_outer == outer and n_child[1] > child[1] and n_peer == peer and n_child[0] < n_peer[0], coords
    assert n_after[1] > max(n_last[1], n_child[1]), coords
    assert bounds(narrow, LARGE)[2] - bounds(narrow, LARGE)[0] == 120
    print(f'PASS nested Grid and taller peer share the outer row, narrow fallback and Back, coordinates {coords}')


MIRROR_STYLE = NESTED_STYLE + '<style>.large-inner{grid-template-columns:fit-content(700px) 1fr}</style>'
MIRROR_PAGES = {'/mirror': nested_page('small', peer=PEER, peer_first=True),
                '/mirror-narrow': nested_page('large-inner', peer=PEER, peer_first=True).replace(
                    NESTED_STYLE.encode('ascii'), MIRROR_STYLE.encode('ascii'), 1),
                **{key: PEER_PAGES[key] for key in ('/narrow-peer', '/parent.png', '/child.png', '/next')}}
MIRROR_SCRIPT = ('TBDEBUG 1\nON_FAILURE_SHOT unavailable\nOPEN {base}/mirror\nWAIT COMPLETE 15000\n'
                 + PEER_PROBE + 'SHOT mirror\nCLICK_TEXT "Inner link"\nWAIT COMPLETE 15000\n'
                 'ASSERT_VISIBLE "Reading destination"\nBACK\nWAIT COMPLETE 15000\n'
                 + PEER_PROBE + 'SHOT mirror-back\nOPEN {base}/mirror-narrow\nWAIT COMPLETE 15000\n'
                 + PEER_PROBE + 'SHOT narrow-mirror-grid\nOPEN {base}/narrow-peer\nWAIT COMPLETE 15000\n'
                 + PEER_PROBE + 'SHOT narrow-original-grid\nEXIT\n')


def assess_mirror(log, result, baseline):
    assert 'flow-fallback' not in log and 'native-fallback' not in log, log
    coords = [tuple(map(int, row)) for row in re.findall(
        r'layout-probe (?:Outer copy|Inner link|Peer link|Last detail|After both grids).* x=(\d+) y=(\d+) visible=1', log)]
    assert len(coords) == 21, coords
    outer, child, peer, last, after = coords[:5]
    assert coords[5] == child and coords[6:11] == coords[:5], coords
    frame, back, narrow_right, narrow_left = (read(result, key).crop(BODY) for key in
        ('mirror', 'mirror-back', 'narrow-mirror-grid', 'narrow-original-grid'))
    assert not ImageChops.difference(frame, back).getbbox()
    if baseline:
        assert outer[1] > 0 and child[1] > last[1] and outer[0] == peer[0], coords
        assert coords[16][1] == 0 and coords[18][1] > coords[17][1], coords
        print(f'REPRODUCED reversed placement and narrow child both lose the shared row, coordinates {coords}')
        return
    assert outer[1] == 0 and child[1] == peer[1] == 132 and peer[0] < outer[0] < child[0], coords
    assert after[1] == last[1] + 24 and last[0] == peer[0], coords
    outer_box, child_box = (bounds(frame, rgb) for rgb in (LARGE, SMALL))
    assert child_box[0] - outer_box[0] == outer[0] - peer[0], (outer_box, child_box, coords)
    assert (outer_box[2] - outer_box[0], child_box[2] - child_box[0]) == (120, 60)
    for index, shot, reverse in ((11, narrow_right, True), (16, narrow_left, False)):
        no, nc, np, nl, na = coords[index:index+5]
        assert no == outer and np[1] == 132 and nc[1] > 132 and na[1] > max(nc[1], nl[1]), coords
        assert (np[0] < nc[0] if reverse else nc[0] < np[0]), coords
        parent, image = bounds(shot, LARGE), bounds(shot, SMALL)
        assert image[1] - parent[3] == 12 and image[2] - image[0] == (160 if reverse else 120), (parent, image)
    print(f'PASS source-order mirror, local stacking on both sides, images and Back, coordinates {coords}')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('exe', type=Path)
    parser.add_argument('--guest', action='store_true')
    parser.add_argument('--nested', action='store_true')
    parser.add_argument('--extra', action='store_true')
    parser.add_argument('--nested-peer', action='store_true')
    parser.add_argument('--mirror-peer', action='store_true')
    parser.add_argument('--baseline', action='store_true', help='Expect extra items to stack on the old build')
    args = parser.parse_args()
    if args.mirror_peer:
        hits = dict.fromkeys(MIRROR_PAGES, 1)
        hits.update({'/parent.png': 3, '/child.png': 3})
        execute(args.exe, args.guest, MIRROR_PAGES, MIRROR_SCRIPT, hits,
                lambda log, result: assess_mirror(log, result, args.baseline), 'grid-media-peer-mirror-desktop')
        raise SystemExit(0)
    if args.nested_peer:
        hits = dict.fromkeys(PEER_PAGES, 1)
        hits.update({'/parent.png': 2, '/child.png': 2})
        execute(args.exe, args.guest, PEER_PAGES, PEER_SCRIPT, hits,
                lambda log, result: assess_peer(log, result, args.baseline), 'grid-media-peer-desktop')
        raise SystemExit(0)
    if args.extra:
        hits = dict.fromkeys(EXTRA_PAGES, 1)
        hits['/large.png'] = 3
        execute(args.exe, args.guest, EXTRA_PAGES, EXTRA_SCRIPT, hits,
                lambda log, result: assess_extra(log, result, args.baseline), 'grid-media-extra-desktop')
        raise SystemExit(0)
    if args.nested:
        hits = dict.fromkeys(NESTED_PAGES, 1)
        hits.update({'/parent.png': 3, '/child.png': 3})
        execute(args.exe, args.guest, NESTED_PAGES, NESTED_SCRIPT, hits, assess_nested, 'grid-media-nested-desktop')
        raise SystemExit(0)
    execute(args.exe, args.guest, PAGES, SCRIPT, dict.fromkeys(PAGES, 1), assess, 'grid-media-desktop')
