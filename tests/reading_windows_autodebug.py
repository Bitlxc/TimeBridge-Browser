"""Check bounded long-form reading across three windows and Back."""
import argparse
import re
from pathlib import Path

from PIL import Image, ImageChops

from table_row_boundaries_autodebug import execute


NOTICE = '[Scroll down to continue]'


def run(exe, guest, input_kind=None, painted=False):
    words = 'The paragraph stays whole across this boundary. ' * 2
    text = ''.join(f'<p>Paragraph {i:03d}. {words}</p>' for i in range(560))
    if painted:
        text = '<body><main><article>' + text + '</article></main></body>'
    else:
        text = '<main>' + text + '</main>'
    source = ('<!doctype html><link rel=stylesheet href=/paper.css>' + text).encode('ascii')
    commands = f"""TBDEBUG 1
ON_FAILURE_SHOT failure
OPEN {{base}}/chapter
WAIT FIRST_PAINT 15000
ASSERT_VISIBLE "Paragraph 000."
WAIT COMPLETE 15000
SCROLL 65535
ASSERT_VISIBLE "{NOTICE}"
SHOT first_end
SCROLL 3
WAIT FIRST_PAINT 15000
ASSERT_ABSENT "Paragraph 000."
WAIT COMPLETE 15000
JUMP "Paragraph 280."
ASSERT_VISIBLE "Paragraph 280."
SCROLL 65535
ASSERT_VISIBLE "{NOTICE}"
SHOT second_end
SCROLL 3
WAIT FIRST_PAINT 15000
ASSERT_ABSENT "Paragraph 280."
WAIT COMPLETE 15000
JUMP "Paragraph 559."
ASSERT_VISIBLE "Paragraph 559."
BACK
WAIT COMPLETE 15000
ASSERT_VISIBLE "{NOTICE}"
SHOT second_back
BACK
WAIT COMPLETE 15000
ASSERT_VISIBLE "{NOTICE}"
SHOT first_back
EXIT
"""
    if input_kind:
        action = f'READER_INPUT {input_kind}'
        commands = commands.replace('SCROLL 3', action)
        focus = 'CLICK_READER 46 20'
        moves = f'{action}\n{focus}' if input_kind == 'PAGE_DOWN' else f'{focus}\n{action}'
        commands = commands.replace('WAIT COMPLETE 15000\nSCROLL 65535',
                                    f'WAIT COMPLETE 15000\n{moves}\nSCROLL 65535', 1)
        if input_kind == 'PAGE_DOWN':
            commands = commands.replace('SHOT first_end', 'SHOT first_end\nREADER_INPUT PAGE_DOWN_REPEAT')
            commands = commands.replace('READER_INPUT PAGE_DOWN\nWAIT FIRST_PAINT',
                                        'READER_INPUT PAGE_DOWN\nREADER_INPUT PAGE_DOWN_REPEAT\nWAIT FIRST_PAINT', 1)

    css = b'main{padding-left:47px}p{font-size:17px}'
    if painted:
        css += (b'body{display:flex;flex-direction:column;row-gap:0;background:#eddecd}'
                b'main{background:#e8edf4}article{width:520px;background:#cde8de}')
        commands = commands.replace('ASSERT_VISIBLE "Paragraph 280."\nSCROLL',
                                    'ASSERT_VISIBLE "Paragraph 280."\nSHOT painted_middle\nSCROLL')
    pages = {'/chapter': source, '/paper.css': (css, 'text/css')}

    def assess(log, result):
        if input_kind:
            inputs = re.findall(r'reader-input (\S+) target=(\w+) loading=(\d+)', log)
            triggers = [target for kind, target, _ in inputs if kind == input_kind]
            first_target = 'shell' if input_kind == 'PAGE_DOWN' else 'child'
            assert triggers == [first_target, 'child', 'shell'], inputs
            positions = [int(pos) for pos in re.findall(r'reader-scroll top=(\d+)', log)]
            tail = re.search(r'layout-probe \[Scroll down to continue\].*? top=(\d+)', log)
            assert tail and positions and 0 < positions[0] < int(tail[1]), positions
            if input_kind == 'PAGE_DOWN':
                assert len(positions) == 5 and positions[1] == positions[2] == int(tail[1]), positions
        def frame(label):
            path, = result.glob(f'*-{label}.bmp')
            with Image.open(path) as image:
                return image.convert('RGB').crop((0, 90, 1010, 736))
        for name in ('first', 'second'):
            assert ImageChops.difference(frame(f'{name}_end'), frame(f'{name}_back')).getbbox() is None, name
        if painted:
            for label in ('first_end', 'painted_middle'):
                pixels = set(frame(label).getdata())
                assert (205, 232, 222) in pixels and (232, 237, 244) in pixels, label
        print('PASS three windows with one HTML/CSS fetch and pixel-exact Back')

    execute(exe, guest, pages, commands, dict.fromkeys(pages, 1), assess, 'reading-windows')


def run_changed(exe, guest):
    from table_row_boundaries_autodebug import Origin

    def document(opening):
        words = 'The paragraph stays whole across this boundary. ' * 2
        paragraphs = ''.join(f'<p>Paragraph {i:03d}. {words}</p>' for i in range(560))
        return (f'<!doctype html><h1>{opening}</h1>' + paragraphs).encode('ascii')

    revised = document('Revised document opening')

    class VersionedOrigin(Origin):
        def do_GET(self):
            if self.path == '/chapter' and self.server.hits[self.path]:
                self.server.pages[self.path] = revised
            super().do_GET()

    commands = f"""TBDEBUG 1
ON_FAILURE_SHOT failure
OPEN {{base}}/chapter
WAIT COMPLETE 15000
ASSERT_VISIBLE "Original document opening"
SCROLL 65535
ASSERT_VISIBLE "{NOTICE}"
SCROLL 3
WAIT COMPLETE 15000
JUMP "Paragraph 280."
ASSERT_VISIBLE "Paragraph 280."
OPEN {{base}}/park-one
WAIT COMPLETE 15000
OPEN {{base}}/park-two
WAIT COMPLETE 15000
BACK
WAIT COMPLETE 15000
ASSERT_VISIBLE "First intervening document"
BACK
WAIT FIRST_PAINT 15000
ASSERT_VISIBLE "Revised document opening"
ASSERT_ABSENT "Original document opening"
WAIT COMPLETE 15000
SHOT revision_first
SCROLL 65535
ASSERT_VISIBLE "{NOTICE}"
SCROLL 3
WAIT COMPLETE 15000
JUMP "Paragraph 280."
ASSERT_VISIBLE "Paragraph 280."
BACK
WAIT COMPLETE 15000
ASSERT_VISIBLE "{NOTICE}"
SHOT revision_back
EXIT
"""
    pages = {'/chapter': document('Original document opening'),
             '/park-one': b'<h1>First intervening document</h1>',
             '/park-two': b'<h1>Second intervening document</h1>'}
    expect = {'/chapter': 2, '/park-one': 1, '/park-two': 1}
    execute(exe, guest, pages, commands, expect,
            lambda _log, _result: print('PASS stale range reset and new revision continuation'),
            'reading-windows-changed', origin=VersionedOrigin)


def run_origin(exe, guest):
    commands = f"""TBDEBUG 1
ON_FAILURE_SHOT failure
OPEN https://www.gutenberg.org/files/1952/1952-h/1952-h.htm
WAIT COMPLETE 45000
ASSERT_VISIBLE "The Yellow Wallpaper"
SCROLL 65535
ASSERT_VISIBLE "{NOTICE}"
SHOT before
SCROLL 3
WAIT FIRST_PAINT 15000
ASSERT_ABSENT "The Yellow Wallpaper"
WAIT COMPLETE 15000
JUMP "creep over him every time!"
ASSERT_VISIBLE "creep over him every time!"
SHOT ending
BACK
WAIT COMPLETE 15000
ASSERT_VISIBLE "{NOTICE}"
SHOT back
EXIT
"""

    def assess(_log, result):
        paths = [next(result.glob(f'*-{label}.bmp')) for label in ('before', 'back')]
        with Image.open(paths[0]) as a, Image.open(paths[1]) as b:
            crop = (0, 90, 1010, 736)
            assert ImageChops.difference(a.convert('RGB').crop(crop), b.convert('RGB').crop(crop)).getbbox() is None
        print('PASS Project Gutenberg original page, continuation to the final paragraph, and exact Back')

    execute(exe, guest, {}, commands, {}, assess, 'reading-windows-gutenberg')


def run_go(exe, guest):
    commands = f"""TBDEBUG 1
ON_FAILURE_SHOT failure
OPEN https://pkg.go.dev/strings
WAIT FIRST_PAINT 45000
LOG origin-first
WAIT COMPLETE 25000
SHOT origin_first
JUMP "fmt.Println(s == clone)"
ASSERT_VISIBLE "fmt.Println(s == clone)"
SCROLL 65535
ASSERT_VISIBLE "{NOTICE}"
SHOT first_end
SCROLL 3
WAIT FIRST_PAINT 25000
LOG continuation-first
ASSERT_TEXT "SplitAfter slices s"
ASSERT_ABSENT "fmt.Println(s == clone)"
WAIT COMPLETE 25000
JUMP "TrimSpace returns a slice"
ASSERT_VISIBLE "TrimSpace returns a slice"
SHOT later_text
SCROLL 65535
SHOT footer_image
BACK
WAIT COMPLETE 25000
ASSERT_VISIBLE "{NOTICE}"
SHOT first_back
EXIT
"""

    def assess(log, result):
        assert log.count('resource NAV fetch ') == 1, log
        assert len(re.findall(r'resource CSS (?:frontend|unit|main)\.min\.css: OK', log)) == 3, log
        assert 'resource IMG pilot-bust-1431x901.svg: decoded (13260 bytes)' in log, log
        images = []
        for label in ('first_end', 'first_back'):
            shot, = result.glob(f'*-{label}.bmp')
            with Image.open(shot) as image:
                images.append(image.convert('RGB').crop((0, 90, 1010, 736)))
        assert ImageChops.difference(*images).getbbox() is None
        footer, = result.glob('*-footer_image.bmp')
        with Image.open(footer) as image:
            pixels = image.convert('RGB').crop((470, 420, 553, 472))
            assert sum(1 for r, g, b in pixels.getdata() if max(r, g, b) < 200) > 500
        print('PASS Go Packages original, one HTML fetch, later section and pixel-exact Back')
        print('PASS Go Gopher SVG decoded and painted in the scrolled footer')

    execute(exe, guest, {}, commands, {}, assess, 'reading-windows-go', timeout=150)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('exe', type=Path)
    parser.add_argument('--guest', action='store_true')
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument('--changed', action='store_true')
    mode.add_argument('--origin', action='store_true')
    mode.add_argument('--painted', action='store_true')
    mode.add_argument('--go', action='store_true')
    mode.add_argument('--input', choices=['PAGE_DOWN', 'WHEEL_DOWN'])
    args = parser.parse_args()
    case = run_changed if args.changed else run_origin if args.origin else run
    if args.input:
        run(args.exe, args.guest, args.input)
    elif args.painted:
        run(args.exe, args.guest, painted=True)
    elif args.go:
        run_go(args.exe, args.guest)
    else:
        case(args.exe, args.guest)
