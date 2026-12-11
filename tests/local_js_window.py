"""Open raw HTML in the ordinary Win98 build and observe the actual reader control."""
from collections import Counter
import ctypes as ct
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import os
from pathlib import Path
import sys
import shutil
import tempfile
import threading
from unittest.mock import patch
from PIL import ImageGrab
from page_packages import browser, nav, handles, proc_pid, send, until

source = (Path(__file__).resolve().parents[1]/'demo/folio/sample/local-js.html').read_bytes()
# Exercise simultaneous variable-length updates, DBCS text, variable selectors,
# a declared empty slot and enough static text to scroll both before and after it.
sample = source
source = source.replace(b'<script>', b'<p>fixed footer line</p>'*70 + b'<script>')
source = source.replace(b'id="phase"></p>\n<p>', b'id="phase"></p>\n<p>AFTER-PHASE ')
source = source.replace(b'<script>', b'<p>L<span id="inline"></span>R</p><script>')
source = source.replace(b'    tick++;', b'    document.getElementById("inline").textContent="mid";\n    tick++;')
hits = Counter()
class Site(BaseHTTPRequestHandler):
    def do_GET(self):
        hits[self.path] += 1
        data = source
        if self.path in ('/broken.html','/blocked.html'):
            script = ('document.querySelector("#v").textContent="unpublished";'
                      + ('throw Error("fixture")' if self.path=='/broken.html' else ''))
            data = ('<p id="v">original article</p><script>'+script+'</script>').encode()
        elif self.path == '/selection.html': data = sample
        elif self.path != '/unseen.html': return self.send_error(404)
        self.send_response(200); self.send_header('Content-Type','text/html; charset=utf-8')
        if self.path=='/blocked.html': self.send_header('Content-Security-Policy',"script-src 'none'")
        self.send_header('Content-Length',str(len(data))); self.end_headers(); self.wfile.write(data)
    def log_message(self,*args): pass

with ThreadingHTTPServer(('127.0.0.1',0),Site) as site, tempfile.TemporaryDirectory() as tmp:
    threading.Thread(target=site.serve_forever,daemon=True).start()
    exe = Path(tmp)/Path(sys.argv[1]).name
    shutil.copyfile(sys.argv[1],exe)
    (exe.parent/'timebridge.ini').write_text(f'[Prerender]\nMode=Local\nEndpoint=http://127.0.0.1:{site.server_port}/render\n',encoding='ascii')
    with patch.dict(os.environ,TIMEBRIDGE_RENDER_URL=''), browser(exe,tmp) as (win,edit):
        nav(win,edit,f'http://127.0.0.1:{site.server_port}/unseen.html')
        def contents():
            for h,c in handles(win,proc_pid(win)):
                if c==b'edit' and h!=edit:
                    buf=ct.create_string_buffer(9000); send(h,13,len(buf),ct.addressof(buf)); return h,buf.value
            return 0,b''
        until(lambda:b'1 : 0' in contents()[1]); h,first=contents()
        # Inspect just the title, avoiding the caret, scrollbar and other lines.
        # First physical line must hold the complete title at this width.
        assert send(h,0xbb,1,0) in (6, len(first.split(b'\r\n',1)[0])+2)
        ink=ImageGrab.grab(window=h).convert('RGB').crop((0,0,120,26))
        counts=ink.getcolors(4096)
        assert counts and len(counts)>8, ('reader glyph coverage levels', counts)
        print('PASS first reader row has',len(counts),'distinct pixel colors')
        send(win,0x100,0x23,0)
        bottom=send(h,0xce,0,0); assert bottom>10
        until(lambda:b'10 : 2' in contents()[1]); second=contents()[1]
        assert b'\r\n10 : 2\r\n' in second and b'3\r\nAFTER-PHASE ' in second, second[:200]
        assert b'LmidR' in second
        assert second.count(b'fixed footer line')==70 and b'3' in second and send(h,0xce,0,0)==bottom
        until(lambda:b'2 : 2' in contents()[1]); assert send(h,0xce,0,0)==bottom
        assert hits=={'/unseen.html':1},hits
        print('PASS signed client, one raw HTML GET, local callback, separate score and replay lines, inline span, growing/shrinking text, footer held')
        for path in ('/broken.html','/blocked.html'):
            nav(win,edit,f'http://127.0.0.1:{site.server_port}{path}')
            until(lambda:b'original article' in contents()[1]); assert b'unpublished' not in contents()[1]
        assert hits == {'/unseen.html':1,'/broken.html':1,'/blocked.html':1}
        print('PASS failed initialization and CSP retain fallback text; no converter requests')
        nav(win,edit,f'http://127.0.0.1:{site.server_port}/selection.html')
        until(lambda:b'1 : 0' in contents()[1]); h,_=contents()
        # Drag through the final punctuation to the insertion point after EOF.
        def mouse_point(index, extra):
            pos=send(h,0xd6,index,0)  # EM_POSFROMCHAR
            assert pos!=-1
            return ((pos & 65535)+extra) | (((pos>>16)+9)<<16)
        def drag_eof(reverse):
            line=send(h,0xba,0,0)-1  # EM_GETLINECOUNT
            begin=send(h,0xbb,line,0)
            length=send(h,0xc1,begin,0)  # EM_LINELENGTH in EDIT units
            a,b=mouse_point(begin+2,0),mouse_point(begin,550)
            if reverse: a,b=b,a
            send(h,0x201,1,a); send(h,0x200,1,b); send(h,0x202,0,b)
            selection=send(h,0xb0,0,0)
            assert selection>>16==begin+length and (selection & 65535)>begin
        def check_color():
            line=send(h,0xba,0,0)-1
            pos=send(h,0xd6,send(h,0xbb,line,0),0)
            y=pos>>16
            img=ImageGrab.grab(window=h).convert('RGB')
            selected=img.crop((80,y,150,y+26)).getcolors(4096)
            color=(234,207,207) if 'PinkGreen' in exe.name else (201,215,227)
            assert selected and max(selected)[1]==color and len(selected)>3,selected
            assert img.getpixel((540,y+2))!=color  # highlight stops at the text edge
        drag_eof(False); check_color()
        until(lambda:b'10 : 2' in contents()[1]); check_color()
        drag_eof(True); check_color()
        print('PASS final-row selection through EOF in both directions and across a live update')
    site.shutdown()
