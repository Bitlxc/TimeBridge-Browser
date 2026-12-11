"""Check the two solid Grid tracks and their separation in Win98 WPT captures."""

import argparse
from pathlib import Path

from PIL import ImageChops
from flex_align_content_wpt_pixels import BODY
from flex_wrap_wpt_pixels import read


def green_runs(frame):
    pixels = frame.load()
    runs = []
    for y in range(frame.height):
        xs = [x for x in range(frame.width) if pixels[x, y] == (0, 128, 0)]
        if not xs:
            continue
        assert xs == list(range(xs[0], xs[-1]+1)), (y, xs)
        left, right = xs[0], xs[-1]+1
        if runs and (runs[-1][0], runs[-1][2], runs[-1][3]) == (left, right, y):
            runs[-1] = (left, runs[-1][1], right, y+1)
        else:
            runs.append((left, y, right, y+1))
    return runs


if __name__ == '__main__':
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('result', type=Path)
    cli.add_argument('--baseline', action='store_true', help='record a known failing layout')
    args = cli.parse_args()
    initial, returned = (read(args.result, label).crop(BODY) for label in ('initial', 'returned'))
    assert not ImageChops.difference(initial, returned).getbbox(), 'Back changed reader pixels'
    runs = green_runs(initial)
    expected = False
    if len(runs) == 2:
        left, top, right, bottom = runs[0]
        expected = (right-left, bottom-top) == (50, 25) and runs[1] == (left, top+75, right, top+100)
    assert expected != args.baseline, runs
    print(f'{"BASELINE" if args.baseline else "PASS"} Grid space-between green rectangles: {runs}; Back identical')
