"""Verify intrinsic floated images and preserve the readable MediaWiki table case."""
import argparse
from io import BytesIO
from pathlib import Path
import re

from PIL import Image, ImageChops

from table_row_boundaries_autodebug import execute

COLOR = (31, 145, 101)
STYLE = '''<style>
body {font-size:16px} main {width:420px} p,figure,figcaption {margin:0}
.left {float:left; padding-right:12px} .right {float:right; width:auto; padding-left:10px}
figure img {max-width:100%}
</style>'''
FIG = ('<figure class="{side}"><a href="/photo"><img src="/thumb.png?sample=article" '
       'alt="Green sample" {dimensions}></a><figcaption>{caption}</figcaption></figure>')
RIGHT = FIG.format(side='right', dimensions='width="100" height="67"', caption='Short caption')
LEFT = FIG.format(side='left', dimensions='', caption='A much wider native caption')


def html(content):
    return ('<!doctype html><meta charset=utf-8>' + STYLE + '<main>' + content + '</main>').encode('ascii')


def pages():
    buf = BytesIO()
    Image.new('RGB', (100, 67), COLOR).save(buf, 'PNG')
    return {
        '/right': html('<h1>Automatic right sample</h1><p>Text before figure</p>' + RIGHT
                       + '<p>Right opening words for this lane.</p><p>Right last row.</p>'),
        '/left': html('<h1>Automatic left sample</h1>' + LEFT
                      + '<p>Left opening words.</p><p>Left second line.</p>'),
        '/table': html('<h1>Comparison sample</h1><table><tr><td>Table sibling marker</td>'
                       '<td>Before table figure' + RIGHT + '<p>After table figure</p></td></tr>'
                       '<tr><td>Following table row</td><td>Following peer</td></tr></table>'),
        '/thumb.png?sample=article': (buf.getvalue(), 'image/png'),
        '/photo': html('<h1>Photo destination</h1>'),
        '/broken': html('<h1>Unavailable photo</h1>' + RIGHT.replace('thumb.png', 'missing.png')
                        + '<p>After unavailable photo</p>'),
        '/relative': html('<h1>Relative image sizing</h1>' + RIGHT.replace('width="100"', 'style="width:50%"')
                          + '<p>After relative image</p>'),
    }


SCRIPT = '''TBDEBUG 1
ON_FAILURE_SHOT unavailable
OPEN {base}/right
WAIT COMPLETE 18000
ASSERT_VISIBLE "Text before figure"
ASSERT_VISIBLE "Short caption"
ASSERT_VISIBLE "Right opening words"
SHOT right
{back}
OPEN {base}/left
WAIT COMPLETE 18000
ASSERT_VISIBLE "A much wider native caption"
ASSERT_VISIBLE "Left opening words"
LOG left-ready
OPEN {base}/broken
WAIT COMPLETE 18000
ASSERT_VISIBLE "Green sample"
ASSERT_VISIBLE "After unavailable photo"
OPEN {base}/relative
WAIT COMPLETE 18000
ASSERT_VISIBLE "Short caption"
ASSERT_VISIBLE "After relative image"
OPEN {base}/table
WAIT COMPLETE 18000
ASSERT_VISIBLE "Table sibling marker"
ASSERT_VISIBLE "Before table figure"
ASSERT_VISIBLE "Short caption"
ASSERT_VISIBLE "After table figure"
ASSERT_VISIBLE "Following table row"
ASSERT_VISIBLE "Following peer"
SHOT table
EXIT
'''
BASELINE = 'SHOT returned'
BACK = '''CLICK_READER {click_x} {click_y}
WAIT TEXT 10000 "Photo destination"
BACK
WAIT COMPLETE 18000
ASSERT_VISIBLE "Right opening words"
SHOT returned'''


def assess(log, result, baseline, picture_cells=False):
    assert 'native-fallback' not in log and 'flow-fallback' not in log, log
    assert log.count('float-figure ') == (0 if baseline else 3), log

    def point(label, i=0):
        return tuple(map(int, re.findall(re.escape(label) + r' rows=\d+ .*? x=(\d+) y=(\d+) visible=1', log)[i]))

    def frame(label):
        with Image.open(next(result.glob(f'*-{label}.bmp'))) as image:
            return image.convert('RGB').crop((24, 100, 998, 696))

    def picture(image):
        points = [(i % image.width, i // image.width) for i, value in enumerate(image.getdata()) if value == COLOR]
        assert len(points) == 100 * 67
        return min(x for x, _ in points), min(y for _, y in points)

    before = point('Text before figure')
    right, left = point('Right opening words'), point('Left opening words')
    caption, wide = point('Short caption'), point('A much wider native caption')
    assert not ImageChops.difference(frame('right'), frame('returned')).getbbox()
    rx, ry = picture(frame('right'))
    tx, ty = picture(frame('table'))
    if picture_cells:
        assert 'picture-cell-row' in log
        assert point('Table sibling marker')[1] == point('Before table figure')[1]
        assert point('Before table figure')[0] == point('Short caption', 2)[0] == point('Following peer')[0]
        assert point('Before table figure')[0] > point('Table sibling marker')[0]
    else:
        assert (abs(rx - tx) < 40 if baseline else rx - tx > 120), (rx, tx)
    assert point('Before table figure')[1] < point('After table figure')[1] < point('Following table row')[1]
    assert point('Green sample')[1] < point('After unavailable photo')[1]
    assert point('Short caption', 1)[1] < point('After relative image')[1]
    if baseline:
        assert right[1] > caption[1] and left[1] > wide[1]
    else:
        assert right == point('Right opening words', 1)
        assert before[1] < right[1] < caption[1] and right[0] < caption[0]
        assert left[1] < wide[1] and left[0] - wide[0] > 130, (left, wide)
    print(f'PASS: right image {rx, ry}, table image {tx, ty}; right prose {right}, left prose {left}')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('exe', type=Path)
    parser.add_argument('--guest', action='store_true')
    parser.add_argument('--baseline', action='store_true')
    parser.add_argument('--picture-cells', action='store_true')
    args = parser.parse_args()
    routes = {'/right': 1, '/left': 1, '/table': 1, '/broken': 1, '/relative': 1,
              '/thumb.png?sample=article': 4, '/missing.png?sample=article': 1}
    if not args.baseline:
        routes['/photo'] = 1
    commands = SCRIPT.replace('{back}', BASELINE if args.baseline else BACK.format(click_x=360, click_y=140))
    execute(args.exe, args.guest, pages(), commands, routes,
            lambda log, result: assess(log, result, args.baseline, args.picture_cells), 'figure-intrinsic')
