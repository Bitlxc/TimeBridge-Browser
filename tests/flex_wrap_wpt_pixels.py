"""Compare the numbered square of the WPT 002 and 003 Win98 captures."""

import argparse
from pathlib import Path

from PIL import Image, ImageChops


def read(path, label):
    bmp, = path.glob(f'*-{label}.bmp')
    with Image.open(bmp) as frame:
        return frame.convert('RGB')


def square(frame):
    body = frame.crop((24, 104, 992, 710))
    green = Image.new('RGB', body.size, (0, 128, 0))
    diff = ImageChops.difference(body, green)
    detectable = ImageChops.lighter(ImageChops.lighter(*diff.split()[:2]), diff.getchannel('B'))
    mask = detectable.point(lambda value: 0 if value else 255)
    box = mask.getbbox()
    assert box and (box[2] - box[0], box[3] - box[1]) == (100, 100), box
    assert not any(pixel == (255, 0, 0) for pixel in body.getdata()), 'Remaining red backdrop'
    return body.crop(box)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('forward', type=Path, help='WPT 002 result directory')
    parser.add_argument('reverse', type=Path, help='WPT 003 result directory')
    args = parser.parse_args()
    initial = read(args.reverse, 'initial')
    assert not ImageChops.difference(square(initial), square(read(args.forward, 'initial'))).getbbox()
    box = (24, 104, 992, 710)
    assert not ImageChops.difference(initial.crop(box), read(args.reverse, 'returned').crop(box)).getbbox()
    print('PASS same 100x100 square and all four digits as WPT 002, no red, same content pixels after Back')
