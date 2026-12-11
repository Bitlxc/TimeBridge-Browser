"""Check two independently long Flex lanes, with and without visual reordering."""
import argparse
from io import BytesIO
from pathlib import Path
import re

from PIL import Image, ImageChops

from table_row_boundaries_autodebug import execute


COLORS = {'main-early': (17, 173, 131), 'rail-early': (214, 73, 32),
          'main-late': (34, 93, 231), 'rail-late': (173, 52, 211)}


def picture(case, name):
    return f'<img width="24" height="24" src="/{case}-{name}.png" alt="">'


def page(reverse, pictures=False, length=180):
    case = 'reverse' if reverse else 'plain'
    order = '.main{order:1}.rail{order:-1}' if reverse else ''
    main = '<h2>Main lane</h2><p>Pick this sentence for selection</p>'
    main_notes = [f'<p>Main note {i:03d}. More words for wrapping within the reading lane.</p>' for i in range(length)]
    if pictures:
        main_notes.insert(3, picture(case, 'main-early'))
        main_notes.extend(('<p>Main picture below the fold</p>', picture(case, 'main-late')))
    main += ''.join(main_notes)
    rail = '<h2>Contents lane</h2><p><a href=/target>Open linked notes</a></p>'
    rail_notes = [f'<p>Side note {i:03d}. Short rail entry.</p>' for i in range(length)]
    if pictures:
        rail_notes.insert(3, picture(case, 'rail-early'))
        rail_notes.extend(('<p>Rail picture below the fold</p>', picture(case, 'rail-late')))
    rail += ''.join(rail_notes)
    return (f'<!doctype html><style>.columns{{display:flex;gap:12px}}'
            f'.main{{flex:1;min-width:0}}.rail{{width:220px;flex-shrink:0}}'
            f'.rail p{{font-size:16px;margin-bottom:3px}}{order}</style>'
            f'<div class=columns><div class=main>{main}</div><div class=rail>{rail}</div></div>'
            f'<p>Below both columns</p>').encode('ascii')


def script(case, pictures=False):
    main_x = 1 if case == 'plain' else 233
    commands = f'''OPEN {{base}}/{case}
WAIT FIRST_PAINT 15000
ASSERT_VISIBLE "Main lane"
ASSERT_VISIBLE "Contents lane"
WAIT COMPLETE 15000
ASSERT_VISIBLE "Open linked notes"
SHOT {case}_before
CLICK_TEXT "Open linked notes"
WAIT COMPLETE 10000
ASSERT_VISIBLE "Linked notes reached"
BACK
WAIT COMPLETE 10000
ASSERT_VISIBLE "Main lane"
ASSERT_VISIBLE "Contents lane"
SHOT {case}_back
DRAG_READER {main_x + 6} 3 {main_x + 310} 90
ASSERT_SELECTED "Pick this sentence for selection"
JUMP "Below both columns"
ASSERT_VISIBLE "Below both columns"
'''

    if pictures:
        lane = 'Main' if case == 'plain' else 'Rail'
        commands += f'''JUMP "{lane} picture below the fold"
ASSERT_VISIBLE "{lane} picture below the fold"
SHOT {case}_late
'''
    return commands


def color_pixels(frame, name):
    return [i % frame.width for i, pixel in enumerate(frame.getdata()) if pixel == COLORS[name]]


def assess(log, result, pictures, reuse):
    probes = [(name, int(x), int(y)) for name, x, y in re.findall(
        r'layout-probe (Main lane|Contents lane) rows=\d+ pending=\d+ top=0 line=\d+ x=(\d+) y=(\d+) visible=1', log
    )]
    assert len(probes) == 8, probes
    assert probes[0][1] < probes[1][1] and probes[4][1] > probes[5][1], probes
    assert probes[0][2] == probes[1][2] and probes[4][2] == probes[5][2], probes
    assert log.count('flow-lane-preview ') >= 2, log
    assert log.count('flow-lane-verify match=1 ') == log.count('flow-lane-preview '), log
    assert 'flow-lane-verify match=0 ' not in log, log
    if reuse:
        reused = [(int(total), int(left), int(right)) for total, left, right in
                  re.findall(r'flow-lane-reuse rows=(\d+) left=(\d+) right=(\d+)', log)]
        assert len(reused) == log.count('flow-lane-preview '), log
        assert all(total == left + right and left > 0 and right > 0 for total, left, right in reused), reused
    for case in ('plain', 'reverse'):
        def frame(label):
            path, = result.glob(f'*-{case}_{label}.bmp')
            with Image.open(path) as image:
                return image.convert('RGB').crop((0, 90, 1024, 736))
        first = frame('before')
        assert ImageChops.difference(first, frame('back')).getbbox() is None, case
        if pictures:
            main = color_pixels(first, 'main-early')
            rail = color_pixels(first, 'rail-early')
            assert len(main) == len(rail) == 24 * 24, (case, len(main), len(rail))
            assert (min(main) < min(rail)) == (case == 'plain'), case
            lane = 'main' if case == 'plain' else 'rail'
            assert len(color_pixels(frame('late'), f'{lane}-late')) == 24 * 24, (case, lane)
    print('PASS long lanes, geometry before and after continuation, both physical orders, footer and Back pixels')


def test_interaction(exe, guest):
    article = page(False, length=240)
    article = article.replace(b'<p>Below both columns', b'<p id="tail">Below both columns')
    article = article.replace(b'<p>Pick this sentence for selection</p>',
                              b'<p><a href="#tail">Jump to both columns end</a></p>')
    commands = """TBDEBUG 1
ON_FAILURE_SHOT unavailable
OPEN {base}/scroll
WAIT FIRST_PAINT 15000
SCROLL 2
MARK_VIEW "Main note 005."
WAIT COMPLETE 15000
ASSERT_VIEW "Main note 005."
OPEN {base}/active
WAIT FIRST_PAINT 15000
CLICK_PENDING "Jump to both columns end"
WAIT COMPLETE 15000
ASSERT_VISIBLE "Below both columns"
BACK
WAIT COMPLETE 15000
ASSERT_VISIBLE "Jump to both columns end"
OPEN {base}/cancel
WAIT FIRST_PAINT 15000
CLICK_PENDING "Open linked notes"
WAIT COMPLETE 10000
ASSERT_VISIBLE "Linked notes reached"
ASSERT_ABSENT "Below both columns"
EXIT
"""
    pages = {'/scroll': article, '/active': article, '/cancel': article,
             '/target': b'<h1>Linked notes reached</h1>'}

    def check(log, _result):
        assert 'flow-lane-yield ' in log and 'flow-lane-verify match=1 ' in log, log
        assert 'flow-lane-verify match=0 ' not in log, log
        assert log.count('flow-lane-preview ') > log.count('flow-lane-verify match=1 '), log
        print('PASS two-lane scrolling, pending anchor, Back and cancellation', flush=True)

    execute(exe, guest, pages, commands, dict.fromkeys(pages, 1), check, 'lane-slices-interaction')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('exe', type=Path)
    parser.add_argument('--guest', action='store_true')
    parser.add_argument('--pictures', action='store_true')
    parser.add_argument('--reuse', action='store_true')
    parser.add_argument('--interaction', action='store_true')
    args = parser.parse_args()
    if args.interaction:
        test_interaction(args.exe, args.guest)
        raise SystemExit(0)
    pages = {'/plain': page(False, args.pictures), '/reverse': page(True, args.pictures),
             '/target': b'<h1>Linked notes reached</h1>'}
    if args.pictures:
        for name, color in COLORS.items():
            with BytesIO() as output:
                Image.new('RGB', (24, 24), color).save(output, 'PNG')
                for case in ('plain', 'reverse'):
                    pages[f'/{case}-{name}.png'] = (output.getvalue(), 'image/png')
    commands = ('TBDEBUG 1\nON_FAILURE_SHOT unavailable\n' + script('plain', args.pictures) +
                script('reverse', args.pictures) + 'EXIT\n')
    expect = dict.fromkeys(pages, 1)
    expect['/target'] = 2
    execute(args.exe, args.guest, pages, commands, expect,
            lambda log, result: assess(log, result, args.pictures, args.reuse), 'lane-first-paint')
