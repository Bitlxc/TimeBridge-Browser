"""Image cells use independent source lanes and preserve adjacent table rows."""
import argparse
from io import BytesIO
from pathlib import Path
import re

from PIL import Image, ImageChops
from table_row_boundaries_autodebug import execute

COLOR = (36, 129, 88)
BLUE = (44, 99, 194)


def image(color):
    buf = BytesIO()
    Image.new('RGB', (100, 67), color).save(buf, 'PNG')
    return buf.getvalue(), 'image/png'


def page(content):
    return ('<!doctype html><meta charset=utf-8><style>body{font-size:16px}table{width:560px}</style>' + content).encode('ascii')


def picture(src):
    return '<a href="/photo"><img src="/' + src + '" width="100" height="67" alt="Image alternate"></a>'


def pages():
    return {
        '/table': page('<h1>Picture comparison</h1><table><tr><th>Left heading</th><th>Right heading</th></tr>'
                       '<tr><td><a href="/target">Peer link</a></td><td>Before green figure<figure>' + picture('green.png') +
                       '<figcaption>Green caption</figcaption></figure><p>After green figure</p></td></tr>'
                       '<tr><td>Before blue figure<figure>' + picture('blue.png') + '<figcaption>Blue caption</figcaption></figure>'
                       '<p>After blue figure</p></td><td>Right peer marker</td></tr>'
                       '<tr><td>Final left cell</td><td>Final right cell</td></tr></table><p>Outside marker</p>'),
        '/fallback': page('<h1>Fallback samples</h1><table><tr><td>Missing peer</td><td>Before missing picture' + picture('bad.png') + '<p>After missing picture</p></td></tr></table>'
                         '<table style="width:120px"><tr><td>Narrow table peer</td><td>Before narrow picture' + picture('green.png') + '<p>After narrow picture</p></td></tr></table>'),
        '/bad.png': (b'not a PNG','image/png'),
        '/photo': page('<h1>Picture destination</h1>'), '/target': page('<h1>Peer destination</h1>'),
        '/green.png': image(COLOR), '/blue.png': image(BLUE),
    }


SCRIPT = '''TBDEBUG 1
ON_FAILURE_SHOT unavailable
OPEN {base}/table
WAIT COMPLETE 18000
ASSERT_VISIBLE "Left heading"
ASSERT_VISIBLE "Right heading"
ASSERT_VISIBLE "Peer link"
ASSERT_VISIBLE "Before green figure"
ASSERT_VISIBLE "Green caption"
ASSERT_VISIBLE "After green figure"
ASSERT_VISIBLE "Before blue figure"
ASSERT_VISIBLE "Blue caption"
ASSERT_VISIBLE "After blue figure"
ASSERT_VISIBLE "Right peer marker"
ASSERT_VISIBLE "Final left cell"
ASSERT_VISIBLE "Final right cell"
ASSERT_VISIBLE "Outside marker"
SHOT before
{actions}
OPEN {base}/fallback
WAIT COMPLETE 18000
ASSERT_VISIBLE "Missing peer"
ASSERT_VISIBLE "Before missing picture"
ASSERT_VISIBLE "Image alternate"
ASSERT_VISIBLE "After missing picture"
ASSERT_VISIBLE "Narrow table peer"
ASSERT_VISIBLE "Before narrow picture"
ASSERT_VISIBLE "After narrow picture"
EXIT
'''

ACTIONS = '''DRAG_READER 0 117 298 217
ASSERT_SELECTED "Peer link"
ASSERT_SELECTED "Green caption"
CLICK_READER 530 117
ASSERT_VISIBLE "Peer link"
CLICK_TEXT "Peer link"
WAIT TEXT 10000 "Peer destination"
BACK
WAIT COMPLETE 18000
ASSERT_VISIBLE "Peer link"
ASSERT_VISIBLE "Before green figure"
ASSERT_VISIBLE "Green caption"
SHOT returned
CLICK_READER 250 170
WAIT TEXT 10000 "Picture destination"
BACK
WAIT COMPLETE 18000
ASSERT_VISIBLE "Before green figure"
ASSERT_VISIBLE "Green caption"
SHOT final'''


def assess(log, result, baseline):
    assert 'native-fallback' not in log and 'flow-fallback' not in log, log
    def point(label, i=0):
        return tuple(map(int, re.findall(re.escape(label) + r' rows=\d+ .*? x=(\d+) y=(\d+) visible=1', log)[i]))
    def frame(label):
        with Image.open(next(result.glob(f'*-{label}.bmp'))) as image:
            return image.convert('RGB').crop((24, 100, 998, 696))
    def bounds(img, color):
        xy = [(i % img.width, i // img.width) for i,p in enumerate(img.getdata()) if p == color]
        assert len(xy) == 6700, len(xy)
        return min(x for x,y in xy), min(y for x,y in xy)
    shot = frame('before')
    green, blue = bounds(shot,COLOR), bounds(shot,BLUE)
    print('green', green, 'blue', blue, 'peers', point('Peer link'), point('Right peer marker'))
    assert not ImageChops.difference(shot,frame('returned')).getbbox()
    assert not ImageChops.difference(shot,frame('final')).getbbox()
    if baseline:
        assert 'picture-cell-row' not in log
        assert point('Green caption')[0] < point('Before green figure')[0]
    else:
        assert log.count('picture-cell-row') >= 2, log
        assert point('Left heading')[0] == point('Peer link')[0] == point('Blue caption')[0] == point('Final left cell')[0]
        assert point('Right heading')[0] == point('Before green figure')[0] == point('Green caption')[0] == point('Right peer marker')[0] == point('Final right cell')[0]
        assert point('Peer link')[1] == point('Before green figure')[1]
        assert point('Before blue figure')[1] == point('Right peer marker')[1] > point('After green figure')[1]
        assert point('Final left cell')[1] > point('After blue figure')[1]
        assert green[0] - blue[0] > 100
        assert point('Missing peer')[1] == point('Before missing picture')[1]
        assert point('Image alternate')[0] == point('Before missing picture')[0]
        assert point('After missing picture')[1] > point('Image alternate')[1]
        assert point('After narrow picture')[1] > point('Before narrow picture')[1]
    print('PASS picture cell pixels, source lane coordinates and Back')


if __name__ == '__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('exe',type=Path)
    parser.add_argument('--guest',action='store_true')
    parser.add_argument('--baseline',action='store_true')
    args=parser.parse_args()
    routes={'/table':1,'/fallback':1,'/green.png':2,'/blue.png':1,'/bad.png':1}
    if not args.baseline:
        routes.update({'/target':1,'/photo':1})
    execute(args.exe,args.guest,pages(),SCRIPT.replace('{actions}', 'SHOT returned\nSHOT final' if args.baseline else ACTIONS),routes,
            lambda log,result:assess(log,result,args.baseline),'picture-cells')
