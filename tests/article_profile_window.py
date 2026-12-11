"""Test two previously unseen articles in the signed GUI with no converter."""
from collections import Counter
import ctypes as ct
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
import tempfile, threading, sys, uuid, subprocess, os
from PIL import ImageGrab
from page_packages import browser, handles, nav, proc_pid, send, until, ui, click

class Site(BaseHTTPRequestHandler):
    def do_GET(self):
        self.server.hits[self.path]+=1
        if self.path.endswith('.png') and self.path in ('/one.png','/two.png'):
            from io import BytesIO
            from PIL import Image
            b=BytesIO(); Image.new('RGB',(70,30),'#16709b' if self.path=='/one.png' else '#e44573').save(b,format='PNG')
            mime,data='image/png',b.getvalue()
        elif self.path=='/article':
            mime='text/html';data=("<nav>OUTSIDE</nav><ARTICLE><h1>"+self.server.token+"</h1><pre>  A\n    B</pre><img src='/one.png'><p>Between</p><img src='/two.png'><img src='/one.png'>"+"<p>Scroll line</p>"*42+"<h2 id='target'>Destination</h2><a href='/second'>More</a>"+"<p>Tail</p>"*24+"</ARTICLE>").encode()
        elif self.path=='/second': mime='text/html';data=b'<article><h1>Unseen second page</h1><ul><li>List entry</li></ul></article>'
        else: return self.send_error(404)
        self.send_response(200);self.send_header('Content-Type',mime);self.send_header('Content-Length',str(len(data)));self.end_headers();self.wfile.write(data)
    def log_message(self,*args): pass

def check(exe):
    env={**os.environ,'TB_TEST_EXE':str(exe)}
    subprocess.run(['pwsh','-NoProfile','-Command',"$s=Get-AuthenticodeSignature -LiteralPath $env:TB_TEST_EXE;if($s.Status -ne 'Valid' -or $s.SignerCertificate.Thumbprint -ne '67965D98433A334F46A689C0E1EFFB4740985257'){exit 1}"],env=env,check=True)
    with tempfile.TemporaryDirectory() as temp, ThreadingHTTPServer(('127.0.0.1',0),Site) as site:
        site.token=uuid.uuid4().hex;site.hits=Counter();threading.Thread(target=site.serve_forever,daemon=True).start();base=f'http://127.0.0.1:{site.server_port}'
        with browser(exe,temp) as (win,addr):
            def child(cls):return next((h for h,c in handles(win,proc_pid(win)) if c==cls and h!=addr and ui.IsWindowVisible(h)),0)
            def read():
                b=ct.create_string_buffer(30000);send(child(b'edit'),13,len(b),ct.addressof(b));return b.value
            nav(win,addr,base+'/article');until(lambda:site.token.encode() in read()); text=read();assert b'OUTSIDE' not in text and b'  A\r\n    B' in text
            r=child(b'edit');comb=child(b'combobox');assert comb
            snap=ImageGrab.grab(window=r).convert('RGB'); colors=[snap.getpixel((304,y)) for y in range(snap.height)]
            blue,red=(22,112,155),(228,69,115);assert colors.count(blue)==60 and colors.count(red)==30 and colors.index(blue)<colors.index(red)<len(colors)-1-colors[::-1].index(blue)
            def choose(label):
                h=child(b'combobox'); probe=ct.create_string_buffer(label); i=send(h,0x158,-1,ct.addressof(probe));assert i>0,label
                send(h,0x14e,i,0);send(win,0x111,9<<16,h)
            choose(b'#target');until(lambda:send(r,0xce,0,0)>40); pos=send(r,0xce,0,0)
            click(win,193,23);until(lambda:send(r,0xce,0,0)==0);click(win,235,23);until(lambda:send(r,0xce,0,0)==pos)
            assert site.hits=={'/article':1,'/one.png':1,'/two.png':1},site.hits
            choose((base+'/second').encode());until(lambda:b'  - List entry' in read());click(win,193,23);until(lambda:site.token.encode() in read());until(lambda:send(child(b'edit'),0xce,0,0)==pos)
        site.shutdown()
    print('PASS',exe.name,'unseen articles, code spacing, three inline placements/two GETs, section Back/Forward without GET, link history')
if __name__=='__main__':
    for arg in sys.argv[1:]:check(Path(arg).resolve())
