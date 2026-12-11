"""Win98 browser Adam7 pixels, ordinary PNG parity and Back."""
import argparse
from pathlib import Path
from PIL import Image,ImageChops
from png_adam7_reference import png,pattern,expected
from table_row_boundaries_autodebug import execute

SPECS=((32,32,6,8,32,32),(33,19,3,4,33,19),(17,21,0,16,17,21),(63,47,6,8,32,24))
LABELS=('Alpha replacement','Palette replacement','Gray replacement','Scaled replacement')


def pages():
    assets={}
    expected_images=[]
    for mode in ('inter','plain'):
        html='<h1>PNG sample comparison</h1>'
        for i,(w,h,kind,depth,dw,dh) in enumerate(SPECS):
            sample,extra=pattern(kind,depth)
            if depth==16:
                sample=lambda x,y:((31*x+43*y+17)%256*257,)
            elif kind==6:
                old=sample
                sample=lambda x,y,old=old: (51,147,212,255) if (x,y)==(0,0) else old(x,y)
            data=png(w,h,kind,depth,sample,mode=='inter',extra)
            path=f'/{mode}{i}.png'
            assets[path]=(data,'image/png')
            html+=f'<img src="{path}" width="{dw}" height="{dh}" alt="{LABELS[i]}">'
            if mode=='inter' and (w,h)==(dw,dh):
                if depth==16:
                    ref=Image.new('RGB',(w,h));ref.putdata([((31*x+43*y+17)%256,)*3 for y in range(h) for x in range(w)])
                else:
                    ref=expected(data)
                expected_images.append(ref)
        assets['/'+mode]=(html+'<p>After four pictures</p>').encode('ascii')
    return assets,expected_images


def script(baseline):
    check='ASSERT_VISIBLE' if baseline else 'ASSERT_ABSENT'
    labels='\n'.join(f'{check} "{label}"' for label in LABELS)
    return f'''TBDEBUG 1
ON_FAILURE_SHOT failure
OPEN {{base}}/inter
WAIT COMPLETE 16000
ASSERT_VISIBLE "After four pictures"
{labels}
SHOT inter
OPEN {{base}}/plain
WAIT COMPLETE 16000
ASSERT_VISIBLE "After four pictures"
'''+'\n'.join(f'ASSERT_ABSENT "{label}"' for label in LABELS)+f'''
SHOT plain
BACK
WAIT COMPLETE 16000
ASSERT_VISIBLE "After four pictures"
{labels}
SHOT returned
EXIT
'''


def assess(log,result,baseline,refs):
    def frame(label):
        with Image.open(next(result.glob(f'*-{label}.bmp'))) as im:
            return im.convert('RGB').crop((24,100,998,696))
    inter,plain,returned=map(frame,('inter','plain','returned'))
    assert not ImageChops.difference(inter,returned).getbbox()
    assert bool(ImageChops.difference(inter,plain).getbbox())==baseline
    for ref in refs:
        first=ref.getpixel((1,0))
        def find(shot):
            for idx,pixel in enumerate(shot.getdata()):
                if pixel!=first:
                    continue
                x,y=idx%shot.width-1,idx//shot.width
                if x<0 or x+ref.width>shot.width or y+ref.height>shot.height:
                    continue
                if not ImageChops.difference(ref,shot.crop((x,y,x+ref.width,y+ref.height))).getbbox():
                    return x,y
        point=find(plain)
        assert point is not None,ref.size
        assert (find(inter)==point)==(not baseline),ref.size
        print('Exact source pixels',ref.size,point)
    print('PASS: Adam7 and ordinary PNG', 'old fallback' if baseline else 'identical pixels', 'and Back')


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('exe',type=Path);p.add_argument('--guest',action='store_true');p.add_argument('--baseline',action='store_true')
    a=p.parse_args();assets,refs=pages()
    execute(a.exe,a.guest,assets,script(a.baseline),dict.fromkeys(assets,1),
            lambda log,result:assess(log,result,a.baseline,refs),'adam7')
