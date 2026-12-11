"""Validate native image pixels inside the signed Win98 application (no converter)."""
from collections import Counter
import ctypes as ct
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from io import BytesIO
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import threading
from PIL import Image, ImageGrab
from page_packages import browser, handles, nav, proc_pid, send, until, ui

root=Path(__file__).resolve().parents[1]; sample=root/'demo/folio/sample'
hits=Counter(); responses={}
for name in ['local-half.png','local-large.jpg']:
    responses['/'+name]=( ('image/png' if name.endswith('png') else 'image/jpeg'), (sample/name).read_bytes())
body=(sample/'local-images.html').read_bytes()+b'<p>scroll sample</p>'*60
responses['/page']=('text/html',body)
responses['/bad']=('image/png',responses['/local-half.png'][1][:80])
responses['/policy']=('text/html',b'<meta http-equiv="Content-Security-Policy" content="img-src none"><p>policy text</p><img src="/local-half.png">')
responses['/fallback']=('text/html',b'<p>fallback text</p><img src="/bad">')
# Odd ratio 800 -> 608: contiguous bands must be integrated, not skipped.
im=Image.new('RGB',(800,80)); im.putdata([((x*31)%256,0,255) for x in range(800)]*80)
b=BytesIO(); im.save(b,format='PNG'); responses['/ratio']=('image/png',b.getvalue())
class Site(BaseHTTPRequestHandler):
    def do_GET(self):
        hits[self.path]+=1
        if self.path not in responses: return self.send_error(404)
        mime,data=responses[self.path]; self.send_response(200); self.send_header('Content-Type',mime)
        self.send_header('Content-Length',str(len(data))); self.end_headers(); self.wfile.write(data)
    def log_message(self,*args): pass

def check(exe):
    subprocess.run(['pwsh','-NoProfile','-Command',
        "$s=Get-AuthenticodeSignature -LiteralPath $env:TB_TEST_EXE; if($s.Status -ne 'Valid' -or $s.SignerCertificate.Thumbprint -ne '67965D98433A334F46A689C0E1EFFB4740985257'){exit 1}"],
        env={**os.environ,'TB_TEST_EXE':str(exe)},check=True)
    bg=(253,252,251) if 'PinkGreen' in exe.name else (250,251,252)
    with tempfile.TemporaryDirectory() as tmp,ThreadingHTTPServer(('127.0.0.1',0),Site) as site:
        hits.clear(); threading.Thread(target=site.serve_forever,daemon=True).start()
        url=f'http://127.0.0.1:{site.server_port}'
        with browser(exe,tmp) as (win,edit):
            def reader():
                return next((h for h,c in handles(win,proc_pid(win)) if c==b'edit' and h!=edit and ui.IsWindowVisible(h)),0)
            def text():
                h=reader(); buf=ct.create_string_buffer(8192)
                if h: send(h,13,len(buf),ct.addressof(buf))
                return buf.value
            def snap(): return ImageGrab.grab(window=reader()).convert('RGB')
            def painted(predicate):
                def probe():
                    if not reader(): return None
                    frame=snap()
                    return frame if predicate(frame) else None
                return until(probe)
            def goto(path): nav(win,edit,url+path); until(lambda:hits[path] and reader())
            blue=(22,112,155); mixed=tuple((a+b+1)//2 for a,b in zip((200,34,50),bg))
            goto('/page'); until(lambda:b'scroll sample' in text())
            pic=painted(lambda frame:frame.width>607 and any(frame.getpixel((300,y))==blue for y in range(frame.height)))
            y=next(y for y in range(pic.height) if pic.getpixel((300,y))==blue)
            assert y>10 and pic.getpixel((300,y+239))==mixed and pic.getpixel((607,y+239))==(20,200,35)
            send(win,0x100,0x23,0); painted(lambda frame:blue not in frame.getdata())
            send(win,0x100,0x24,0); painted(lambda frame:frame.getpixel((300,y))==blue)
            assert hits['/local-half.png']==1, hits
            goto('/ratio')
            def ratio_row(frame):
                return next((y for y in range(min(30,frame.height)) if frame.getpixel((0,y))[1:]==(0,255)),None)
            pic=painted(lambda frame:frame.width>607 and ratio_row(frame) is not None); top=ratio_row(pic)
            for x in range(608):
                a,b=x*800,(x+1)*800
                value=sum(((i*31)%256)*(min(b,(i+1)*608)-max(a,i*608)) for i in range(a//608,(b-1)//608+1))
                assert pic.getpixel((x,top))==((value+400)//800,0,255),x
            goto('/local-large.jpg')
            def large_pixel(frame):
                if frame.width<=304 or frame.height<=120: return False
                r,g,b=frame.getpixel((304,120))
                return r>245 and 160<g<190 and b<100
            painted(large_pixel)
            goto('/policy'); until(lambda:b'policy text' in text()); assert hits['/local-half.png']==1
            goto('/bad'); until(lambda:b'incomplete' in text()); goto('/fallback'); until(lambda:b'fallback text' in text())
        site.shutdown()
    print('PASS',exe.name,'inline odd-alpha PNG, scroll restore without GET, area row vs integer reference, 12MP JPEG, corrupt image fallback')
if __name__=='__main__':
    for arg in sys.argv[1:]: check(Path(arg).resolve())

