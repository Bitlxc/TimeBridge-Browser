"""Verify continuation and history on the original large W3C specification."""
import argparse
from pathlib import Path

from PIL import Image, ImageChops

from reading_windows_autodebug import execute


NOTICE = '[Scroll down to continue]'


def run(exe: Path) -> None:
    script = ['TBDEBUG 1', 'ON_FAILURE_SHOT failure',
              'OPEN https://www.w3.org/TR/mediaqueries-5/',
              'WAIT FIRST_PAINT 60000', 'WAIT COMPLETE 90000',
              'ASSERT_TEXT "Media Queries Level 5"']
    script.extend(('SCROLL 65535', f'ASSERT_VISIBLE "{NOTICE}"', 'SHOT first_end',
                   'SCROLL 3', 'WAIT FIRST_PAINT 30000', 'WAIT COMPLETE 90000',
                   'ASSERT_ABSENT "Media Queries Level 5"',
                   'SHOT second_end',
                   'OPEN about:blank', 'WAIT COMPLETE 30000', 'BACK',
                   'WAIT FIRST_PAINT 30000',
                   'SHOT returned', 'EXIT'))
    commands = '\n'.join(script) + '\n'

    def assess(log: str, result: Path) -> None:
        assert 'flow-first bands=' in log and 'absent Media Queries Level 5' in log, log
        end, = result.glob('*-second_end.bmp')
        returned, = result.glob('*-returned.bmp')
        with Image.open(end) as image:
            before = image.convert('RGB').crop((0, 90, 1010, 736))
        with Image.open(returned) as image:
            after = image.convert('RGB').crop((0, 90, 1010, 736))
        assert ImageChops.difference(before, after).getbbox() is None
        print('PASS W3C origin continuation and pixel-exact Back')

    execute(exe, True, {}, commands, {}, assess, 'w3c-mediaqueries-large-continuation', timeout=210)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('exe', type=Path)
    args = parser.parse_args()
    run(args.exe)
