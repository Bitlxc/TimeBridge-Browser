"""Drive signed browser windows and compare the exact request targets on the wire."""
import ctypes as ct
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import sys, tempfile, threading, time
from article_origin_window import signed_browser
from search_home_window import children, pane
from page_packages import nav, send, click, until, ui

class Site(BaseHTTPRequestHandler):
    def do_GET(self):
        site = self.server
        site.hits.append(self.path)
        if self.path == '/redirect':
            self.send_response(302)
            self.send_header('Location', site.target)
            self.end_headers()
            return
        if self.path == '/article':
            data = ('<body><article><p><a href="' + site.target[1:] + '">Follow long link</a></p></article></body>').encode()
        elif self.path == '/':
            data = b'<body><a href="/article">News</a><img src="/logo"><form action="/find"><input name="q" type="search"><input type="submit" value="Find"></form></body>'
        else:
            data = b'<article>Received full target</article>'
        self.send_response(200)
        self.send_header('Content-Type','text/html')
        self.send_header('Content-Length',str(len(data)))
        self.end_headers()
        self.wfile.write(data)
    def log_message(self,*args): pass

def check(name):
    with tempfile.TemporaryDirectory() as tmp, ThreadingHTTPServer(('127.0.0.1',0), Site) as site, signed_browser(name,tmp) as (win,addr):
        base = f'http://127.0.0.1:{site.server_port}'
        site.target = '/read?q=' + 'x'*(8192-len(base+'/read?q=&tail=42')) + '&tail=42'
        full = base+site.target
        assert len(full)==8192
        site.hits=[]
        threading.Thread(target=site.serve_forever,daemon=True).start()
        def reader(marker):
            for h,c in children(win):
                if h!=addr and c==b'edit' and ui.IsWindowVisible(h):
                    b=ct.create_string_buffer(400);send(h,13,len(b),ct.addressof(b))
                    if marker in b.value:return h
        def accepted(count):
            until(lambda:site.hits.count(site.target)==count and reader(b'Received full target'))
        nav(win,addr,full);accepted(1)
        before=list(site.hits);nav(win,addr,full+'0');time.sleep(.4)
        assert site.hits==before and ui.IsWindowVisible(addr), 'oversized address was submitted'
        nav(win,addr,base+'/article');r=until(lambda:reader(b'Follow long link'))
        pos=send(r,0xd6,3,0);loc=((pos&65535)+2)|(((pos>>16)+5)<<16)
        send(r,0x201,1,loc);send(r,0x202,0,loc);accepted(2)
        click(win,193,23);until(lambda:reader(b'Follow long link'))
        click(win,234,23);accepted(3)
        nav(win,addr,base+'/redirect');accepted(4)
        click(win,510,23);text=ct.create_string_buffer(8200);send(addr,13,len(text),ct.addressof(text));assert text.value==full.encode()
        nav(win,addr,base+'/');panel=until(lambda:pane(win));q=next(h for h,c in children(panel) if c==b'edit')
        term='k'*(8192-len(base+'/find?q=TAIL'))+'TAIL';buf=ct.create_unicode_buffer(term)
        ui.SendMessageW(q,12,0,ct.cast(buf,ct.c_void_p));send(q,0x102,13,0)
        until(lambda:'/find?q='+term in site.hits)
        site.shutdown()
        print('PASS',name,'8192-byte address, 8193 rejected, relative link, Back/Forward, Location, GET search')

if __name__=='__main__':
    for name in sys.argv[1:]:check(name)
