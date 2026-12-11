"""Verify geometry independently of the public reader's visibility and Back checks."""

import argparse
from pathlib import Path
import re


def check(log, baseline=False, automatic=False, spanning=False):
    probes = re.findall(r'layout-probe ([A-F]) .*? x=(\d+) y=(\d+) visible=1$', log, re.M)
    labels = 'ABCD' if spanning else 'ABCDEF'
    n = len(labels)
    assert len(probes) == 2*n and probes[:n] == probes[n:], probes
    points = {label: (int(x), int(y)) for label, x, y in probes[:n]}
    assert points.keys() == set(labels), points
    if baseline:
        assert len({x for x, _ in points.values()}) == 1, points
        assert all(points[a][1] < points[b][1] for a, b in zip(labels, labels[1:])), points
        print('BASELINE: visible and Back stable, but all blocks are vertically stacked:', points)
        return
    if spanning:
        x, y = points['A']
        c = points['C'][1]
        assert c > y and points == {'A': (x, y), 'B': (x+220, y), 'C': (x, c), 'D': (x+110, c)}, points
        print('PASS spanning Grid text coordinates:', points)
        return
    first, second = ('ABC', 'DEF') if automatic else ('DAF', 'EBC')
    x, top = points[first[0]]
    bottom = points[second[0]][1]
    assert bottom > top, points
    expected = {label: (x+110*column, y) for labels, y in ((first, top), (second, bottom))
                for column, label in enumerate(labels)}
    assert points == expected, (points, expected)
    print(f'PASS Grid {first}/{second}, with 110 px column steps:', points)


if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('result', type=Path)
    p.add_argument('--baseline', action='store_true')
    p.add_argument('--automatic', action='store_true')
    p.add_argument('--spanning', action='store_true')
    args = p.parse_args()
    check((args.result / 'DEBUG.LOG').read_text(encoding='ascii', errors='replace'),
          baseline=args.baseline, automatic=args.automatic, spanning=args.spanning)
