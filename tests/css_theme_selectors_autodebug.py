"""Isolate default-theme selectors and escaped class names on Win98."""
import argparse
from pathlib import Path
import re

from PIL import Image, ImageChops
from table_row_boundaries_autodebug import execute

LABELS = ('Cascade winner', 'Root default', 'Literal arm', 'Escaped simple', 'Escaped hex')
COLORS = ('6b3ca0', '3786c3', 'd86d38', '98a66d', 'acbcec')
MARKERS = ''.join(f'ASSERT_VISIBLE "{label}"\n' for label in LABELS)
SCRIPT = ('TBDEBUG 1\nON_FAILURE_SHOT unavailable\n'
          'OPEN {base}/reference\nWAIT COMPLETE 15000\n' + MARKERS + 'SHOT reference\n'
          'OPEN {base}/selectors\nWAIT COMPLETE 15000\n' + MARKERS + 'SHOT selectors\n'
          'OPEN about:blank\nBACK\nWAIT COMPLETE 15000\n' + MARKERS + 'SHOT returned\nEXIT\n')


def page(computed):
    styles = (r'html{--priority:#6b3ca0}'
              r':where(:root),[data-theme=light]{--base:oklch(.6 .12 245);--priority:black}'
              r'.r0{background-color:var(--priority)}.r1{background-color:var(--base)}'
              r'.r2,.escaped\/50{background-color:#d86d38}.r3.escaped\/50{background-color:#98a66d}'
              r'.group\+x > .r4#\32 5{background-color:#acbcec}' if computed else
              ''.join(f'.r{i}{{background-color:#{c}}}' for i,c in enumerate(COLORS)))
    return ('<!doctype html><meta charset=utf-8><style>' + styles +
            'section{width:320px;padding:0 12px;margin-bottom:8px;color:#172431}</style>'
            '<main class="group+x">' + ''.join(
                f'<section class="r{i}{" escaped/50" if i==3 else ""}" id="{25 if i==4 else i}">{label}</section>'
                for i,label in enumerate(LABELS)) + '</main>').encode('ascii')


def assess(log, result, baseline):
    points = re.findall(r'layout-probe (.*?) rows=\d+ pending=0 top=\d+ line=\d+ '
                        r'x=(-?\d+) y=(-?\d+) visible=1', log)
    assert tuple(label for label, _, _ in points) == LABELS * 3, points
    assert points[:5] == points[5:10] == points[10:]
    frames = []
    for name in ('reference', 'selectors', 'returned'):
        with Image.open(next(result.glob(f'*-{name}.bmp'))) as shot:
            frames.append(shot.convert('RGB').crop((32, 108, 600, 400)))
    hist = [{rgb: n for n,rgb in frame.getcolors(frame.width*frame.height)} for frame in frames]
    counts = [[h.get(tuple(bytes.fromhex(color)),0) for color in COLORS] for h in hist]
    print(f'Reference / selectors / Back RGB pixel counts: {counts}')
    assert min(counts[0]) > 1000
    assert not ImageChops.difference(frames[1], frames[2]).getbbox()
    difference = ImageChops.difference(frames[0], frames[1]).getbbox()
    if baseline:
        assert counts[1][0] == counts[0][0] and not any(counts[1][1:]) and difference
        print('PASS baseline: default theme and escaped selector arms do not apply')
    else:
        assert not difference, difference
        print('PASS zero-specificity root theme, escaped selectors, reference pixels and Back')


if __name__ == '__main__':
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('exe', type=Path)
    cli.add_argument('--guest', action='store_true')
    cli.add_argument('--baseline', action='store_true')
    args = cli.parse_args()
    execute(args.exe, args.guest, {'/reference': page(False), '/selectors': page(True)}, SCRIPT,
            {'/reference': 1, '/selectors': 1}, lambda log,result: assess(log,result,args.baseline), 'css-theme-selectors')
