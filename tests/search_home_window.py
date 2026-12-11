"""Signed Win98 GUI: shape of a static search landing, pixels and actual GETs."""
from pathlib import Path
from collections import Counter
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import urlsplit,parse_qsl
import ctypes as ct
from ctypes import wintypes as wt
import tempfile,threading,sys
from PIL import ImageGrab
from article_origin_window import signed_browser
from page_packages import nav,proc_pid,handles,send,click,until,ui
root=Path(__file__).resolve().parents[1]; sample=root/'demo/folio/sample'
class Server(BaseHTTPRequestHandler):
    def do_GET(self):
        self.server.hits[self.path]+=1;path=urlsplit(self.path).path
        if path=='/':
            data=(sample/'index.html').read_bytes().replace(b'<head>',b'<head><!--'+b'x'*310000+b'-->');typ='text/html'
        elif path=='/search-logo.png':data=(sample/path[1:]).read_bytes();typ='image/png'
        elif path in ('/search-result.html','/local-article.html'):data=b'<article><h1>Accepted navigation</h1></article>';typ='text/html'
        elif path=='/index.html':data=b'<body><a href="link">Link</a><img src="reject.png"><form action="https://example.org/"><input name="q"></form></body>';typ='text/html'
        elif path=='/reject.png':data=b'';typ='image/png'
        else:return self.send_error(404)
        self.send_response(200);self.send_header('Content-Type',typ);self.send_header('Content-Length',str(len(data)));self.end_headers();self.wfile.write(data)
    def log_message(self,*args):pass

def children(w):return handles(w,proc_pid(w))
def pane(w):return next((h for h,c in children(w) if c==b'timebridgesearchhome' and ui.IsWindowVisible(h)),0)
def rect(h):
    r=wt.RECT();ui.GetWindowRect(h,ct.byref(r));return r

def check(name):
    with tempfile.TemporaryDirectory() as t,ThreadingHTTPServer(('127.0.0.1',0),Server) as site,signed_browser(name,t) as (win,addr):
        site.hits=Counter();threading.Thread(target=site.serve_forever,daemon=True).start();base=f'http://127.0.0.1:{site.server_port}'
        nav(win,addr,base+'/');panel=until(lambda:pane(win)); buttons=sorted((h for h,c in children(panel) if c==b'button'),key=lambda h:(rect(h).top,rect(h).left));assert len(buttons)==4
        assert len({rect(h).top for h in buttons[:3]})==1
        y=78+120
        def painted_logo():
            frame=ImageGrab.grab(window=panel).convert('RGB')
            if frame.getpixel((462,y))==(218,41,62) and frame.getpixel((562,y))==(34,97,219):return frame
        pic=until(painted_logo,2)
        assert sum(px in ((218,41,62),(34,97,219)) for px in list(pic.crop((0,y,1024,y+1)).getdata()))==170
        for via_button in (False,True):
            panel=pane(win);q=next(h for h,c in children(panel) if c==b'edit');key='中文 +&';buf=ct.create_unicode_buffer(key)
            ui.SendMessageW(q,0xc,0,ct.cast(buf,ct.c_void_p));count=sum(site.hits.values());
            if via_button:
                go=max((h for h,c in children(panel) if c==b'button'),key=lambda h:rect(h).top);send(go,0xf5,0,0)
            else:send(q,0x102,13,0)
            until(lambda:sum(site.hits.values())>count and not pane(win));assert any(parse_qsl(urlsplit(k).query)==[('ie','utf-8'),('wd',key)] and n==1+int(via_button) for k,n in site.hits.items()),site.hits
            click(win,193,23);until(lambda:pane(win))
        first=min((h for h,c in children(pane(win)) if c==b'button'),key=lambda h:(rect(h).top,rect(h).left));send(first,0xf5,0,0);until(lambda:site.hits['/local-article.html']==1)
        assert site.hits['/search-logo.png']==3
        nav(win,addr,base+'/index.html');until(lambda:site.hits['/index.html']==1);until(lambda:any(c==b'edit' and h!=addr and ui.IsWindowVisible(h) for h,c in children(win)));assert not pane(win)
        site.shutdown();print('PASS',name,'same-row clickable links; resized full-color logo; UTF-8 GET via Enter/click; Back; cross-origin form declined')

def live(name,url):
    with tempfile.TemporaryDirectory() as t,signed_browser(name,t) as (win,addr):
        nav(win,addr,url)
        def result():
            if pane(win):return 'SEARCH PANEL'
            for h,c in children(win):
                if c==b'edit' and h!=addr and ui.IsWindowVisible(h):
                    b=ct.create_string_buffer(512);send(h,13,len(b),ct.addressof(b));
                    if b.value and b.value!=b'Connecting ...':return repr(b.value[:200])
        outcome=until(result,100);print(url,'=>',outcome,flush=True)
        if pane(win):
            pic=ImageGrab.grab(window=pane(win)).convert('RGB').crop((208,78,816,318));cols=pic.getcolors(200000) or []
            red=sum(n for n,(r,g,b) in cols if r>g+45 and r>b+45);blue=sum(n for n,(r,g,b) in cols if b>r+45 and b>g+45)
            print('logo red/blue pixels:',red,blue,flush=True)
            if red and blue:
                ImageGrab.grab(window=win).save(root/'output'/('search-home-https.png' if url.startswith('https:') else 'search-home-http.png'))
            if url.startswith('https:'):
                fields=children(pane(win));q=next(h for h,c in fields if c==b'edit');term=ct.create_string_buffer(b'TimeBridge');send(q,12,0,ct.addressof(term));send(q,0x102,13,0);until(lambda:not pane(win));result_text=until(result,95);click(win,510,23);buf=ct.create_string_buffer(512);send(addr,13,len(buf),ct.addressof(buf));print('After submit:',buf.value, result_text,flush=True)
if __name__=='__main__':
    if sys.argv[1]=='--origin':live(sys.argv[2],sys.argv[3]);
    else:
        for arg in sys.argv[1:]:check(arg)
