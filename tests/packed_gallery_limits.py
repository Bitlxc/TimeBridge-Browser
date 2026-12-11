"""Capacity, standalone cache lifetime and deadline checks for packed gallery."""
import argparse
from pathlib import Path
import time
from PIL import Image,ImageChops
import table_row_boundaries_autodebug as harness
from packed_gallery_autodebug import asset,SMALL,LARGE


def pages(mode):
    sizes=((608,240),(608,238),(608,238),(608,240)) if mode=='capacity' else ((80,64),)*4
    html='<h1>Capacity gallery</h1>'
    assets={}
    for i in range(8):
        url=f'/s{i}.png';assets[url]=asset(SMALL[i],(32,32))
        html+=(f'<a href="/target"><img src="{url}" width="32" height="32" alt="Small label {i}"></a>' if i==0 else
               f'<img src="{url}" width="32" height="32" alt="Small label {i}">')
    for i,(w,h) in enumerate(sizes):
        url=f'/l{i}.png';assets[url]=asset(LARGE[i],(w,h))
        html+=f'<h2>Large marker {i}</h2><img src="{url}" width="{w}" height="{h}" alt="Large alt {i}">'
    assets['/gallery']=(html+'<p>Capacity end</p>').encode('ascii');assets['/target']=b'<h1>Linked destination</h1>'
    return assets


def script(mode):
    if mode=='cache':
        return '''TBDEBUG 1
ON_FAILURE_SHOT failure
OPEN {base}/s0.png
WAIT COMPLETE 10000
SHOT direct1
OPEN {base}/gallery
WAIT COMPLETE 16000
ASSERT_ABSENT "Small label 0"
ASSERT_ABSENT "Small label 7"
OPEN {base}/s0.png
WAIT COMPLETE 10000
SHOT direct2
BACK
WAIT COMPLETE 16000
ASSERT_ABSENT "Small label 7"
ASSERT_VISIBLE "Capacity gallery"
SHOT gallery
EXIT
'''
    return '''TBDEBUG 1
ON_FAILURE_SHOT failure
OPEN {base}/gallery
WAIT COMPLETE 18000
LOG gallery
ASSERT_VISIBLE "Capacity gallery"
ASSERT_ABSENT "Small label 0"
'''+('ASSERT_ABSENT "Small label 1"\nASSERT_TEXT "Small label 2"' if mode=='capacity' else 'ASSERT_TEXT "Small label 1"\nASSERT_TEXT "Small label 2"')+'''
SHOT before
CLICK_READER 10 98
WAIT COMPLETE 10000
ASSERT_VISIBLE "Linked destination"
BACK
WAIT COMPLETE 18000
ASSERT_VISIBLE "Capacity gallery"
SHOT returned
JUMP "Large marker 3"
ASSERT_VISIBLE "Large marker 3"
ASSERT_VISIBLE "Capacity end"
SHOT lower
EXIT
'''


class SlowOrigin(harness.Origin):
    def do_GET(self):
        if self.path!='/s1.png':
            return super().do_GET()
        self.server.hits[self.path]+=1
        data,mime=self.server.pages[self.path]
        self.send_response(200);self.send_header('Content-Type',mime);self.send_header('Content-Length',str(len(data)));self.end_headers()
        time.sleep(7)
        try:self.wfile.write(data)
        except OSError:pass


def assess(log,result,mode):
    def frame(name):
        with Image.open(next(result.glob(f'*-{name}.bmp'))) as im:
            return im.convert('RGB').crop((24,100,998,696))
    def count(im,color):return sum(p==color for p in im.getdata())
    if mode=='cache':
        a,b,g=map(frame,('direct1','direct2','gallery'))
        assert count(a,SMALL[0])==count(b,SMALL[0])==1024
        assert not ImageChops.difference(a,b).getbbox()
        assert count(g,SMALL[0])==count(g,SMALL[7])==1024
    else:
        a,b,c=map(frame,('before','returned','lower'))
        assert not ImageChops.difference(a,b).getbbox()
        assert count(a,SMALL[0])==1024
        assert count(a,SMALL[1])==(1024 if mode=='capacity' else 0)
        assert count(c,LARGE[3])==(608*240 if mode=='capacity' else 80*64)
        if mode=='capacity':assert 'SMALL summary: attempts=2 decoded=2 visible=2' in log
        else:
            import re
            match=re.search(r'SMALL summary: attempts=2 decoded=1 visible=1 elapsed=(\d+) ms',log)
            assert match and 3800<=int(match[1])<=5500,log
    print('PASS:',mode,'exact pixels, storage or deadline and history')


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('exe',type=Path);p.add_argument('--guest',action='store_true');p.add_argument('mode',choices=('capacity','slow','cache'));a=p.parse_args()
    assets=pages(a.mode);hits={'/gallery':1,**{f'/l{i}.png':1 for i in range(4)}}
    if a.mode=='cache':hits.update({f'/s{i}.png':1 for i in range(8)});hits['/s0.png']=3
    else:hits.update({'/s0.png':1,'/s1.png':1,'/target':1})
    if a.mode=='slow':harness.Origin=SlowOrigin
    harness.execute(a.exe,a.guest,assets,script(a.mode),hits,lambda log,result:assess(log,result,a.mode),'packed-gallery-'+a.mode)
