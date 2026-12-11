"""Compare absolute OKLCh and reference sRGB in native screenshot pixels."""
import argparse
from pathlib import Path
import re

from PIL import Image, ImageChops
from table_row_boundaries_autodebug import execute


LABELS = ('Color chip Alpha', 'Color chip Beta', 'Color chip Gamma', 'Color chip Delta')
FILLS = ('3786c3', 'd86d38', '98a66d', 'acbcec')
MARKERS = ''.join(f'ASSERT_VISIBLE "{label}"\n' for label in LABELS)
SCRIPT = ('TBDEBUG 1\nON_FAILURE_SHOT unavailable\n'
          'OPEN {base}/fixed\nWAIT COMPLETE 15000\n' + MARKERS + 'SHOT fixed\n'
          'OPEN {base}/modern\nWAIT COMPLETE 15000\n' + MARKERS + 'SHOT modern\n'
          'OPEN about:blank\nBACK\nWAIT COMPLETE 15000\n' + MARKERS + 'SHOT returned\nEXIT\n')


def page(modern):
    # Reference RGB bytes from double-precision OKLab -> linear RGB and sRGB encoding.
    colors = ('oklch(.6 .12 245deg)', 'oklch(65% 37.5% .125turn)',
              'oklch(.7 .08 120 / 1)', 'oklch(80% .07 var(--hue)/100%)') if modern else tuple('#' + rgb for rgb in FILLS)
    blocks = ''.join(f'.c{i}{{background-color:{value}}}' for i, value in enumerate(colors))
    fg = 'oklch(.65 0 0)' if modern else '#8f8f8f'
    border = 'oklch(.45 .08 270)' if modern else '#445282'
    return ('<!doctype html><meta charset=utf-8><style>'
            f':root{{--second:{colors[1]};--hue:-100grad}}'
            'main{display:grid;width:521px;gap:20px;grid-template-columns:1fr 1fr}'
            f'article{{padding:0 12px;color:white}}{blocks}.c1{{background-color:var(--second)}}'
            f'.c3 a{{color:{fg};background-color:#fff;border-color:{border};border-width:2px;padding:0 8px}}'
            '</style><main>' + ''.join(f'<article class=c{i}>' +
            (f'<a href=/unused>{label}</a>' if i==3 else label) + '</article>' for i,label in enumerate(LABELS)) +
            '</main>').encode('ascii')


def assess(log, result, baseline):
    records = re.findall(r'layout-probe (.*?) rows=\d+ pending=0 top=\d+ line=\d+ '
                         r'x=(-?\d+) y=(-?\d+) visible=1', log)
    assert tuple(label for label, _, _ in records) == LABELS * 3, records
    points = [(int(x), int(y)) for _, x, y in records]
    fixed, modern, back = (points[i:i+4] for i in (0,4,8))
    assert fixed == modern == back, (fixed, modern, back)
    frames = []
    for name in ('fixed', 'modern', 'returned'):
        with Image.open(next(result.glob(f'*-{name}.bmp'))) as shot:
            frames.append(shot.convert('RGB').crop((32, 108, 600, 290)))
    colors = [tuple(bytes.fromhex(h)) for h in (*FILLS, '8f8f8f', '445282')]
    histograms = [{color: n for n, color in frame.getcolors(frame.width*frame.height)} for frame in frames]
    counts = [[histogram.get(color, 0) for color in colors] for histogram in histograms]
    print(f'Pixels {colors}: fixed {counts[0]}, modern {counts[1]}, Back {counts[2]}')
    assert all(n > 200 for n in counts[0][:4]) and all(n > 0 for n in counts[0][4:]), counts
    assert not ImageChops.difference(frames[1], frames[2]).getbbox()
    different = ImageChops.difference(frames[0], frames[1]).getbbox()
    if baseline:
        assert different and not any(counts[1]), counts
        print('PASS baseline: native geometry is stable, modern colors are missing')
    else:
        assert not different, different
        print('PASS: OKLCh text, backgrounds, border and Back match reference RGB pixels')


if __name__ == '__main__':
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('exe', type=Path)
    cli.add_argument('--guest', action='store_true')
    cli.add_argument('--baseline', action='store_true')
    args = cli.parse_args()
    execute(args.exe, args.guest, {'/fixed': page(False), '/modern': page(True)}, SCRIPT,
            {'/fixed': 1, '/modern': 1}, lambda log, result: assess(log, result, args.baseline), 'css-oklch')
