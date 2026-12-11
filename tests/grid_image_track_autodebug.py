"""Raster cover codec parity and browser tests for a definite Grid image row."""
import argparse
from collections import Counter
from pathlib import Path
import re
import subprocess
import tempfile

from PIL import Image, ImageChops
from block_padding_autodebug import color_box
from png_adam7_reference import png
from table_row_boundaries_autodebug import ROOT, execute

COLORS=((217,48,53),(42,179,81),(38,119,222),(169,56,198))


def stripes(x,y):
    return COLORS[x//30]


PNG=png(120,60,2,8,stripes,False)


def codecs(exe):
    with tempfile.TemporaryDirectory(dir=ROOT/'build',prefix='tb-raster-cover-') as d:
        temp=Path(d)
        def render(body,kind,width,height,cover=False,position=None):
            src=temp/f'input.{kind}'
            dst=temp/'out.ppm'
            src.write_bytes(body)
            flags = ['--cover'] if cover else []
            if isinstance(position,int):
                flags.append(f'--position-code={position:08x}')
            elif position is not None:
                flags.append(f'--position={position[0]},{position[1]}')
            subprocess.run([exe,src,dst,f'--{kind}',f'{width}x{height}','--bg=fafbfc',*flags],check=True,capture_output=True)
            with Image.open(dst) as im:
                return im.convert('RGB')
        for interlace in (False,True):
            body=png(120,60,2,8,stripes,interlace)
            for x, position in ((30, None), (0, (0, 500)), (52, (875, 500)), (60, (1000, 0))):
                cropped=png(60,60,2,8,lambda px,y:stripes(px+x,y),False)
                for w in (19,30,60,104,120):
                    actual=render(body,'png',w,w,True,position)
                    want=render(cropped,'png',w,w)
                    assert not ImageChops.difference(actual,want).getbbox(),(interlace,w,position)
            for scale in (1,2):
                visible=png(60,50,2,8,lambda x,y:stripes(x+15,y),False)
                want=Image.new('RGB',(60*scale,60*scale),(250,251,252))
                want.paste(render(visible,'png',60*scale,50*scale),(0,10*scale))
                position=((0xa000+10*scale)<<16)|(0xa000-15*scale)
                actual=render(body,'png',60*scale,60*scale,True,position)
                assert not ImageChops.difference(actual,want).getbbox(),(interlace,scale)
            # The 60 px negative free space converts -25% to a 15 px
            # positive shift. A 125% position clips the right edge instead.
            for x,position,start in ((15,0x5f06,0),(0,0x64e2,75)):
                want=Image.new('RGB',(60,60),(250,251,252))
                want.paste(render(png(45,60,2,8,lambda px,y:stripes(px+start,y),False),
                                  'png',45,60),(x,0))
                actual=render(body,'png',60,60,True,(501<<16)|position)
                assert not ImageChops.difference(actual,want).getbbox(),(interlace,position)
        for kind in ('gif','jpeg'):
            # Tall image exercises the other crop axis. Exact expected pixels
            # come from the same image decoded without cover at identity size.
            from io import BytesIO
            buf=BytesIO()
            im=Image.new('RGB',(60,120)); im.putdata([COLORS[y//30] for y in range(120) for _ in range(60)])
            im.save(buf,format=kind.upper(),quality=93,interlace=True)
            full=render(buf.getvalue(),kind,60,120)
            for y,position in ((0,(500,0)),(30,None),(60,(500,1000))):
                want=full.crop((0,y,60,y+60))
                got=render(buf.getvalue(),kind,60,60,True,position)
                assert not ImageChops.difference(want,got).getbbox(),(kind,position)
            want=Image.new('RGB',(60,60),(250,251,252))
            want.paste(full.crop((0,62,57,120)),(3,0))
            got=render(buf.getvalue(),kind,60,60,True,0xe002a003)
            assert not ImageChops.difference(want,got).getbbox(),kind
        # Opaque no-cover calls retain the old aspect/explicit-fill rules.
        assert render(PNG,'png',60,0,True).size==(60,30)
        print('PASS center and biased crops PNG/Adam7 native, downscale and expansion; length clips and matte across PNG/Adam7/GIF/JPEG; auto-height fallback')


CSS='''<!doctype html><meta charset=utf-8><style>
div {font-size:16px;line-height:24px;margin:0}
img {display:block;width:60px}
.cover {height:60px;object-fit:cover}
.fill {height:60px}
.grid {display:grid;grid-template-rows:var(--rows);--rows:max-content 60px 1fr}
.grid img {height:100%;object-fit:var(--fit, cover)}
</style>'''


def page(body):
    return (CSS+body).encode('ascii')


PAGES = {
    '/shape.png':(PNG,'image/png'),
    '/direct':page('<div>Cover example</div><img class=cover src=/shape.png alt=Cover>'
                   '<div>Fill example</div><img class=fill src=/shape.png alt=Fill>'
                   '<div><a href=/next>Open reader destination</a></div>'),
    '/grid':page('<div class=grid><div>Grid title</div><div style="display:none">Not a grid item</div>'
                 '<img src=/shape.png alt=Placed><div>Grid body</div><div>Grid footer</div></div>'),
    '/fallback':page('<div class=grid><div>Fallback title</div><img src=/shape.png alt=Natural>'
                     '<div>Fallback body</div><div style="grid-row:4">Explicit placement</div></div>'),
    '/next':b'<!doctype html><p>Reading destination</p>',
}
SCRIPT='''TBDEBUG 1
ON_FAILURE_SHOT unavailable
OPEN {base}/direct
WAIT COMPLETE 15000
ASSERT_VISIBLE "Cover example"
ASSERT_VISIBLE "Fill example"
ASSERT_VISIBLE "Open reader destination"
SHOT direct
CLICK_TEXT "Open reader destination"
WAIT COMPLETE 15000
ASSERT_VISIBLE "Reading destination"
BACK
WAIT COMPLETE 15000
ASSERT_VISIBLE "Cover example"
SHOT back
OPEN {base}/grid
WAIT COMPLETE 15000
ASSERT_ABSENT "Not a grid item"
ASSERT_VISIBLE "Grid title"
ASSERT_VISIBLE "Grid body"
SHOT grid
OPEN {base}/fallback
WAIT COMPLETE 15000
ASSERT_VISIBLE "Fallback title"
ASSERT_VISIBLE "Fallback body"
SHOT fallback
EXIT
'''


def assess(log, result, baseline):
    def pic(name):
        with Image.open(next(result.glob(f'*-{name}.bmp'))) as im:
            return im.convert('RGB').crop((32,98,820,620))
    def rect(im,index):
        return color_box(im,'#%02x%02x%02x' % COLORS[index])
    direct, grid, fallback=map(pic,('direct','grid','fallback'))
    assert not ImageChops.difference(direct,pic('back')).getbbox()
    x,y,x1,y1=rect(direct,0) # red exists in the explicit fill box
    first_color=rect(direct,2)
    print('red extent:',(x,y,x1,y1),'blue extent:',first_color)
    assert (y1-y>60 if baseline else y1-y==60), (y,y1)
    if baseline:
        assert first_color[1]==y and rect(grid,0) and rect(fallback,0)
        assert rect(grid,0)[3]-rect(grid,0)[1]==30
    else:
        assert first_color[1]<y, (first_color,y)
        green=rect(grid,1); blue=rect(grid,2)
        assert green and blue and not rect(grid,0) and not rect(grid,3)
        assert green[2]-green[0]==30 and green[3]-green[1]==60
        assert blue[0]==green[2] and blue[3]-blue[1]==60
        print('cover row extent:',green,blue)
    fallback_red=rect(fallback,0)
    assert fallback_red and fallback_red[3]-fallback_red[1]==30, fallback_red
    assert not re.search(r'(?:native|flow)-fallback',log),log
    print('PASS expected raster regions, shared URL uses distinct fits; Grid fixed image row or deliberate fallback; Back pixels')


if __name__=='__main__':
    cli=argparse.ArgumentParser(description=__doc__)
    cli.add_argument('exe',type=Path)
    cli.add_argument('--guest',action='store_true')
    cli.add_argument('--codecs',action='store_true')
    cli.add_argument('--baseline',action='store_true')
    args=cli.parse_args()
    if args.codecs:
        codecs(args.exe.resolve())
    else:
        execute(args.exe,args.guest,PAGES,SCRIPT,Counter(dict.fromkeys(PAGES,1)) + Counter({'/shape.png':2}),
                lambda log,out:assess(log,out,args.baseline),'grid-image-track')
