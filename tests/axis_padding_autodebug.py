"""Axis-level padding must surround both tracks, including a shorter final item."""
import argparse
from pathlib import Path
import re

from PIL import Image, ImageChops
from block_padding_autodebug import color_box
from table_row_boundaries_autodebug import Origin, execute

STYLES = b'''<!doctype html><meta charset=utf-8><style>
div {font-size:16px;line-height:24px;margin:0}
.before {margin-bottom:8px}.after {margin-top:8px}
.frame {width:430px;margin:10px 0 13px;padding:16px 0 19px;background:#a5bfd4}
.axis {display:grid;grid-template-columns:180px 180px;gap:18px;margin:6px 0 7px;padding:9px 0 11px;background:#edd899}
.left {padding:4px 0 5px;background:#b0d8b1}.right {padding:6px 0 3px;background:#d5c4f3}
.narrow {width:95px}
.shell {display:grid;width:550px;grid-template-columns:320px 200px;gap:15px;padding:10px 0 12px;background:#bcd7f1}
.child {display:grid;grid-template-columns:140px 140px;gap:9px;margin:5px 0 7px;padding:8px 0 14px;background:#f2dba1}
.cap {margin-bottom:6px}.tail {margin-top:9px}
</style>'''
MAIN = STYLES + b'''<div class=before>Before frame</div><div class=frame><div class=axis>
<div class=left><a href=/next>Tall item</a><br>Tall tail</div><div class=right>Short item</div></div></div>
<div class=after>After frame</div>'''
NARROW = STYLES + b'''<div>Before narrow</div><div class="axis narrow"><div>Narrow A</div><div>Narrow B</div></div><div>After narrow</div>'''
NESTED = STYLES + b'''<div>Before shell</div><div class=shell><div class=slot><div class=cap>Slot caption</div>
<div class=child><div>Inner one<br>Inner tail</div><div>Inner two</div></div><div class=tail>Slot tail</div></div>
<div>Other slot</div></div><div>After shell</div>'''
LABELS = ('Before frame','Tall item','Tall tail','Short item','After frame',
          'Before narrow','Narrow A','Narrow B','After narrow',
          'Before shell','Slot caption','Inner one','Inner tail','Inner two','Slot tail','Other slot','After shell')


def probes(labels):
    return ''.join(f'ASSERT_VISIBLE "{name}"\n' for name in labels)


SCRIPT = ('TBDEBUG 1\nON_FAILURE_SHOT unavailable\nOPEN {base}/main\nWAIT COMPLETE 15000\n' + probes(LABELS[:5]) +
          'SHOT main\nCLICK_READER 18 48\nASSERT_VISIBLE "Tall item"\nCLICK_TEXT "Tall item"\nWAIT COMPLETE 15000\n'
          'ASSERT_VISIBLE "Reading destination"\nBACK\nWAIT COMPLETE 15000\n' + probes(LABELS[:5]) +
          'SHOT back\nOPEN {base}/narrow\nWAIT COMPLETE 15000\n' + probes(LABELS[5:9]) +
          'SHOT narrow\nOPEN {base}/nested\nWAIT COMPLETE 15000\n' + probes(LABELS[9:]) + 'SHOT nested\nEXIT\n')


def assess(log, result, baseline=False):
    rows = re.findall(r'layout-probe (.*?) rows=\d+ pending=0 top=\d+ line=\d+ x=(-?\d+) y=(-?\d+) visible=1', log)
    assert tuple(r[0] for r in rows) == LABELS[:5]+('Tall item','Tall item','Reading destination')+LABELS, rows
    assert rows[:5] == rows[8:13]
    assert not re.search(r'(?:flow|native)-fallback',log), log
    coords = {name: (int(x), int(y)) for name,x,y in rows}
    print('Coordinates:', coords)
    imgs = {}
    for name in ('main','back','narrow','nested'):
        with Image.open(next(result.glob(f'*-{name}.bmp'))) as im:
            imgs[name] = im.convert('RGB').crop((32,106,880,570))
    assert not ImageChops.difference(imgs['main'],imgs['back']).getbbox()
    main_rects = [color_box(imgs['main'],c) for c in ('#a5bfd4','#edd899','#b0d8b1','#d5c4f3')]
    narrow = color_box(imgs['narrow'],'#edd899')
    nested = [color_box(imgs['nested'],c) for c in ('#bcd7f1','#f2dba1')]
    print('Paint:',main_rects,narrow,nested)
    assert all(main_rects[1:]) and narrow and all(nested)
    assert coords['Short item'][0]-coords['Tall item'][0] == 198
    assert coords['Narrow A'][0]==coords['Narrow B'][0]
    assert coords['Inner two'][0]-coords['Inner one'][0] == 149
    assert coords['Other slot'][0]-coords['Slot caption'][0] == 335
    if baseline:
        assert main_rects[0] is None and coords['Tall item'][1]==36 and coords['After frame'][1]==97
        assert coords['Narrow A'][1]==24
        assert coords['Other slot'][1]==24
        print('Reproduced: only individual tracks include their padding')
        return
    assert [coords[n][1] for n in LABELS[:5]] == [0,69,93,71,172]
    outer, axis, left, right = main_rects
    assert outer is not None
    assert axis[1]-outer[1]==16+6 and outer[3]-axis[3]==19+7
    assert left[1]==right[1] and left[1]-axis[1]==9 and axis[3]-left[3]==11
    assert left[3]-left[1]==4+48+5 and right[3]-right[1]==6+24+3
    assert [coords[n][1] for n in LABELS[5:9]] == [0,39,63,105]
    assert narrow[3]-narrow[1]==9+48+11
    assert [coords[n][1] for n in LABELS[9:]] == [0,34,72,96,72,143,34,179]
    assert nested[1][3]-nested[1][1]==8+48+14
    assert nested[0][3]-nested[0][1]==155
    print('PASS: outer and nested axes, asymmetric lanes, width fallback, blank hit and Back pixels')


MULTI_LABELS = ('Before grid','Grid first','Grid tall','Grid tail','Grid second','Grid last','After grid',
                'Flex first','Flex tall','Flex tail','Flex second','Flex last','After flex',
                'Gap before','Gap left','Gap right','Gap after')
MULTI_PAGE = STYLES + b'''<style>
.grid, .wrap{width:396px;padding:12px 0 18px;gap:14px 12px;background:#a5bfd4}
.grid{display:grid;grid-template-columns:180px 180px}
.wrap{display:flex;flex-wrap:wrap}.wrap>div{width:180px;flex-shrink:0}
.stack{display:flex;flex-direction:column;gap:7px;width:396px}
.unpadded{display:grid;grid-template-columns:180px 180px;gap:12px}
</style><div>Before grid</div><div class=grid><div>Grid first</div><div>Grid tall<br>Grid tail</div>
<div>Grid second</div><div>Grid last</div></div><div>After grid</div>
<div class=wrap><div>Flex first</div><div>Flex tall<br>Flex tail</div>
<div>Flex second<br>Flex last</div></div><div>After flex</div>
<div class=stack><div>Gap before</div><div class=unpadded><div>Gap left</div><div>Gap right</div></div><div>Gap after</div></div>'''
MULTI_SCRIPT = ('TBDEBUG 1\nON_FAILURE_SHOT unavailable\nOPEN {base}/multi\nWAIT COMPLETE 15000\n' +
                probes(MULTI_LABELS) + 'SHOT multi\nOPEN about:blank\nBACK\nWAIT COMPLETE 15000\n' +
                probes(MULTI_LABELS) + 'SHOT returned\nEXIT\n')


def multi_assess(log, result):
    rows = re.findall(r'layout-probe (.*?) rows=\d+ pending=0 top=\d+ line=\d+ x=(\d+) y=(\d+) visible=1', log)
    assert tuple(r[0] for r in rows) == MULTI_LABELS*2 and rows[:len(MULTI_LABELS)] == rows[len(MULTI_LABELS):], rows
    xy = {name:(int(x),int(y)) for name,x,y in rows}
    for prefix, top in (('Grid',0),('Flex',140)):
        assert xy[f'{prefix} tall'][0]-xy[f'{prefix} first'][0] == 192
        wrapped=prefix=='Flex'
        assert xy[f'{prefix} last'][0]-xy[f'{prefix} second'][0] == (0 if wrapped else 192)
        assert [xy[k][1] for k in (f'{prefix} first',f'{prefix} tall',f'{prefix} tail',f'{prefix} second',
                                   f'{prefix} last',f'After {prefix.lower()}')] == [top+y for y in (36,36,60,98,122 if wrapped else 98,164 if wrapped else 140)], xy
    assert xy['Gap right'][0]-xy['Gap left'][0]==192
    assert [xy[k][1] for k in ('Gap before','Gap left','Gap right','Gap after')]==[328,359,359,390],xy
    with Image.open(next(result.glob('*-multi.bmp'))) as im, Image.open(next(result.glob('*-returned.bmp'))) as back:
        rect=(32,106,863,520); before=im.convert('RGB').crop(rect)
        assert not ImageChops.difference(before,back.convert('RGB').crop(rect)).getbbox()
        bound=color_box(before,'#a5bfd4')
        mask=[before.getpixel((bound[0]+390,y)) == (165,191,212) for y in range(before.height)]
        ranges=[i for i in range(1,len(mask)) if mask[i]!=mask[i-1]]
        assert len(ranges)==4 and ranges[1]-ranges[0]==116 and ranges[3]-ranges[2]==140 and ranges[2]-ranges[1]==24, ranges
    print('PASS: multi-row Grid and wrapped Flex receive only one outer start/end, preserve row gap and Back')


CACHE_LABELS=('Before cached axis','Cached left','Cached right','After cached axis')
CACHE_SCRIPT=('TBDEBUG 1\nON_FAILURE_SHOT unavailable\nOPEN {base}/axis\nWAIT COMPLETE 15000\n' +
              probes(CACHE_LABELS) + 'SHOT original\nOPEN about:blank\nOPEN {base}/axis\nWAIT COMPLETE 15000\n' +
              probes(CACHE_LABELS) + 'SHOT changed\nEXIT\n')


class AxisOrigin(Origin):
    def do_GET(self):
        self.server.hits[self.path]+=1
        top=5 if self.server.hits[self.path]==1 else 28
        data=STYLES + (f'<style>.cached{{width:360px;background:#a5bfd4;display:grid;'
                       f'grid-template-columns:160px 160px;padding:{top}px 0 11px}}</style>'
                       '<div>Before cached axis</div><div class=cached><div>Cached left</div><div>Cached right</div>'
                       '</div><div>After cached axis</div>').encode('ascii')
        self.send_response(200)
        self.send_header('Content-Type','text/html')
        self.send_header('Content-Length',str(len(data)))
        self.send_header('Cache-Control','no-cache')
        self.end_headers()
        self.wfile.write(data)


def cache_assess(log,result):
    actual=re.findall(r'layout-probe (.*?) rows=\d+ pending=0 top=0 line=\d+ x=\d+ y=(\d+) visible=1',log)
    expected=[(name,str(y)) for coords in ((0,29,29,64),(0,52,52,87)) for name,y in zip(CACHE_LABELS,coords)]
    assert actual==expected,(actual,expected)
    for name,height in (('original',40),('changed',63)):
        with Image.open(next(result.glob(f'*-{name}.bmp'))) as im:
            r=color_box(im.convert('RGB'),'#a5bfd4')
            assert r and r[3]-r[1]==height,(name,r)
    print('PASS: same-source Grid padding revalidation replaces cached lane coordinates and paint bounds')


STREAM_PAGE=(STYLES + b'<style>.stream{width:520px;display:grid;grid-template-columns:240px 240px;'
             b'gap:9px 12px;padding:17px 0 21px;background:#a5bfd4}</style>'
             b'<div class=stream><div>First source track</div><div>Slow tall track' +
             b'<br>Reading content for the tall track'*46 +
             b'</div><div>Late in the grid</div><div>Last second tile</div></div><div>Below the padded axis</div>' +
             b'<div>Reading continues on this page.</div>'*510 + b'<div>End of the stream</div>')
STREAM_SCRIPT='''TBDEBUG 1
ON_FAILURE_SHOT unavailable
OPEN {base}/stream
WAIT FIRST_PAINT 15000
ASSERT_VISIBLE "First source track"
ASSERT_UNLAID "End of the stream"
SHOT prefix
WAIT COMPLETE 15000
JUMP "Late in the grid"
ASSERT_VISIBLE "Late in the grid"
ASSERT_VISIBLE "Last second tile"
ASSERT_VISIBLE "Below the padded axis"
SHOT end
OPEN about:blank
BACK
WAIT COMPLETE 15000
ASSERT_VISIBLE "Below the padded axis"
SHOT recovered
EXIT
'''


def stream_assess(log,result):
    assert re.search(r'First source track .*pending=1 .* y=17 visible=1',log),log
    assert re.search(r'End of the stream .*pending=1 .*line=-1 .*visible=0',log),log
    actual=[(name,int(y)) for name,y in re.findall(r'layout-probe (.*?) rows=\d+ pending=0 top=\d+ line=\d+ x=\d+ y=(-?\d+) visible=1',log)]
    assert actual[0][0]=='Late in the grid' and actual[1][0]=='Last second tile',actual
    assert actual[0][1]==actual[1][1] and actual[2][1]-actual[0][1]==24+21,actual
    assert actual[2]==actual[3],actual
    with (Image.open(next(result.glob('*-prefix.bmp'))) as prefix,
          Image.open(next(result.glob('*-end.bmp'))) as end,
          Image.open(next(result.glob('*-recovered.bmp'))) as recovered):
        top=color_box(prefix.convert('RGB'),'#a5bfd4')
        assert top and top[2]-top[0]==520 and top[1]<146,top
        lower=color_box(end.convert('RGB'),'#a5bfd4')
        assert lower
        rect=(32,102,826,700)
        assert not ImageChops.difference(end.convert('RGB').crop(rect),recovered.convert('RGB').crop(rect)).getbbox()
    print('PASS: leading pad present on first published prefix; trailing pad follows the last track after completion and Back')


if __name__ == '__main__':
    cli=argparse.ArgumentParser(description=__doc__)
    cli.add_argument('exe',type=Path)
    cli.add_argument('--guest',action='store_true')
    modes=cli.add_mutually_exclusive_group()
    modes.add_argument('--baseline',action='store_true')
    modes.add_argument('--multi',action='store_true')
    modes.add_argument('--cache',action='store_true')
    modes.add_argument('--stream',action='store_true')
    args=cli.parse_args()
    if args.multi:
        execute(args.exe,args.guest,{'/multi':MULTI_PAGE},MULTI_SCRIPT,{'/multi':1},multi_assess,'axis-padding-multi')
        raise SystemExit(0)
    if args.cache:
        execute(args.exe,args.guest,{'/axis':b''},CACHE_SCRIPT,{'/axis':2},cache_assess,'axis-padding-cache',origin=AxisOrigin)
        raise SystemExit(0)
    if args.stream:
        execute(args.exe,args.guest,{'/stream':STREAM_PAGE},STREAM_SCRIPT,{'/stream':1},stream_assess,'axis-padding-stream')
        raise SystemExit(0)
    pages={'/main':MAIN,'/narrow':NARROW,'/nested':NESTED,'/next':b'<!doctype html><p>Reading destination</p>'}
    script=SCRIPT.replace('18 48','18 9') if args.baseline else SCRIPT
    execute(args.exe,args.guest,pages,script,{k:1 for k in pages},lambda l,r: assess(l,r,args.baseline),'axis-padding')
