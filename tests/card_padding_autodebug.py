"""Compare computed and fixed horizontal card padding in the native reader."""
import argparse
from pathlib import Path
import re

from PIL import Image, ImageChops
from table_row_boundaries_autodebug import execute


LABELS = ('Alpha card', 'Beta card', 'Gamma card', 'Delta card')
INK = (36, 82, 115)
MARKERS = ''.join(f'ASSERT_VISIBLE "{label}"\n' for label in LABELS)
SCRIPT = ('TBDEBUG 1\nON_FAILURE_SHOT unavailable\n'
          'OPEN {base}/fixed\nWAIT COMPLETE 15000\n' + MARKERS + 'SHOT fixed\n'
          'OPEN {base}/math\nWAIT COMPLETE 15000\n' + MARKERS + 'SHOT math\n'
          'OPEN about:blank\nBACK\nWAIT COMPLETE 15000\n' + MARKERS + 'SHOT returned\nEXIT\n')


def page(computed, theme):
    padding = ('padding:calc(var(--space) * 4);padding-right:var(--right)'
               if computed else 'padding:16px 12px 16px 16px')
    host = ',:host' if computed and theme else ''
    return (f'<!doctype html><meta charset=utf-8><style>'
            'html{font-size:16px}'
            f'@layer theme{{:root{host}{{--space:.25rem;--right:12px;--ink:#245273}}}}'
            '.cards{display:grid;width:521px;gap:20px;grid-template-columns:1fr 1fr}'
            f'.cards>article{{background-color:var(--ink);color:white;{padding}}}'
            '</style><div class=cards>'
            + ''.join(f'<article>{title}</article>' for title in LABELS) + '</div>').encode('ascii')


def assess(log, result, baseline, theme):
    probes = re.findall(r'layout-probe (.*?) rows=\d+ pending=0 top=\d+ line=\d+ '
                        r'x=(-?\d+) y=(-?\d+) visible=1', log)
    assert tuple(label for label, _, _ in probes) == LABELS * 3, probes
    points = [(int(x), int(y)) for _, x, y in probes]
    fixed, math, back = [points[i:i + 4] for i in range(0, 12, 4)]
    frames = []
    for name in ('fixed', 'math', 'returned'):
        with Image.open(next(result.glob(f'*-{name}.bmp'))) as shot:
            frames.append(shot.convert('RGB').crop((32, 108, 600, 290)))
    print(f'Fixed: {fixed}; computed: {math}; Back: {back}', flush=True)
    assert fixed[0][1] == fixed[1][1] and fixed[2][1] == fixed[3][1] > fixed[0][1], fixed
    assert len({x for x, _ in fixed}) == 2
    def tinted(frame):
        return sum(color == INK for color in frame.getdata())
    assert tinted(frames[0]) > 10000
    assert math == back and not ImageChops.difference(frames[1], frames[2]).getbbox()
    difference = ImageChops.difference(frames[0], frames[1]).getbbox()
    if baseline:
        assert all(a - b == 16 and c == d for (a, c), (b, d) in zip(fixed, math)), (fixed, math)
        assert difference
        if theme:
            assert not tinted(frames[1])
        print('PASS baseline: computed insets missing' + (' and theme surfaces missing' if theme else ''))
    else:
        assert fixed == math and not difference
        print('PASS: computed padding, colored surfaces and Back match fixed pixels')


if __name__ == '__main__':
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('exe', type=Path)
    cli.add_argument('--guest', action='store_true')
    cli.add_argument('--baseline', action='store_true')
    cli.add_argument('--theme', action='store_true', help='exercise grouped document and shadow theme selectors')
    args = cli.parse_args()
    execute(args.exe, args.guest, {'/fixed': page(False, args.theme), '/math': page(True, args.theme)}, SCRIPT,
            {'/fixed': 1, '/math': 1}, lambda log, result: assess(log, result, args.baseline, args.theme),
            'card-theme' if args.theme else 'card-padding')
