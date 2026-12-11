"""Align peer card tails without changing image tracks, source order or hit testing."""
import argparse
from collections import Counter
from pathlib import Path
import re

from PIL import Image, ImageChops
from axis_padding_autodebug import probes
from block_padding_autodebug import color_box
from grid_image_track_autodebug import PNG
from table_row_boundaries_autodebug import execute

STYLE = '''<!doctype html><meta charset=utf-8><style>
div {font-size:16px;line-height:24px;margin:0}
.deck {display:grid;width:430px;grid-template-columns:180px 180px;gap:12px 20px}
.card {display:grid;grid-template-rows:max-content 60px 1fr}
.card img {display:block;width:60px;height:100%;object-fit:cover}
.alpha {background:#ebbaa5}.beta {background:#b7d9f1}.gamma {background:#eed992}
.solo {background:#c5a9df}.label {background:#bdd9ad}
.start {align-items:start}.center {align-items:center}.narrow {width:90px}
.reverse .beta {order:-1}
.three {width:540px;grid-template-columns:repeat(auto-fill,minmax(160px,1fr))}
</style>'''


def card(mode, name, cls, headings=1, body=1, tail=True):
    return (f'<div class="card {cls}"><div class=label>{name} title' + '<br>Longer title'*(headings-1)
            + f'</div><img src=/{mode}.png alt="{name} picture"><div>{name} body' + '<br>Longer body'*(body-1)
            + ('</div><div><a href=/next>Alpha footer</a></div>' if name == 'Alpha' and tail
               else f'</div><div>{name} footer</div>' if tail else '</div>') + '</div>')


def page(mode):
    return (STYLE + f'<div class="deck {mode}">'
            + card(mode, 'Alpha', 'alpha') + card(mode, 'Beta', 'beta', 2, 3)
            + (card(mode, 'Gamma', 'gamma', 1, 2, tail=False) if mode=='three' else '')
            + (card(mode, 'Solo', 'solo') if mode in ('main', 'three') else '')
            + '</div><div>After deck</div>').encode('ascii')


MODES = ('main', 'start', 'center', 'reverse', 'three', 'narrow')
LABELS = ('Alpha title', 'Alpha body', 'Alpha footer', 'Beta title', 'Beta body', 'Beta footer', 'After deck')


def labels(mode):
    return LABELS + (('Gamma title', 'Gamma body') if mode=='three' else ()) + (
        ('Solo title', 'Solo footer') if mode in ('main', 'three') else ())


def script():
    out = 'TBDEBUG 1\nON_FAILURE_SHOT unavailable\n'
    for mode in MODES:
        out += f'OPEN {{base}}/{mode}\nWAIT COMPLETE 15000\nLOG {mode}\n'+probes(labels(mode))+f'SHOT {mode}\n'
        if mode=='main':
            out += ('CLICK_READER 20 146\nASSERT_VISIBLE "Alpha title"\n'
                    'DRAG_READER 2 86 270 166\nASSERT_SELECTED "Alpha footer"\n'
                    'CLICK_TEXT "Alpha footer"\nWAIT COMPLETE 15000\nASSERT_VISIBLE "Reading destination"\n'
                    'BACK\nWAIT COMPLETE 15000\nLOG returned\n'+probes(labels(mode))+'SHOT returned\n')
    return out+'EXIT\n'


def assess(log, result, baseline):
    regex = re.compile(r'layout-probe (.*?) rows=\d+ pending=0 top=0 line=\d+ x=(-?\d+) y=(-?\d+) visible=1')
    assert not re.search(r'(?:flow|native)-fallback', log), log
    parts = re.split(r'^\d+ ms step \d+ (main|returned|start|center|reverse|three|narrow) line \d+\n',log,flags=re.M)
    coords = {mode:{name:(int(x),int(y)) for name,x,y in regex.findall(txt) if name!='Reading destination'}
              for mode,txt in zip(parts[1::2],parts[2::2])}
    print('Card anchors:',coords,flush=True)
    assert coords['main']==coords['returned']
    for mode in MODES:
        c=coords[mode]
        assert set(c)==set(labels(mode)),(mode,c)
        if mode=='narrow':
            assert c['Alpha title'][0]==c['Beta title'][0] and c['Beta title'][1]>c['Alpha footer'][1]
            continue
        side=-1 if mode=='reverse' else 1
        assert side*(c['Beta title'][0]-c['Alpha title'][0])>0,(mode,c)
        if mode != 'center':
            assert c['Beta title'][1]==c['Alpha title'][1],(mode,c)
            assert c['Beta body'][1]-c['Alpha body'][1]==24,(mode,c)
        delta=c['Beta footer'][1]-c['Alpha footer'][1]
        expected=72 if baseline or mode=='start' else 0
        if mode=='center':
            expected=36
        assert delta==expected,(mode,delta,c)
        if mode in ('main','three'):
            assert c['Solo footer'][1]-c['Solo title'][1]==108,(mode,c)
            assert c['Solo title'][1]-c['Beta footer'][1]==36,(mode,c)
    def shot(name):
        with Image.open(next(result.glob(f'*-{name}.bmp'))) as frame:
            return frame.convert('RGB').crop((32,98,840,550))
    a,b=shot('main'),shot('returned')
    assert not ImageChops.difference(a,b).getbbox()
    for mode in ('main','start','reverse','three'):
        im=shot(mode)
        a,b=(color_box(im,color) for color in ('#ebbaa5','#b7d9f1'))
        assert a and b,(mode,a,b)
        head_a=color_box(im.crop((a[0],0,a[2],a[1])),'#bdd9ad')
        head_b=color_box(im.crop((b[0],0,b[2],b[1])),'#bdd9ad')
        assert head_a and head_a[3]-head_a[1]==24,(mode,head_a)
        assert head_b and head_b[3]-head_b[1]==48,(mode,head_b)
        print('Card surfaces:',mode,a,b,flush=True)
        assert b[3]-a[3]==(72 if baseline or mode=='start' else 0),(mode,a,b)
        if mode=='three':
            gamma=color_box(im,'#eed992')
            assert gamma and b[3]-gamma[3]==(72 if baseline else 0),(gamma,b)
    print('PASS natural/fill/center/narrow layouts, reversed and third tracks, no-tail paint, hit, selection and Back')


def compare_mdn(before, after):
    def read(path):
        with Image.open(path) as im:
            assert im.size == (1024, 768), im.size
            return im.convert('RGB')

    def footer(im):
        # Dense charcoal pixels identify the footer, not neighboring glyphs.
        pixels = im.load()
        ys = [y for y in range(363, 581)
              if sum(pixels[x, y] == (51, 51, 51) for x in range(524, 815, 4)) > 34]
        assert ys and ys == list(range(ys[0], ys[-1] + 1)), ys
        return ys[0], ys[-1] + 1

    old, new = map(read, (before, after))
    a, b = footer(old), footer(new)
    assert a[1] - a[0] == b[1] - b[0] == 45 and b[0] > a[0], (a, b)
    assert not ImageChops.difference(old.crop((522, a[0], 816, a[1])),
                                     new.crop((522, b[0], 816, b[1]))).getbbox()
    for rect in ((209, 108, 502, 688), (522, 108, 816, a[0]), (522, b[1], 816, 688)):
        assert not ImageChops.difference(old.crop(rect), new.crop(rect)).getbbox(), rect
    print(f'PASS MDN original: footer {a} -> {b}, same pixels; both JPEGs and next row unchanged')


if __name__=='__main__':
    cli=argparse.ArgumentParser(description=__doc__)
    cli.add_argument('exe',type=Path,nargs='?')
    cli.add_argument('--guest',action='store_true')
    cli.add_argument('--baseline',action='store_true')
    cli.add_argument('--mdn-compare',type=Path,nargs=2,metavar=('BEFORE','AFTER'))
    args=cli.parse_args()
    if args.mdn_compare:
        compare_mdn(*args.mdn_compare)
        raise SystemExit(0)
    if not args.exe:
        cli.error('an EXE is required unless comparing two MDN screenshots')
    pages={f'/{mode}':page(mode) for mode in MODES}
    pages.update({f'/{mode}.png':(PNG,'image/png') for mode in MODES})
    pages['/next']=b'<!doctype html><p>Reading destination</p>'
    execute(args.exe,args.guest,pages,script(),Counter(dict.fromkeys(pages,1)),
            lambda log,result:assess(log,result,args.baseline),'grid-card-stretch')
