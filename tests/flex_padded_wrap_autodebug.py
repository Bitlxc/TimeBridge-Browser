"""Check natural-height Flex wrappers, computed insets and an auto-width rail."""

import argparse
from pathlib import Path
import re

from PIL import Image, ImageChops
from table_row_boundaries_autodebug import execute


def page(width):
    return f'''<!doctype html><style>
.shell {{ width:{width}px; font-size:16px; line-height:24px }}
.wrap {{ display:flex; flex-wrap:wrap; height:100%; width:100% }}
.header {{ width:100%; box-sizing:border-box; --p:0 18px 0 32px; padding:var(--p) }}
.content {{ display:flex; flex-wrap:wrap; flex-basis:100%; gap:0 16px }}
.main {{ flex:1 1 0; width:100%; min-width:1px }}
.rail {{ width:auto; padding:0 12px 0 calc(4px + 4px) }}
.rail div {{ width:130px }}
</style><div class=shell><div class=wrap>
<header class=header>Heading</header><div class=content>
<div class=main><p>Primary text</p><p><a href=/next>Primary link</a></p></div>
<aside class=rail><div><a href=/next>Side notes</a></div></aside>
</div></div><p>After group</p></div>'''.encode('ascii')


PAGES = {'/wide': page(460), '/narrow': page(160),
         '/next': b'<!doctype html><p>Linked note</p>'}
SCRIPT = '''TBDEBUG 1
ON_FAILURE_SHOT unavailable
OPEN {base}/wide
WAIT COMPLETE 15000
ASSERT_VISIBLE "Heading"
ASSERT_VISIBLE "Primary text"
ASSERT_VISIBLE "Side notes"
ASSERT_VISIBLE "After group"
SHOT wide
CLICK_TEXT "Side notes"
WAIT COMPLETE 15000
ASSERT_VISIBLE "Linked note"
BACK
WAIT COMPLETE 15000
ASSERT_VISIBLE "Side notes"
SHOT returned
OPEN {base}/narrow
WAIT COMPLETE 15000
ASSERT_VISIBLE "Primary text"
ASSERT_VISIBLE "Side notes"
ASSERT_VISIBLE "After group"
EXIT
'''


def assess(log, path):
    positions = re.findall(r'layout-probe (Heading|Primary text|Side notes|After group) .*? x=(\d+) y=(\d+) visible=1', log)
    points = [tuple(map(int, row[1:])) for row in positions]
    heading, main, aside, after = points[:4]
    narrow_main, narrow_aside, narrow_after = points[-3:]
    assert heading[0] == main[0] + 32 and heading[1] < main[1], points
    assert aside == (main[0] + 318, main[1]), points
    assert after[1] > aside[1], points
    assert narrow_aside[0] == narrow_main[0] + 8, points
    assert narrow_main[1] < narrow_aside[1] < narrow_after[1], points
    crops = []
    for name in ('wide', 'returned'):
        with Image.open(next(path.glob(f'*-{name}.bmp'))) as image:
            crops.append(image.convert('RGB').crop((24, 100, 992, 690)))
    assert ImageChops.difference(*crops).getbbox() is None
    print('PASS padded heading, intrinsic rail, narrow stacking, click and Back pixels', points)


if __name__ == '__main__':
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('exe', type=Path)
    cli.add_argument('--guest', action='store_true')
    args = cli.parse_args()
    execute(args.exe, args.guest, PAGES, SCRIPT, dict.fromkeys(PAGES, 1), assess, 'flex-padded-wrap')
