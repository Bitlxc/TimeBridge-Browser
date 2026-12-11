"""Exercise the signed browser with HTML and raw Markdown; no outside service."""
from column_box_window import *
import re
class Docs(BaseHTTPRequestHandler):
    def log_message(self,*args):pass
    def do_GET(self):
        mode=self.path.strip('/');mime='text/html; charset=utf-8'
        table='<body><h1>用量说明</h1><table><tr><th>API</th><th>计费单位</th><th>价格</th></tr><tr><td>Search API</td><td>每千次</td><td>5 元</td></tr><tr><td>Fetch API</td><td>每千次</td><td>6 元</td></tr></table><p>Tail marker</p></body>'.encode()
        if mode.startswith('md') or mode.endswith('.md'):
            data=(sample/'reader-table.md').read_bytes();mime='text/markdown' if mode=='md' else 'text/plain'
        else:data=b'<html><!--'+b'x'*(900*1024)+b'-->'+table+b'</html>'
        if mode=='public':data=(root/'build/reader-public-search.html').read_bytes()
        if mode=='exact':data += b' '*(2*1024*1024-len(data))
        self.send_response(200);self.send_header('Content-Type',mime)
        if mode=='big':self.send_header('Content-Length',str(2*1024*1024+1));self.end_headers();return
        if mode=='chunked':self.send_header('Transfer-Encoding','chunked')
        elif mode!='close':self.send_header('Content-Length',str(len(data)))
        self.end_headers()
        if mode=='chunked':
            for i in range(0,len(data),8192):
                part=data[i:i+8192];self.wfile.write(('%x\r\n'%len(part)).encode()+part+b'\r\n')
            self.wfile.write(b'0\r\n\r\n')
        else:self.wfile.write(data)
def check_docs(exe):
    with tempfile.TemporaryDirectory() as tmp,ThreadingHTTPServer(('127.0.0.1',0),Docs) as site,signed_browser(exe,tmp) as (win,addr):
        Thread(target=site.serve_forever,daemon=True).start();base=f'http://127.0.0.1:{site.server_port}/'
        prev=0
        for m in ('md','fixture.md','large','chunked','close','exact','big')+(('public',) if (root/'build/reader-public-search.html').exists() else ()):
            nav(win,addr,base+m)
            def reader():
                for h,c in children(win):
                    if c==b'edit' and h not in (addr,prev) and ui.IsWindowVisible(h):
                        buf=ct.create_unicode_buffer(60001);ui.SendMessageW(h,13,len(buf),ct.cast(buf,ct.c_void_p));t=buf.value
                        if ('计费单位' if m=='public' else '用量说明' if m!='big' else 'excessive Content-Length') in t:return h,t
            h,t=until(reader);prev=h
            if m=='big':continue
            if m=='public':
                i=t.index('计费单位');a=t.rfind('API',0,i); part=t[a:i+120];assert re.search(r'API \t+ 计费单位 \t+ 价格',part),repr(part)
                send(h,0xb6,0,send(h,0xc9,a,0)); lines=t[a:].splitlines()[:3];coords=[]; at=a
                for row in lines:
                    coords.append(tuple(send(h,0xd6,at+k.end()+1,0)&65535 for k in re.finditer(r'\t+',row)));at+=len(row)+2
                assert len(coords[0])==2 and coords[0]==coords[1]==coords[2],coords
                if 'PinkGreen' in exe:ImageGrab.grab(window=win).save(root/'output/billing-table-desktop.png')
                print('PASS captured public billing table',repr(part[:60]));continue
            raw=m in ('md','fixture.md');assert ('Tail marker' in t if not raw else ('**' not in t and '```' not in t and 'a | b' in t and '---' not in t)),t
            rows=[r for r in t.splitlines() if '\t' in r];assert len(rows)==3,t
            cols=[]
            for r in rows:
                at=t.index(r);tabs=[m.end()-1 for m in re.finditer(r'\t+',r)];assert len(tabs)==2
                cols.append(tuple(send(h,0xd6,at+j+2,0)&65535 for j in tabs))
            assert cols[0]==cols[1]==cols[2] and cols[0][0]<cols[0][1],(m,cols)
            if m=='md':
                edge=(232,229,227) if 'PinkGreen' in exe else (221,225,230); y=send(h,0xd6,t.index(rows[0]),0)>>16
                until(lambda:sum(p==edge for p in ImageGrab.grab(window=h).convert('RGB').crop((0,y,600,y+1)).getdata())>250,4)
            if m=='md' and 'PinkGreen' in exe:ImageGrab.grab(window=win).save(root/'output/reader-table-desktop.png')
        site.shutdown();print('PASS',exe,'raw .md/MIME, real cell positions, sized/chunked/close HTML with late text, exact 2 MiB, oversized rejection')
if __name__=='__main__':
    for exe in sys.argv[1:]:check_docs(exe)
