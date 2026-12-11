"""Public-origin regression with an explicitly enabled loopback converter probe."""
import ctypes as ct
from http.server import BaseHTTPRequestHandler,ThreadingHTTPServer
from threading import Thread
import tempfile,sys
from PIL import ImageGrab
from search_home_window import signed_browser,pane,children,ui,nav,send,click,until
class Probe(BaseHTTPRequestHandler):
    def do_GET(self):
        self.server.hits.append(self.headers.get('X-TimeBridge-URL'))
        self.send_error(404)
    def log_message(self,*args): pass

def check(name):
    with ThreadingHTTPServer(('127.0.0.1',0),Probe) as site,tempfile.TemporaryDirectory() as t:
        site.hits=[];Thread(target=site.serve_forever,daemon=True).start();base=f'http://127.0.0.1:{site.server_port}'
        try:
            with signed_browser(name,t,base+'/convert') as (win,addr):
                nav(win,addr,'https://baidu.com/');panel=until(lambda:pane(win),65)
                colors=ImageGrab.grab(window=panel).convert('RGB').crop((208,78,816,318)).getcolors(200000)
                assert sum(n for n,(r,g,b) in colors if r>g+45 and r>b+45)>500
                assert sum(n for n,(r,g,b) in colors if b>g+45 and b>r+45)>500
                q=next(h for h,c in children(panel) if c==b'edit');text=ct.create_string_buffer(b'TimeBridge');send(q,12,0,ct.addressof(text));send(q,0x102,13,0)
                until(lambda:not pane(win));until(lambda:any(c==b'edit' and h!=addr and ui.IsWindowVisible(h) for h,c in children(win)),65)
                click(win,510,23);b=ct.create_string_buffer(512);send(addr,13,len(b),ct.addressof(b));assert b.value.startswith(b'https://www.baidu.com/s?') and b'wd=TimeBridge' in b.value,b.value
                assert not site.hits,site.hits
                nav(win,addr,'https://www.baidu.com/baidu.html');until(lambda:pane(win),65);assert not site.hits,site.hits
                nav(win,addr,base+'/control');until(lambda:base+'/control' in site.hits);print('PASS',name,'color home, search, direct basic URL: zero converter hits; ordinary URL reaches configured converter')
        finally:site.shutdown()
if __name__=='__main__':
    for arg in sys.argv[1:]:check(arg)

