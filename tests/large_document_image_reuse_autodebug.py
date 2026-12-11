"""Exercise image loading and range reuse when HTML exceeds the inline page buffer."""
from __future__ import annotations

import argparse
from io import BytesIO
from pathlib import Path
import re

from PIL import Image, ImageChops

from reading_windows_autodebug import execute


NOTICE = '[Scroll down to continue]'


def run(exe: Path, guest: bool) -> None:
    words = 'The paragraph stays whole across this boundary. ' * 2
    paragraphs = ''.join(f'<p>Paragraph {i:03d}. {words}</p>' for i in range(560))
    padding = '<!--' + ('x' * (300 * 1024)) + '-->'
    html = ('<!doctype html><meta charset="utf-8"><h1>Large HTML range test</h1>'
            '<img width="48" height="48" src="/pixel.png" alt="Range image">'
            '<main>' + paragraphs + '</main>' + padding).encode('ascii')
    assert len(html) > 256 * 1024

    image_bytes = BytesIO()
    Image.new('RGB', (16, 16), (17, 203, 151)).save(image_bytes, format='PNG')
    commands = f'''TBDEBUG 1
ON_FAILURE_SHOT failure
OPEN {{base}}/large
WAIT FIRST_PAINT 20000
ASSERT_VISIBLE "Paragraph 000."
SHOT first_image
WAIT COMPLETE 30000
SCROLL 65535
ASSERT_VISIBLE "{NOTICE}"
SHOT first_end
SCROLL 3
WAIT FIRST_PAINT 20000
ASSERT_ABSENT "Paragraph 000."
JUMP "Paragraph 280."
ASSERT_VISIBLE "Paragraph 280."
SHOT second
SCROLL 65535
ASSERT_VISIBLE "{NOTICE}"
SHOT second_end
SCROLL 3
WAIT FIRST_PAINT 20000
ASSERT_ABSENT "Paragraph 280."
JUMP "Paragraph 559."
ASSERT_VISIBLE "Paragraph 559."
BACK
WAIT COMPLETE 20000
ASSERT_VISIBLE "{NOTICE}"
SHOT second_back
BACK
WAIT COMPLETE 20000
ASSERT_VISIBLE "{NOTICE}"
SHOT first_back
EXIT
'''

    def assess(log: str, result: Path) -> None:
        assert 'Paragraph 559.' in log and NOTICE in log, log

        def frame(label: str):
            path, = result.glob(f'*-{label}.bmp')
            with Image.open(path) as image:
                return image.convert('RGB').crop((0, 90, 1010, 736))

        image = frame('first_image')
        assert sum(1 for pixel in image.getdata()
                   if abs(pixel[0] - 17) < 3 and abs(pixel[1] - 203) < 3 and abs(pixel[2] - 151) < 3) > 500
        for first, back in (('first_end', 'first_back'), ('second_end', 'second_back')):
            assert ImageChops.difference(frame(first), frame(back)).getbbox() is None, back
        print('PASS >256 KiB HTML, embedded image, range reuse, and pixel-exact Back')

    execute(exe, guest, {'/large': html, '/pixel.png': (image_bytes.getvalue(), 'image/png')}, commands,
            {'/large': 1, '/pixel.png': 2}, assess, 'large-document-image-reuse', timeout=120)
    run_capacity_limit(exe, guest)


def run_capacity_limit(exe: Path, guest: bool) -> None:
    image_payload_cap = 2 * 1024 * 1024
    prefix = (b'<!doctype html><h1>Full buffer boundary</h1>'
              b'<p>Readable after image budget is exhausted.</p>'
              b'<img width="48" height="48" src="/pixel.png" alt="Capacity fallback image">')
    comment_start, comment_end = b'<!--', b'-->'
    padding = image_payload_cap - len(prefix) - len(comment_start) - len(comment_end)
    html = prefix + comment_start + b'x' * padding + comment_end
    assert len(html) == image_payload_cap
    commands = '''TBDEBUG 1
ON_FAILURE_SHOT failure
OPEN {base}/full
WAIT FIRST_PAINT 20000
ASSERT_VISIBLE "Full buffer boundary"
ASSERT_VISIBLE "Readable after image budget is exhausted."
ASSERT_VISIBLE "Capacity fallback image"
SHOT capacity_fallback
EXIT
'''

    def assess(log: str, result: Path) -> None:
        assert 'Full buffer boundary' in log and 'Capacity fallback image' in log, log
        path, = result.glob('*-capacity_fallback.bmp')
        assert path.is_file()
        print('PASS exactly 2 MiB HTML keeps text readable and skips the image without tail capacity')

    execute(exe, guest, {'/full': html}, commands, {'/full': 1}, assess,
            'large-document-image-capacity', timeout=120)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('exe', type=Path)
    parser.add_argument('--guest', action='store_true')
    args = parser.parse_args()
    run(args.exe, args.guest)
