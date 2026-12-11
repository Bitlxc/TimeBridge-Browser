"""Verify adaptive CSS Grid using the same bounded lanes as regular page layout."""
import argparse
from pathlib import Path
import re

from PIL import Image, ImageChops
from axis_padding_autodebug import probes
from block_padding_autodebug import color_box
from table_row_boundaries_autodebug import execute

STYLE = '''<!doctype html><meta charset=utf-8><style>
div {font-size:16px;line-height:24px;margin:0}
.shell {width:701px;padding:0 0 0 35px}
.cards {display:grid;width:501px;grid-template-columns:repeat(auto-fill,minmax(160px,1fr));
        grid-gap:9px 10px;padding:12px 0 17px;background:#cee5d4}
.fit {grid-template-columns:repeat(auto-fit,minmax(160px,1fr))}
.one {width:329px}
.two {width:330px}
.over {width:670px;grid-template-columns:repeat(auto-fill,minmax(120px,1fr))}
.a {background:#ebbaa5}.b {background:#b7d9f1}.c {background:#eed992}
</style>'''


def page(kind, cards):
    return (STYLE + f'<div class=shell><div class="cards {kind}">'
            + ''.join(f'<div class={cls}>{fragment}</div>' for cls, fragment in cards)
            + '</div><div>Below the cards</div></div>').encode('ascii')


CARDS = [('a','Card alpha'),('b','Card beta'),('c','<a href=/next>Card gamma</a><br>Third track tail'),('b','Next row')]
SHORT = [('a','Card alpha'),('b','Card beta')]
CASES = {
    'three': (page('', CARDS), ('Card alpha','Card beta','Card gamma','Third track tail','Next row','Below the cards')),
    'fill': (page('', SHORT), ('Card alpha','Card beta','Below the cards')),
    'fit': (page('fit', SHORT), ('Card alpha','Card beta','Below the cards')),
    'one': (page('one', SHORT), ('Card alpha','Card beta','Below the cards')),
    'two': (page('two', SHORT), ('Card alpha','Card beta','Below the cards')),
    'over': (page('over', SHORT), ('Card alpha','Card beta','Below the cards')),
}


def script():
    out = 'TBDEBUG 1\nON_FAILURE_SHOT unavailable\n'
    for mode,(_,labels) in CASES.items():
        out += f'OPEN {{base}}/{mode}\nWAIT COMPLETE 15000\nLOG {mode}\n'+probes(labels)+f'SHOT {mode}\n'
        if mode=='three':
            out += ('CLICK_TEXT "Card gamma"\nWAIT COMPLETE 15000\nASSERT_VISIBLE "Reading destination"\n'
                    'BACK\nWAIT COMPLETE 15000\nLOG returned\n'+probes(labels)+'SHOT returned\n'
                    'DRAG_READER 45 16 510 47\nASSERT_SELECTED "Card beta"\nASSERT_SELECTED "Third track tail"\n')
    return out+'EXIT\n'


def assess(log, result):
    match = re.compile(r'layout-probe (.*?) rows=\d+ pending=0 top=0 line=\d+ x=(\d+) y=(\d+) visible=1')
    assert not re.search(r'(?:flow|native)-fallback',log),log
    segments = dict(zip(('three','returned','fill','fit','one','two','over'),re.split(r'\d+ ms step \d+ (?:three|returned|fill|fit|one|two|over) line \d+\n', log)[1:]))
    anchors = {case:{name:(int(x),int(y)) for name,x,y in match.findall(segment)} for case,segment in segments.items()}
    print(anchors)
    assert set(anchors)=={'three','returned','fill','fit','one','two','over'}
    three=anchors['three']
    assert three['Card alpha'][1]==three['Card beta'][1]==three['Card gamma'][1]==12
    assert three['Card beta'][0]-three['Card alpha'][0]==three['Card gamma'][0]-three['Card beta'][0]==170
    third_bottom=three['Third track tail'][1]+24+9
    assert three['Next row']==(three['Card alpha'][0],third_bottom)
    assert three['Below the cards'][1]==third_bottom+24+17
    assert all(anchors['returned'].get(name)==point for name,point in three.items() if name!='Reading destination')
    first=lambda mode:anchors[mode]['Card alpha']
    second=lambda mode:anchors[mode]['Card beta']
    assert second('fill')==(first('fill')[0]+170,12)
    assert second('fit')==(first('fit')[0]+255,12)
    assert second('two')==(first('two')[0]+170,12)
    assert second('one')==(first('one')[0],12+24+9)
    assert second('over')[0]==first('over')[0] and second('over')[1]>first('over')[1]
    def screenshot(mode):
        with Image.open(next(result.glob(f'*-{mode}.bmp'))) as im:
            return im.convert('RGB').crop((32,102,823,435))
    assert not ImageChops.difference(screenshot('three'),screenshot('returned')).getbbox()
    for mode, width in [('fill',160),('fit',245),('one',329),('two',160)]:
        r=color_box(screenshot(mode),'#ebbaa5')
        assert r and r[2]-r[0]==width,(mode,r)
    print('PASS track count and gap thresholds, three-lane row height, fit/fill pixels, fallback, click and Back')


if __name__=='__main__':
    cli=argparse.ArgumentParser(description=__doc__)
    cli.add_argument('exe',type=Path)
    cli.add_argument('--guest',action='store_true')
    args=cli.parse_args()
    pages={f'/{k}':body for k,(body,_) in CASES.items()}
    pages['/next']=b'<!doctype html><p>Reading destination</p>'
    execute(args.exe,args.guest,pages,script(),dict.fromkeys(pages,1),assess,'grid-auto-repeat')
