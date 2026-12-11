"""Three intrinsic-width links, a responsive rule and an actual GET per hit."""
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from threading import Thread
import ctypes as ct
from ctypes import wintypes as wt
import sys
import tempfile
from search_home_window import signed_browser, children, nav, send, until, ui


class Site(BaseHTTPRequestHandler):
    def do_GET(self):
        words = ['Alpha', 'Library', 'Notebook']
        if self.path in ('/wide', '/narrow'):
            cap = 'width:120px;' if self.path == '/narrow' else ''
            body = (r'<head><style>:root{--space:27px}@media (min-width:640px){.go\:row{display:flex;justify-content:center;gap:var(--space)}}'
                    r'@media (max-width:400px){.go\:row{display:block}}</style></head><body>'
                    f'<div style="{cap}" class="go:row">'+''.join(f'<a href="/{w}">{w}</a>' for w in words)+'</div><p>After</p></body>')
        elif self.path == '/button':
            body = ('<head><style>.row{display:flex;justify-content:center;gap:16px}'
                    '.cta{color:#123456;background-color:#aabbcc;border-color:#445566;border-width:1px;border-radius:8px;padding:3px 12px}</style></head><body>'
                    '<div class="row">'+''.join(f'<a class="cta" href="/{w}">{w}</a>' for w in words)+'</div><p>After</p></body>')
        elif self.path == '/plain':
            body='<body><p>Before <a href="/Library">Library</a> After</p></body>'
        else:
            self.server.hits.append(self.path)
            body = '<body>Destination '+self.path+'</body>'
        data=body.encode(); self.send_response(200); self.send_header('Content-Type','text/html'); self.send_header('Content-Length',str(len(data))); self.end_headers(); self.wfile.write(data)

    def log_message(self,*args): pass


class CursorInfo(ct.Structure):
    _fields_=[('cbSize',wt.DWORD),('flags',wt.DWORD),('cursor',wt.HANDLE),('pt',wt.POINT)]


def hover(edit,x,y,cursor_id):
    pt=wt.POINT(x,y); assert ui.ClientToScreen(edit,ct.byref(pt))
    assert ui.SetCursorPos(pt.x,pt.y)
    send(edit,0x20,edit,(0x200<<16)|1)  # WM_SETCURSOR, HTCLIENT
    ui.LoadCursorW.restype=wt.HANDLE
    expected=ui.LoadCursorW(None,ct.c_void_p(cursor_id));assert expected
    def matches():
        info=CursorInfo();info.cbSize=ct.sizeof(info)
        return ui.GetCursorInfo(ct.byref(info)) and info.cursor==expected
    until(matches,2)


def check(exe):
    with tempfile.TemporaryDirectory() as tmp, ThreadingHTTPServer(('127.0.0.1',0),Site) as site, signed_browser(exe,tmp) as (win,addr):
        # Cursor assertions must hit this window, not an overlapping desktop app.
        assert ui.SetWindowPos(wt.HWND(win),wt.HWND(-1),0,0,0,0,0x13), ct.windll.kernel32.GetLastError()  # TOPMOST; keep size/position, do not activate
        site.hits=[]; Thread(target=site.serve_forever,daemon=True).start(); base=f'http://127.0.0.1:{site.server_port}'
        def content(marker):
            for h,c in children(win):
                if h!=addr and c==b'edit' and ui.IsWindowVisible(h):
                    b=ct.create_unicode_buffer(2048);ui.SendMessageW(h,13,len(b),ct.cast(b,ct.c_void_p))
                    if marker in b.value:return h,b.value
        def pos(i):
            pt=send(edit,0xd6,i,0);return pt&65535,pt>>16&65535
        words=['Alpha','Library','Notebook']
        for target in words:
            nav(win,addr,base+'/wide');edit,text=until(lambda:content('After'))
            starts=[pos(text.index(word)) for word in words];assert len({y for x,y in starts})==1
            for j in range(2):
                end=pos(text.index(words[j])+len(words[j]))[0];assert starts[j+1][0]-end==27
                pt=(end+8)|((starts[j][1]+6)<<16);send(edit,0x201,1,pt);send(edit,0x202,0,pt)
            x,y=pos(text.index(target));pt=(x+3)|((y+6)<<16);send(edit,0x201,1,pt);send(edit,0x202,0,pt)
            until(lambda:content('Destination /'+target))
        assert site.hits==['/'+word for word in words],site.hits
        nav(win,addr,base+'/narrow');edit,text=until(lambda:content('After'))
        assert len({pos(text.index(word))[1] for word in words})==3
        nav(win,addr,base+'/button');edit,text=until(lambda:content('After'))
        old=wt.POINT();ui.GetCursorPos(ct.byref(old))
        try:
            x,y=pos(text.index('Alpha'));end,_=pos(text.index('Alpha')+5)
            # Capture the actual reader DC: glyph origin is inside the painted padding.
            dc=ui.GetDC(edit)
            try:
                pixel=lambda dx,dy:ct.windll.gdi32.GetPixel(dc,x+dx,y+dy)&0xffffff
                until(lambda:pixel(-5,8)==0xccbbaa,2)
                assert pixel(-12,0)==pixel(-14,0) and pixel(-12,8)==0x665544
                assert pixel(-2,0)==0x665544 and pixel(end-x+11,8)==0x665544
            finally:ui.ReleaseDC(edit,dc)
            hover(edit,x-12,y+2,32513)
            pt=(x-12)|((y+2)<<16);send(edit,0x201,1,pt);send(edit,0x202,0,pt)
            assert content('After') and site.hits==['/'+word for word in words]
            hover(edit,x-6,y+6,32649);hover(edit,x+3,y+6,32649)
            hover(edit,end+12+8,y+6,32513)  # actual button gap: I-beam
        finally:ui.SetCursorPos(old.x,old.y)
        # Drag from the first rounded button to the second: select, do not follow either.
        sx,sy=pos(text.index('Alpha'));ex,ey=pos(text.index('Library')+3)
        drag0=sx|((sy+8)<<16);drag1=ex|((ey+8)<<16)
        send(edit,0x201,1,drag0);send(edit,0x200,1,drag1);send(edit,0x202,0,drag1)
        bounds=send(edit,0xb0,0,0);assert (bounds&65535,bounds>>16)==(text.index('Alpha'),text.index('Library')+3)
        assert content('After') and site.hits==['/'+word for word in words]
        pt=(x-6)|((y+6)<<16);send(edit,0x201,1,pt);send(edit,0x202,0,pt)
        until(lambda:content('Destination /Alpha'))
        nav(win,addr,base+'/plain');edit,text=until(lambda:content('Before'))
        try:
            x,y=pos(text.index('Library'));hover(edit,x+3,y+6,32649)
            x,y=pos(text.index('After'));hover(edit,x+3,y+6,32513)
        finally:ui.SetCursorPos(old.x,old.y)
        site.shutdown();print('PASS',exe,'three destinations, exact gap, responsive rule, narrow fallback')


if __name__=='__main__':
    for exe in sys.argv[1:]:check(exe)
