"""Real EDIT and themed scroll track: page widths must not leak across navigation."""
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from threading import Thread
import ctypes as ct
import sys
import tempfile
from search_home_window import signed_browser, children, nav, send, until, ui, rect, click


class Site(BaseHTTPRequestHandler):
    def do_GET(self):
        inner = '<main style="width:100%"><p style="text-align:right"><a href="/plain">Far link</a></p></main>'
        pages = {'/wide': inner, '/nested': '<div style="max-width:520px">'+inner+'</div>', '/plain': '<p>Plain mode</p>'}
        body = ('<body>'+pages[self.path]+'<p>Extra lines</p>'*40+'</body>').encode()
        self.send_response(200); self.send_header('Content-Type','text/html'); self.send_header('Content-Length',str(len(body))); self.end_headers(); self.wfile.write(body)

    def log_message(self,*args): pass


def check(exe):
    with tempfile.TemporaryDirectory() as tmp, ThreadingHTTPServer(('127.0.0.1',0), Site) as site, signed_browser(exe,tmp) as (win,addr):
        Thread(target=site.serve_forever,daemon=True).start()
        base=f'http://127.0.0.1:{site.server_port}'
        def reader(marker,width):
            for h,c in children(win):
                if c==b'edit' and h!=addr and ui.IsWindowVisible(h):
                    b=ct.create_unicode_buffer(8192);ui.SendMessageW(h,13,len(b),ct.cast(b,ct.c_void_p))
                    if marker not in b.value:continue
                    r=rect(h);assert r.right-r.left==width,(r.right-r.left,width)
                    track=next(k for k,cl in children(win) if cl==b'timebridgescroll' and ui.IsWindowVisible(k))
                    assert rect(track).left==r.right+2
                    return h,b.value.index(marker)
        nav(win,addr,base+'/wide'); h,i=until(lambda:reader('Far link',960))
        pos=send(h,0xd6,i,0);x=pos&65535;y=pos>>16&65535;assert x>800,x
        pt=(x+3)|((y+6)<<16);send(h,0x201,1,pt);send(h,0x202,0,pt)
        until(lambda:reader('Plain mode',608));click(win,193,23);until(lambda:reader('Far link',960))
        nav(win,addr,base+'/nested');until(lambda:reader('Far link',608));site.shutdown()
        print('PASS',exe,'wide link, plain navigation, Back, ancestor cap, scroll track')


if __name__=='__main__':
    for exe in sys.argv[1:]:check(exe)
