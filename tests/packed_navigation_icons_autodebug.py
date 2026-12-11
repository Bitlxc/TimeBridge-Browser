"""Keep small linked icons visible in supported paired and multicolumn layouts."""
import argparse
from collections import Counter
from io import BytesIO
from pathlib import Path

from PIL import Image, ImageChops

from table_row_boundaries_autodebug import execute


COLORS = [(31, 87, 166), (201, 54, 74), (44, 145, 91), (221, 160, 38)]
ICON = (b'<svg xmlns="http://www.w3.org/2000/svg" width="24" height="16">'
        b'<rect width="24" height="16" fill="#a31fc7"/></svg>', 'image/svg+xml')
STYLE = (b'<!doctype html><meta charset="utf-8"><style>'
         b'.grid{display:grid;width:180px;grid-template-columns:80px 80px;gap:8px}'
         b'.grid img{display:block}</style>')


def png(color):
    stream = BytesIO()
    Image.new('RGB', (80, 48), color).save(stream, 'PNG')
    return stream.getvalue(), 'image/png'


def page(mode):
    content = ''.join(f'<img src="/image{i}.png" width="80" height="48" alt="Base image {i}">'
                      for i in range(4))
    if mode == 'grid':
        icon = ('<a href="/target"><img src="/icon.svg" height="16" '
                'alt="Linked icon"> Open icon target</a>')
        body = STYLE + b'<h1>Paired image layout</h1><div class="grid">' + content.encode() + icon.encode() + b'</div>'
    else:
        icon = ('<nav><a href="/target"><img src="/icon.svg" height="16" '
                'alt="Linked icon"> Open icon target</a></nav>')
        table = '<table><tbody>' + ''.join(f'<tr><td>{item}</td></tr>' for item in
                  (f'<img src="/image{i}.png" width="80" height="48" alt="Base image {i}">'
                   for i in range(4))) + f'<tr><td>{icon}</td></tr></tbody></table>'
        body = (b'<!doctype html><meta charset="utf-8"><h1>Multicolumn image layout</h1>' +
                table.encode() +
                b'<ul style="width:520px;columns:2;column-gap:20px;font-size:16px">' +
                b''.join(f'<li>Column marker {i:02d}</li>'.encode() for i in range(12)) + b'</ul>')
    return body + b'<p>End of icon test</p>'


def pages():
    output = {'/grid': page('grid'), '/columns': page('columns'),
              '/target': b'<h1>Icon destination</h1>', '/icon.svg': ICON}
    output.update({f'/image{i}.png': png(color) for i, color in enumerate(COLORS)})
    return output


SCRIPT = '''TBDEBUG 1
ON_FAILURE_SHOT failure
OPEN {base}/grid
WAIT COMPLETE 18000
ASSERT_VISIBLE "Paired image layout"
ASSERT_ABSENT "Linked icon"
ASSERT_VISIBLE "Open icon target"
ASSERT_VISIBLE "End of icon test"
SHOT grid
CLICK_TEXT "Open icon target"
WAIT TEXT 10000 "Icon destination"
BACK
WAIT COMPLETE 18000
SHOT grid_back
OPEN {base}/columns
WAIT COMPLETE 18000
ASSERT_VISIBLE "Multicolumn image layout"
ASSERT_ABSENT "Linked icon"
ASSERT_VISIBLE "Column marker 11"
SHOT columns
CLICK_TEXT "Open icon target"
WAIT TEXT 10000 "Icon destination"
BACK
WAIT COMPLETE 18000
SHOT columns_back
EXIT
'''


def assess(_log, result):
    def frame(label):
        with Image.open(next(result.glob(f'*-{label}.bmp'))) as image:
            return image.convert('RGB').crop((24, 100, 998, 696))
    for name in ('grid', 'columns'):
        before, back = frame(name), frame(name + '_back')
        assert ImageChops.difference(before, back).getbbox() is None, name
        pixels = list(before.getdata())
        for color in COLORS:
            assert pixels.count(color) == 80 * 48, (name, color, pixels.count(color))
        assert pixels.count((163, 31, 199)) == 24 * 16, (name, pixels.count((163, 31, 199)))
    print('PASS ordinary-anchor and nav icon pixels, one source fetch per page, link navigation and Back')


def run(exe, guest):
    assets = pages()
    hits = Counter({'/grid': 1, '/columns': 1, '/target': 2, '/icon.svg': 2})
    hits.update({f'/image{i}.png': 2 for i in range(4)})
    execute(exe, guest, assets, SCRIPT, hits, assess, 'packed-navigation-icons')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('exe', type=Path)
    parser.add_argument('--guest', action='store_true')
    args = parser.parse_args()
    run(args.exe, args.guest)
