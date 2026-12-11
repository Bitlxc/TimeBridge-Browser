"""Pixel-check hidden image/surface suppression and visible-child restoration."""
import argparse
from collections import Counter
from io import BytesIO
from pathlib import Path

from PIL import Image

from table_row_boundaries_autodebug import ROOT, execute

COMMANDS = '''TBDEBUG 1
ON_FAILURE_SHOT failure
OPEN {base}/
WAIT COMPLETE 30000
ASSERT_VISIBLE "Visibility fixture"
ASSERT_VISIBLE "Visible child"
ASSERT_VISIBLE "After image"
SHOT layers
EXIT
'''

PAGE = b'''<!doctype html><meta charset="UTF-8"><style>
.conceal{visibility:hidden;background:#ff0000;width:240px;padding:8px}
.restore{visibility:visible;background:#00ff00;width:180px;height:64px}
.hidden-image{visibility:hidden}
</style><h1>Visibility fixture</h1><div class="conceal"><div class="restore">Visible child</div>
<img class="hidden-image" src="/red.png" width="72" height="48" alt="Hidden image"></div><p>After image</p>'''


def assess(log, result):
    shot, = result.glob('*-layers.bmp')
    with Image.open(shot) as image:
        pixels = image.convert('RGB')
        red = sum(1 for pixel in pixels.getdata() if pixel == (255, 0, 0))
        green = sum(1 for pixel in pixels.getdata() if pixel == (0, 255, 0))
    assert red == 0, f'hidden background or image painted {red} red pixels'
    assert green > 1000, f'visibility:visible child surface missing ({green} green pixels)'
    assert 'flow-first bands=' in log, log
    match = __import__('re').search(r'layout-probe After image rows=\d+ pending=0 top=\d+ line=\d+ x=\d+ y=(\d+) visible=1', log)
    assert match and int(match.group(1)) >= 160, f'hidden image did not retain its layout height: {log}'
    print(f'PASS visibility layers: red={red}, restored green={green}')


def run(exe: Path, guest: bool):
    image = Image.new('RGB', (72, 48), (255, 0, 0))
    stream = BytesIO()
    image.save(stream, format='PNG')
    execute(exe, guest, {'/': PAGE, '/red.png': (stream.getvalue(), 'image/png')},
            COMMANDS, Counter({'/': 1, '/red.png': 1}), assess,
            'css-visibility-layers', timeout=90)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('exe', type=Path)
    parser.add_argument('--guest', action='store_true')
    args = parser.parse_args()
    run(args.exe, args.guest)
