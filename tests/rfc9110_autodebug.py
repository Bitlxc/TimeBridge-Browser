"""Blind Win98 SE reading and Back check on the RFC Editor's HTML edition."""
import argparse
from pathlib import Path

from PIL import Image, ImageChops

from table_row_boundaries_autodebug import execute

URL = 'https://www.rfc-editor.org/rfc/rfc9110.html'
COMMANDS = f'''TBDEBUG 1
ON_FAILURE_SHOT failure
OPEN {URL}
WAIT FIRST_PAINT 90000
ASSERT_VISIBLE "Internet Engineering Task Force (IETF)"
ASSERT_VISIBLE "Authors:"
WAIT COMPLETE 90000
SCROLL 65535
ASSERT_VISIBLE "[Scroll down to continue]"
SHOT first_end
SCROLL 3
WAIT FIRST_PAINT 60000
WAIT COMPLETE 90000
SHOT second
OPEN about:blank
WAIT COMPLETE 20000
BACK
WAIT FIRST_PAINT 30000
SHOT returned
EXIT
'''


def assess(log: str, result: Path) -> None:
    assert 'flow-first bands=' in log, log

    def body(label):
        path, = result.glob(f'*-{label}.bmp')
        with Image.open(path) as image:
            return image.convert('RGB').crop((0, 90, 1010, 736))

    before, after = body('second'), body('returned')
    assert ImageChops.difference(before, after).getbbox() is None, 'Back did not restore RFC reading pixels'
    assert ImageChops.difference(body('first_end'), before).getbbox() is not None, 'Continuation did not change the page'
    print('PASS RFC 9110 blind page: title, section text, scroll change and pixel-exact Back')


def run(exe: Path) -> None:
    execute(exe, True, {}, COMMANDS, {}, assess, 'rfc9110-blind-page', timeout=240)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('exe', type=Path)
    run(parser.parse_args().exe)
