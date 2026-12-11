"""Slow origin fixture; --serve BIND PORT also works for manual Win98 tests."""
import sys, time, threading, tempfile
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

class Origin(BaseHTTPRequestHandler):
    def do_GET(self):
        data=b'<article>Ready</article><!--'+b'x'*65536+b'-->'
        self.send_response(200)
        self.send_header('Content-Type','text/html')
        if self.path=='/known': self.send_header('Content-Length',str(len(data)))
        self.end_headers()
        try:
            for i in range(0,len(data),4096):
                self.wfile.write(data[i:i+4096]);self.wfile.flush();time.sleep(.22)
        except (ConnectionError,OSError):pass

if sys.argv[1:2]==['--serve']:
    ThreadingHTTPServer((sys.argv[2],int(sys.argv[3])),Origin).serve_forever()
else:
    from article_origin_window import signed_browser
    from page_packages import nav
    from PIL import ImageGrab
    with ThreadingHTTPServer(('127.0.0.1',0),Origin) as origin:
        threading.Thread(target=origin.serve_forever,daemon=True).start()
        for name in sys.argv[1:]:
            with tempfile.TemporaryDirectory() as tmp,signed_browser(name,tmp) as (win,addr):
                for mode in ('known','unknown'):
                    nav(win,addr,f'http://127.0.0.1:{origin.server_port}/{mode}')
                    time.sleep(.6);bars=set();etas=set()
                    for _ in range(8):
                        im=ImageGrab.grab(window=win).convert('RGB')
                        bars.add(im.crop((380,374,644,378)).tobytes())
                        etas.add(im.crop((515,434,643,455)).tobytes());time.sleep(.21)
                    assert len(bars)>=3,(mode,len(bars))
                    assert (len(etas)>1 if mode=='known' else len(etas)==1),(mode,len(etas))
                    print(name,mode,'bar frames',len(bars),'ETA frames',len(etas),flush=True)
                time.sleep(2)
        origin.shutdown()
