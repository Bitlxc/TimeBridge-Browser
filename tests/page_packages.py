"""Exercise versioned layouts and the bounded disk cache through the address bar."""
from collections import Counter
from contextlib import contextmanager
import ctypes as ct
import hashlib
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import threading
import time
from PIL import ImageGrab
from web_navigation import ui, send, handles, until, wt

SITE = Path(__file__).resolve().parents[1]/'demo/folio/site'
files = {'/'+p.relative_to(SITE).as_posix(): p.read_bytes() for p in SITE.rglob('*') if p.is_file()}
requests = Counter()

class Site(BaseHTTPRequestHandler):
    def do_GET(self):
        requests[self.path] += 1
        data = files.get(self.path)
        if data is None:
            self.send_error(404); return
        self.send_response(200)
        self.send_header('Content-Type','application/octet-stream')
        self.send_header('Content-Length',str(len(data)))
        self.end_headers(); self.wfile.write(data)
    def log_message(self,*args): pass

@contextmanager
def browser(exe,temp):
    proc=subprocess.Popen([exe],env={**os.environ,'TMP':temp,'TEMP':temp})
    try:
        window=until(lambda:next((h for h,c in handles(None,proc.pid) if c==b'timebridgeminimal98'),0))
        address=until(lambda:next((h for h,c in handles(window,proc.pid) if c==b'edit'),0))
        yield window,address
    finally:
        if proc.poll() is None:
            for h,c in handles(None,proc.pid):
                if c==b'timebridgeminimal98': ui.PostMessageA(h,0x10,0,0)
            try: proc.wait(timeout=3)
            except subprocess.TimeoutExpired: proc.kill(); proc.wait()

def click(win,x,y):
    send(win,0x201,1,x|(y<<16)); send(win,0x202,0,x|(y<<16))

def nav(win,edit,url):
    def focus():
        click(win,510,23); return ui.IsWindowVisible(edit)
    until(focus); data=ct.create_string_buffer(url.encode()); send(edit,0xc,0,ct.addressof(data)); send(edit,0x102,13,0)

def settled(win,edit):
    until(lambda:all(h==edit or c!=b'edit' for h,c in handles(win,proc_pid(win))))
    ui.UpdateWindow(win)

def proc_pid(win):
    pid=wt.DWORD(); ui.GetWindowThreadProcessId(win,ct.byref(pid)); return pid.value

def image(win):
    return ImageGrab.grab(window=win).convert('RGB').crop((0,88,1024,736))

def main(exe):
    with tempfile.TemporaryDirectory() as temp, ThreadingHTTPServer(('127.0.0.1',0),Site) as server:
        threading.Thread(target=server.serve_forever,daemon=True).start()
        root=f'http://127.0.0.1:{server.server_port}'
        with browser(exe,temp) as (win,edit):
            nav(win,edit,'about:folio'); ui.UpdateWindow(win); top=image(win); send(win,0x100,0x23,0); ui.UpdateWindow(win); bottom=image(win)
            assert top.tobytes()!=bottom.tobytes()
            nav(win,edit,root+'/specimen.tbp'); settled(win,edit)
            assert image(win).tobytes()==top.tobytes(), 'first viewport differs from embedded specimen'
            send(win,0x100,0x23,0); ui.UpdateWindow(win)
            assert image(win).tobytes()==bottom.tobytes(), 'footer differs from embedded specimen'
            click(win,220,635); until(lambda:requests['/edges.tbp']); settled(win,edit)
            assert len([k for k in requests if k.startswith('/res/')])==9
            assert all(v==1 for k,v in requests.items() if k.startswith('/res/')), (requests,list(Path(temp).rglob('*.cache')))
            click(win,193,23); until(lambda:requests['/specimen.tbp']==2); settled(win,edit)
            assert image(win).tobytes()==bottom.tobytes()
        # Revise a native word, move the footer hitbox and its painted sprite,
        # and change the corresponding raster digest while keeping the URL.
        layout=bytearray(files['/specimen.tbp']); last_sprite=14+6*41
        x=struct.unpack_from('<H',layout,last_sprite)[0]; struct.pack_into('<H',layout,last_sprite,x+100)
        digest=layout[last_sprite+9:last_sprite+41].hex(); blob=bytearray(files['/res/'+digest+'.b'])
        rows=struct.unpack_from('<H',blob,6)[0]; blob+=b'\0'; struct.pack_into('<H',blob,8,len(blob)-1-8-2*rows)
        new_hash=hashlib.sha256(blob); files['/res/'+new_hash.hexdigest()+'.b']=blob
        layout[last_sprite+9:last_sprite+41]=new_hash.digest()
        at=layout.index(b'Look\0'); layout[at:at+4]=b'Read'
        at=layout.index(b'edges.tbp\0')-9; x,y,r,b=struct.unpack_from('<4H',layout,at); struct.pack_into('<4H',layout,at,x+100,y,r+100,b)
        files['/specimen.tbp']=layout
        with browser(exe,temp) as (win,edit):
            nav(win,edit,root+'/specimen.tbp'); settled(win,edit)
            assert image(win).tobytes()!=top.tobytes()
            assert sum(v for k,v in requests.items() if k.startswith('/res/'))==10
            send(win,0x100,0x23,0); ui.UpdateWindow(win)
            click(win,220,635); assert requests['/edges.tbp']==1
            click(win,320,635); until(lambda:requests['/edges.tbp']==2); settled(win,edit)
            assert sum(v for k,v in requests.items() if k.startswith('/res/'))==10
            # A body that doesn't match its declared digest must stay out of cache.
            broken=bytearray(layout); broken[23:55]=bytes(32)
            files['/bad.tbp']=broken; files['/res/'+'00'*32+'.b']=b'invalid'
            nav(win,edit,root+'/bad.tbp')
            def failed():
                for h,c in handles(win,proc_pid(win)):
                    if h!=edit and c==b'edit':
                        buf=ct.create_string_buffer(200); send(h,0xd,len(buf),ct.addressof(buf))
                        if b'checksum mismatch' in buf.value: return True
            until(failed)
        server.shutdown()
    print('PASS embedded/remote pixel equality, two linked layouts, history, persistent cache, revision, hash rejection')

if __name__=='__main__': main(Path(sys.argv[1]).resolve())
