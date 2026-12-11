"""Compare centered contain, cover and fill through the article image worker."""
import argparse
from pathlib import Path
import re

from PIL import ImageChops
from flex_align_content_wpt_pixels import BODY, bounds
from flex_wrap_wpt_pixels import read
from png_adam7_reference import png
from table_row_boundaries_autodebug import execute

PHOTO = (17, 131, 169)
PAPER = (226, 234, 221)
STYLE = '''<!doctype html><style>
body {background:#e2eadd} div {background:#e2eadd;width:160px}
img {width:160px;height:96px}
.contain {object-fit:var(--fit, contain)}
.cover {object-fit:cover}
.fill {object-fit:contain;object-fit:fill}
</style>'''
PAGES = {
    '/cards': (STYLE + ''.join('<div><img class="%s" src="/photo.png" alt="Sample photo"></div>'
                               % mode for mode in ('contain', 'cover', 'fill')) +
               '<p><a href="/next">Continue reading</a></p>').encode('ascii'),
    '/next': b'<!doctype html><p>Next article</p>',
    '/photo.png': (png(40, 20, 2, 8, lambda x, y: PHOTO, False), 'image/png'),
}
SCRIPT = '''TBDEBUG 1
ON_FAILURE_SHOT failure
OPEN {base}/cards
WAIT COMPLETE 15000
ASSERT_VISIBLE "Continue reading"
SHOT initial
CLICK_TEXT "Continue reading"
WAIT COMPLETE 15000
ASSERT_VISIBLE "Next article"
BACK
WAIT COMPLETE 15000
ASSERT_VISIBLE "Continue reading"
SHOT returned
EXIT
'''


def assess(log, result, baseline, artifact):
    positions = re.findall(r'layout-probe Continue reading .* line=3 x=(\d+) y=288 visible=1', log)
    assert len(positions) == 3 and len(set(positions)) == 1, log
    frame, back = (read(result, label).crop(BODY) for label in ('initial', 'returned'))
    assert not ImageChops.difference(frame, back).getbbox(), 'Back pixels changed'
    left, top, right, bottom = bounds(frame, PHOTO)
    assert right-left == 160, (left, top, right, bottom)
    runs = []
    for y in range(top, bottom):
        if frame.getpixel((left, y)) != PHOTO:
            continue
        if not runs or runs[-1][1] != y:
            runs.append([y, y+1])
        else:
            runs[-1][1] += 1
    assert [end-start for start, end in runs] == ([288] if baseline else [80, 192]), runs
    if not baseline:
        for y in (*range(top-8, top), *range(top+80, top+88)):
            assert frame.getpixel((left+1, y)) == PAPER, (y, frame.getpixel((left+1, y)))
    print('PASS: photo spans, box matte, shared response, link and identical Back pixels', runs)
    if not baseline:
        frame.save(Path('output') / f'object-fit-contain-{artifact}.png')


if __name__ == '__main__':
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('exe', type=Path)
    cli.add_argument('--desktop', action='store_true')
    cli.add_argument('--baseline', action='store_true')
    args = cli.parse_args()
    platform = 'desktop' if args.desktop else 'win98'
    execute(args.exe, not args.desktop, PAGES, SCRIPT, dict.fromkeys(PAGES, 1),
            lambda log, result: assess(log, result, args.baseline, platform),
            'object-fit-contain-desktop')
