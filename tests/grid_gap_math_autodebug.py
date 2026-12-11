"""Compare six-card Grid layouts with fixed and computed gaps or tracks."""
import argparse
from pathlib import Path
import re

from PIL import Image, ImageChops
from table_row_boundaries_autodebug import execute


CARDS = ('First card', 'Second card', 'Third card', 'Fourth card', 'Fifth card', 'Sixth card')


def page(computed, tracks):
    gap = ('row-gap:calc(var(--row) / 2);column-gap:calc(var(--column) / 2)'
           if computed else 'gap:40px 35px')
    width, columns = 520, '1fr 1fr'
    if tracks:
        width, gap = 521, 'gap:40px 20px'
        columns = 'var(--rail) calc(100% - var(--rail) - 20px)' if computed else '160px 341px'
    items = ''.join(f'<article>{title}</article>' for title in CARDS)
    return (f'<!doctype html><html><head><style>'
            f':root{{font-size:20px;--rail:8rem;--space:1rem;--row:calc(var(--space) * 4);'
            f'--column:calc(var(--space) * 3.5)}}'
            f'.cards{{display:grid;width:{width}px;line-height:28px;grid-template-columns:1fr;{gap}}}'
            f'@media (min-width:1024px){{.cards{{grid-template-columns:{columns}}}}}'
            f'</style></head><body><div class=cards>{items}</div></body></html>').encode('ascii')


MARKERS = ''.join(f'ASSERT_VISIBLE "{title}"\n' for title in CARDS)
SCRIPT = ('TBDEBUG 1\nON_FAILURE_SHOT unavailable\n'
          'OPEN {base}/fixed\nWAIT COMPLETE 15000\n' + MARKERS + 'SHOT fixed\n'
          'OPEN {base}/math\nWAIT COMPLETE 15000\n' + MARKERS + 'SHOT math\n'
          'OPEN about:blank\nBACK\nWAIT COMPLETE 15000\n' + MARKERS + 'SHOT returned\nEXIT\n')


def assess(log, result, baseline, tracks):
    probes = re.findall(r'layout-probe (.*?) rows=\d+ pending=0 top=\d+ line=\d+ '
                        r'x=(-?\d+) y=(-?\d+) visible=1', log)
    assert tuple(name for name, _, _ in probes) == CARDS * 3, probes
    points = [(int(x), int(y)) for _, x, y in probes]
    fixed, math, returned = (points[i:i + len(CARDS)] for i in range(0, len(points), len(CARDS)))
    print(f'Fixed: {fixed}; computed: {math}; Back: {returned}', flush=True)
    assert fixed[0][1] == fixed[1][1] and fixed[1][0] - fixed[0][0] in ((180,) if tracks else (277, 278)), fixed
    # The renderer may add a pixel to the 28 px line box before applying the row gap.
    assert 68 <= fixed[2][1] - fixed[0][1] == fixed[4][1] - fixed[2][1] <= 70, fixed
    assert math == returned, (math, returned)
    frames = []
    for name in ('fixed', 'math', 'returned'):
        with Image.open(next(result.glob(f'*-{name}.bmp'))) as shot:
            frames.append(shot.convert('RGB').crop((208, 108, 816, 700)))
    assert not ImageChops.difference(frames[1], frames[2]).getbbox(), 'Back altered the content'
    kind = 'tracks' if tracks else 'gaps'
    if baseline:
        assert len({x for x, _ in math}) == 1 and all(a[1] < b[1] for a, b in zip(math, math[1:])), math
        print(f'PASS baseline: computed {kind} do not match equivalent pixel {kind}; Back is stable')
    else:
        assert math == fixed and not ImageChops.difference(frames[0], frames[1]).getbbox()
        print(f'PASS computed and fixed {kind} match coordinates and content pixels; Back is stable')


if __name__ == '__main__':
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('exe', type=Path)
    cli.add_argument('--guest', action='store_true')
    cli.add_argument('--baseline', action='store_true')
    cli.add_argument('--tracks', action='store_true', help='compare calculated column widths instead of gaps')
    args = cli.parse_args()
    execute(args.exe, args.guest, {'/fixed': page(False, args.tracks), '/math': page(True, args.tracks)}, SCRIPT,
            {'/fixed': 1, '/math': 1}, lambda log, result: assess(log, result, args.baseline, args.tracks),
            'grid-track-math' if args.tracks else 'grid-gap-math')
