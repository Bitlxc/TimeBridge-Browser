"""Absolute wire paths for parent refs, with literal query and fragment preservation."""
import argparse
from pathlib import Path

from PIL import Image, ImageChops
from packed_gallery_autodebug import asset
from table_row_boundaries_autodebug import execute

COLOR = (39, 143, 177)
START = '/docs/nested/index.html?kind=a'
PNG = '/assets/proof.png?keep=/../q'
DOC = '/other//notes.html?keep=../q'
ENCODED = '/other/%2e%2e/keep.html'
PAGES = {
    START: b'''<html><body><h1>Parent reference article</h1>
    <img src="../../assets/./proof.png?keep=/../q#unused" width="32" height="23" alt="Missing square">
    <p><a href="./index.html?kind=a#local">Local fragment link</a></p>
    <p><a href="../../other//./notes.html?keep=../q#anchor">Parent document link</a></p>
    <p><a href="../../other/%2e%2e/keep.html">Encoded path link</a></p>
    <h2 id="local">Local fragment destination</h2></body></html>''',
    PNG: asset(COLOR, (32, 23)),
    DOC: b'<h1>Other document</h1><p>Gap</p>' + b'<p>Body line</p>' * 30 + b'<h2 id="anchor">Parent landing marker</h2><p>Last sentence</p>',
    ENCODED: b'<h1>Encoded path accepted</h1>',
}

SCRIPT = '''TBDEBUG 1
ON_FAILURE_SHOT unavailable
OPEN {base}/docs/nested/index.html?kind=a
WAIT COMPLETE 15000
LOG canonical-paths
ASSERT_VISIBLE "Parent reference article"
ASSERT_ABSENT "Missing square"
SHOT before
CLICK_TEXT "Parent document link"
WAIT COMPLETE 15000
ASSERT_VISIBLE "Parent landing marker"
BACK
WAIT COMPLETE 15000
ASSERT_VISIBLE "Parent reference article"
SHOT returned
CLICK_TEXT "Local fragment link"
ASSERT_VISIBLE "Local fragment destination"
CLICK_TEXT "Encoded path link"
WAIT COMPLETE 15000
ASSERT_VISIBLE "Encoded path accepted"
EXIT
'''


def assess(log, result):
    first, second = [Image.open(next(result.glob(f'*-{name}.bmp'))).convert('RGB').crop((24, 100, 1000, 718))
                     for name in ('before', 'returned')]
    assert sum(p == COLOR for p in first.getdata()) == 32 * 23
    assert ImageChops.difference(first, second).getbbox() is None
    assert 'IMG proof.png: decoded' in log
    print('PASS: exact canonical GETs, query/empty segment/escaped path untouched, fragment, PNG pixels and Back')


if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('exe', type=Path)
    p.add_argument('--guest', action='store_true')
    p.add_argument('--baseline', action='store_true')
    a = p.parse_args()
    commands = SCRIPT if not a.baseline else '''TBDEBUG 1
OPEN {base}/docs/nested/index.html?kind=a
WAIT COMPLETE 15000
ASSERT_VISIBLE "Missing square"
EXIT
'''
    expected = {k: 1 for k in PAGES} if not a.baseline else {START: 1, '/docs/nested/../../assets/./proof.png?keep=/../q': 1}
    execute(a.exe, a.guest, PAGES, commands, expected, assess if not a.baseline else lambda *_: print('Reproduced raw dot segments and missing PNG'), 'relative-paths')
