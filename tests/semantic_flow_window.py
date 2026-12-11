"""No article/root selector/site profile. Compare pixels and EDIT hit coordinates."""
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from collections import Counter
from threading import Thread
import ctypes as ct, tempfile,sys
from PIL import ImageGrab
from search_home_window import signed_browser,children,nav,click,send,until,ui
class Site(BaseHTTPRequestHandler):
    def do_GET(self):
        self.server.hits[self.path]+=1
        template='''<html><head><meta charset=utf-8></head><body><header>Manual</header><nav><a href="#end">Jump</a> | <a href="/next">More</a></nav><main><h2>Sample</h2><p>Sample</p><p>中文 <code>token</code> tail</p><dl><dt>Term<dd>Meaning<dt>Other<dd>Description</dl><pre>  x\n    y</pre><ol><li>One<li>Two</ol>'''+('<p>ordinary paragraph</p>'*50)+'''<h2 id="end">Destination</h2></main><footer>Footer</footer></body></html>'''
        data=(template if self.path=='/guide' else '<body>Second document</body>').encode();self.send_response(200);self.send_header('Content-Type','text/html; charset=utf-8');self.send_header('Content-Length',str(len(data)));self.end_headers();self.wfile.write(data)
    def log_message(self,*args):pass

def check(exe):
    with tempfile.TemporaryDirectory() as tmp,ThreadingHTTPServer(('127.0.0.1',0),Site) as site,signed_browser(exe,tmp) as (win,addr):
        site.hits=Counter();Thread(target=site.serve_forever,daemon=True).start();nav(win,addr,f'http://127.0.0.1:{site.server_port}/guide');
        def reader():return next((h for h,c in children(win) if c==b'edit' and h!=addr and ui.IsWindowVisible(h)),0)
        def read(h):
            b=ct.create_unicode_buffer(20000);ui.SendMessageW(h,13,len(b),ct.cast(b,ct.c_void_p));return b.value
        r=until(reader);until(lambda:"Footer" in read(r));text=read(r);assert 'Jump | More' in text and '    Meaning' in text and '  2. Two' in text and 'x\r\n    y' in text and 'Footer' in text,text
        def point(i):
            pos=send(r,0xd6,i,0);assert pos!=-1;return (pos&65535,(pos>>16)&65535)
        def xy(i):
            x,y=point(i);return x+2|((y+5)<<16)
        snap=ImageGrab.grab(window=r).convert('RGB'); bg=snap.getpixel((580,1));code=(241,237,233) if 'PinkGreen' in exe else (238,241,244)
        x,y=point(text.index('token'));assert snap.getpixel((x+1,y+1))==code
        x,y=point(text.index('tail'));assert snap.getpixel((x+1,y+1))==bg
        counts=[]; heights=[]
        starts=(text.index('Sample'),text.rindex('Sample'))
        for i,stop in zip(starts,(starts[1],text.index('token'))):
            x,y=point(i);right,_=point(i+len('Sample')-1);_,bottom=point(stop)
            crop=snap.crop((x,y,right+30,min(bottom,y+45)))
            ink=[j//crop.width for j,p in enumerate(crop.getdata()) if p!=bg]
            assert ink,(x,y,right,bottom)
            counts.append(len(ink));heights.append(max(ink)-min(ink)+1)
        assert counts[0]>counts[1] and heights[0]>heights[1],(counts,heights)
        idx=text.index('More');send(r,0x201,1,xy(idx));send(r,0x200,1,xy(idx+3));send(r,0x202,0,xy(idx+3));assert send(r,0xb0,0,0)!=0 and not site.hits['/next']
        m=xy(text.index('Jump')+1);send(r,0x201,1,m);send(r,0x202,0,m);until(lambda:send(r,0xce,0,0)>20)
        click(win,193,23);until(lambda:send(r,0xce,0,0)==0);assert site.hits=={'/guide':1},site.hits
        m=xy(idx+1);send(r,0x201,1,m);send(r,0x202,0,m);until(lambda:site.hits['/next']==1);until(lambda:reader() and 'Second document' in read(reader()));site.shutdown()
        print('PASS',exe,'generic body/nav/footer, heading/code pixels, drag vs link activation, local fragment and Back without GET')
if __name__=='__main__':
    for arg in sys.argv[1:]:check(arg)

