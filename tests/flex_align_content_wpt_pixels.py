"""Compare CSS line spacing against WPT reference geometry."""

import argparse
from pathlib import Path

from PIL import Image, ImageChops
from flex_wrap_wpt_pixels import read


BODY = (24, 104, 992, 710)
COLORS = ((255, 0, 0), (127, 255, 0), (0, 255, 255), (65, 105, 225))


def bounds(frame, rgb):
    diff = ImageChops.difference(frame, Image.new('RGB', frame.size, rgb))
    r, g, b = diff.split()
    mask = ImageChops.lighter(ImageChops.lighter(r, g), b)
    box = mask.point(lambda value: 0 if value else 255).getbbox()
    assert box, f'Missing color {rgb}'
    return box


if __name__ == '__main__':
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('result', type=Path)
    sample = cli.add_mutually_exclusive_group()
    sample.add_argument('--around', action='store_true', help='check the space-around sample')
    sample.add_argument('--center', action='store_true', help='check the center sample')
    cli.add_argument('--baseline', action='store_true', help='expect the original natural-height stack')
    args = cli.parse_args()
    before, back = [read(args.result, label).crop(BODY) for label in ('initial', 'returned')]
    assert not ImageChops.difference(before, back).getbbox(), 'Back changed reader pixels'
    axis, first, middle, last = [bounds(before, rgb) for rgb in COLORS]
    x, y = first[:2]
    mode = 'baseline' if args.baseline else 'space-around' if args.around else 'center' if args.center else 'space-between'
    step, tile, edge = {'baseline': (29, 29, 0), 'space-around': (70, 50, 10),
                        'center': (50, 50, 25), 'space-between': (75, 50, 0)}[mode]
    assert axis == (x + (50 if args.baseline else 0), y - edge, x + 80, y + 2 * step + tile + edge), axis
    for i, tile_box in enumerate((first, middle, last)):
        assert tile_box == (x, y + i * step, x + 50, y + i * step + tile), tile_box
    print(f'PASS {mode}: axis={axis}, tiles={first,middle,last}, Back identical')
