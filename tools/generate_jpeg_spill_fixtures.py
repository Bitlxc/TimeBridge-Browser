"""Regenerate the synthetic coefficient-window JPEG fixtures with Pillow."""
from pathlib import Path

from PIL import Image


DIR = Path(__file__).resolve().parents[1] / 'tests' / 'fixtures'


def main():
    w, h = 325, 480  # 944,640 padded coefficient bytes, with three separate arrays.
    rgb = Image.frombytes('RGB', (w, h), bytes(v & 255 for y in range(h) for x in range(w)
        for v in (25 + x // 3 + 13 * (y // 13), 73 + y // 4 + 11 * (x // 17),
                  (x + y) // 4 + 19 * ((x + y) // 29))))
    for progressive in (False, True):
        kind = 'progressive' if progressive else 'baseline'
        rgb.save(DIR / f'jpeg-spill-{kind}.jpg', quality=85, subsampling=0,
                 progressive=progressive)
    for width in (1024, 1025):
        Image.new('L', (width, 512), color=125).save(
            DIR / f'jpeg-spill-gray-{width}.jpg', progressive=True)


if __name__ == '__main__':
    main()
