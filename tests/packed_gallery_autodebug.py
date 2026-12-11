"""Dense small-image storage under the original four full surfaces."""
import argparse
from io import BytesIO
from pathlib import Path
from PIL import Image,ImageChops
from table_row_boundaries_autodebug import execute

SMALL=[(27+i*7,149+i*3,213-i*5) for i in range(20)]
LARGE=[(90,48,180),(211,102,31),(39,164,97),(185,42,81)]

def asset(color,size):
    out=BytesIO();Image.new('RGB',size,color).save(out,'PNG');return out.getvalue(),'image/png'


def pages(dense=False):
    result={f'/s{i}.png':asset(color,(32,32)) for i,color in enumerate(SMALL)}
    result.update({f'/l{i}.png':asset(color,(80,64)) for i,color in enumerate(LARGE)})
    result['/oversize.png']=(result['/s0.png'][0].ljust(32769,b'\0'),'image/png')
    def small(i,label=None):
        return f'<img src="/s{i}.png" width="32" height="32" alt="{label or f"Small fallback {i:02d}"}">'
    # Primary illustrations are intentionally later in the source. Preserve
    # their four slots while retrieving the earliest small pictures.
    body='<h1>Gallery top</h1>'+('' if dense else '<br>').join(['<a href="/target">'+small(0)+'</a>',*(small(i) for i in range(1,8)),
      '<img src="/oversize.png" width="32" height="32" alt="Oversize fallback">',*(small(i) for i in range(8,15)),
      small(0,'Repeated first picture'),*(small(i) for i in range(15,20))])
    body+='<h2>Large image group</h2>'+''.join(f'<img src="/l{i}.png" width="80" height="64" alt="Large fallback {i}">' for i in range(4))
    result['/gallery']=(body+'<p>Gallery end</p>').encode('ascii')
    result['/target']=b'<h1>Small image destination</h1>'
    return result


def script(old):
    checks='\n'.join(f'ASSERT_{"TEXT" if old else "ABSENT"} "Small fallback {i:02d}"' for i in range(15))
    target='CLICK_TEXT "Small fallback 00"' if old else 'CLICK_READER 10 98'
    return f'''TBDEBUG 1
ON_FAILURE_SHOT failure
OPEN {{base}}/gallery
WAIT COMPLETE 18000
LOG gallery
ASSERT_VISIBLE "Gallery top"
{checks}
ASSERT_TEXT "Oversize fallback"
ASSERT_TEXT "Small fallback 15"
ASSERT_{'TEXT' if old else 'ABSENT'} "Repeated first picture"
SHOT before
{target}
WAIT COMPLETE 10000
ASSERT_VISIBLE "Small image destination"
BACK
WAIT COMPLETE 18000
ASSERT_VISIBLE "Gallery top"
SHOT returned
JUMP "Large image group"
ASSERT_VISIBLE "Large image group"
ASSERT_VISIBLE "Gallery end"
SHOT lower
EXIT
'''


def assess(log,result,old,dense=False):
    assert 'native-fallback' not in log and 'flow-fallback' not in log,log
    def frame(name):
        with Image.open(next(result.glob(f'*-{name}.bmp'))) as im:
            return im.convert('RGB').crop((24,100,998,696))
    before,back,lower=map(frame,('before','returned','lower'))
    assert not ImageChops.difference(before,back).getbbox()
    def count(im,color):return sum(p==color for p in im.getdata())
    for color in LARGE:assert count(lower,color)==80*64,color
    for i,color in enumerate(SMALL[:10]):
        assert count(before,color)==(0 if old else 2048 if dense and i==0 else 1024),i
    if dense:
        first={}
        for pos,color in enumerate(before.getdata()):
            if color in SMALL[:8]:first.setdefault(color,(pos%before.width,pos//before.width))
        assert len(first)==8 and len({p[1] for p in first.values()})==1,first
        assert [first[c][0]-first[SMALL[0]][0] for c in SMALL[:8]]==list(range(0,256,32)),first
    if not old:
        assert 'SMALL summary: attempts=16 decoded=15 visible=16' in log,log
        assert 'Response exceeds size limit' in log,log
    print('PASS: all four large images, small pixels, byte/request limits, image-link and Back')


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('exe',type=Path);p.add_argument('--guest',action='store_true');p.add_argument('--baseline',action='store_true');p.add_argument('--dense',action='store_true');a=p.parse_args()
    if a.dense and a.baseline:p.error('--dense expects the inline layout')
    hits={'/gallery':1,'/target':1,**{f'/l{i}.png':1 for i in range(4)}}
    if not a.baseline:hits.update({'/oversize.png':1,**{f'/s{i}.png':1 for i in range(15)}})
    execute(a.exe,a.guest,pages(a.dense),script(a.baseline),hits,lambda log,result:assess(log,result,a.baseline,a.dense),'packed-gallery')
