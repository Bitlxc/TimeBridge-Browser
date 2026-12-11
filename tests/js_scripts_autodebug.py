"""Validate parser-order classic inline scripts in the Win98 reader."""
import argparse
from pathlib import Path

from PIL import Image, ImageChops

from table_row_boundaries_autodebug import ROOT, execute


def page(body):
    return ('<!doctype html><meta charset="utf-8"><title>Inline scripts</title>' + body).encode('ascii')


ORDERED = """<head><meta charset="utf-8"><title>Inline scripts</title><script>
'use strict';
var seen = [document.getElementById('middle') === null && typeof later === 'undefined'];
var savedNode;
var markup = '<p>Hidden script string';
</script></head><body>
<h1>Ordered inline scripts</h1><p id="middle">Middle fallback</p>
<script>
'use strict';
var later = 37;
savedNode = document.getElementById('middle');
seen.push(document.querySelector('#tail') === null && savedNode.textContent === 'Middle fallback');
savedNode.textContent = 'Unpublished middle';
</script>
<p id="tail">Tail fallback</p>
<script></script>
<script>
seen.push(this.later === 37 && savedNode === document.querySelector('#middle'));
seen.push(savedNode.textContent === 'Unpublished middle' && document.getElementById('after') === null);
if (seen.length !== 4 || seen.indexOf(false) !== -1) throw Error('document order');
savedNode.textContent = 'Final middle';
document.getElementById('tail').textContent = 'Final tail';
setTimeout(function(){document.getElementById('after').textContent = 'Late timer success';}, 200);
</script>
<p id="after">Later fallback</p></body>
"""


def capped(extra_bytes=0, extra_scripts=0):
    scripts = ['var total=0;'] + ['++total;'] * 6
    end = "++total; document.getElementById('v').textContent='Eight scripts: '+total;"
    end += '/*' + 'x' * (16384 - len(end) - sum(map(len, scripts)) - 4 + extra_bytes) + '*/'
    scripts.append(end)
    scripts.extend(['++total;'] * extra_scripts)
    return '<p id="v">Capacity fallback</p>' + ''.join(f'<script>{s}</script>' for s in scripts)


PAGES = {
    '/ordered': b'<!doctype html>' + ORDERED.encode('ascii'),
    '/rollback': page("""<p id="v">Rollback fallback</p><p id="timer">Idle fallback</p>
<script>
var v=document.getElementById('v'); v.textContent='Leaked write';
setTimeout(function(){document.getElementById('timer').textContent='Leaked timer';},100);
</script><script>throw Error('abort the staged batch');</script>"""),
    '/capacity': page(capped()),
    '/too-many': page(capped(extra_bytes=-8, extra_scripts=1)),
    '/too-large': page(capped(extra_bytes=1)),
    '/external': page("""<p id="v">External fallback</p>
<script>document.getElementById('v').textContent='Leaked write';</script>
<script src="/unsupported.js"></script>"""),
    '/inert-title': b'<!doctype html><meta charset="utf-8"><head><title><script>'
                    b'var unexpected=1;</script></title></head><p id="v">Title fallback</p>'
                    b'<script>document.getElementById("v").textContent="Inert text ran";</script>',
    '/plain': page('<h1>Independent plain document</h1>'),
}

SCRIPT = """TBDEBUG 1
ON_FAILURE_SHOT failure
OPEN {base}/ordered
WAIT COMPLETE 15000
WAIT TEXT 4500 "Late timer success"
ASSERT_VISIBLE "Final middle"
ASSERT_VISIBLE "Final tail"
ASSERT_ABSENT "Unpublished middle"
ASSERT_ABSENT "Hidden script string"
SHOT ordered
OPEN {base}/rollback
WAIT COMPLETE 15000
ASSERT_VISIBLE "Rollback fallback"
ASSERT_VISIBLE "Idle fallback"
ASSERT_ABSENT "Leaked write"
SHOT rollback
OPEN {base}/capacity
WAIT COMPLETE 15000
ASSERT_VISIBLE "Eight scripts: 7"
OPEN {base}/too-many
WAIT COMPLETE 15000
ASSERT_VISIBLE "Capacity fallback"
ASSERT_ABSENT "Eight scripts: 7"
OPEN {base}/too-large
WAIT COMPLETE 15000
ASSERT_VISIBLE "Capacity fallback"
ASSERT_ABSENT "Eight scripts: 7"
OPEN {base}/inert-title
WAIT COMPLETE 15000
ASSERT_VISIBLE "Title fallback"
ASSERT_ABSENT "Inert text ran"
OPEN {base}/external
WAIT COMPLETE 15000
ASSERT_VISIBLE "External fallback"
ASSERT_ABSENT "Leaked write"
OPEN {base}/plain
WAIT COMPLETE 15000
ASSERT_VISIBLE "Independent plain document"
BACK
WAIT COMPLETE 15000
ASSERT_VISIBLE "External fallback"
ASSERT_ABSENT "Leaked timer"
EXIT
"""

BASELINE = """TBDEBUG 1
OPEN {base}/ordered
WAIT COMPLETE 15000
ASSERT_VISIBLE "Middle fallback"
ASSERT_VISIBLE "Tail fallback"
ASSERT_VISIBLE "Later fallback"
ASSERT_ABSENT "Final middle"
ASSERT_ABSENT "Late timer success"
SHOT baseline
EXIT
"""


def check_render(result, platform):
    for name in ('ordered', 'rollback'):
        with Image.open(next(result.glob(f'*-{name}.bmp'))) as shot:
            assert shot.size == (1024, 768)
            crop = shot.convert('RGB').crop((32, 110, 600, 300))
            assert ImageChops.difference(crop, Image.new('RGB', crop.size, crop.getpixel((0, 0)))).getbbox()
    print('PASS: source order, strict globals, slot visibility, late timer, rollback, bounds and static navigation')
    with Image.open(next(result.glob('*-ordered.bmp'))) as shot:
        shot.save(ROOT / 'output' / f'inline-scripts-{platform}.png')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('exe', type=Path)
    parser.add_argument('--guest', action='store_true')
    parser.add_argument('--baseline', action='store_true')
    args = parser.parse_args()
    if args.baseline:
        execute(args.exe, args.guest, {'/ordered': PAGES['/ordered']}, BASELINE, {'/ordered': 1},
                lambda *unused: print('BASELINE: all three original text slots retained; second script unsupported'),
                'js-script-order-baseline')
    else:
        platform = 'win98' if args.guest else 'desktop'
        execute(args.exe, args.guest, PAGES, SCRIPT, dict.fromkeys(PAGES, 1),
                lambda _log, result: check_render(result, platform), 'js-script-order')


if __name__ == '__main__':
    main()
