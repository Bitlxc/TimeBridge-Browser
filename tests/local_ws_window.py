"""Real local-mode Win98 build: HTTP(S) and WebSocket on the same origin."""
from collections import Counter
import ctypes as ct
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
import os
from pathlib import Path
import secrets
import shutil
import ssl
import subprocess
import sys
import tempfile
import threading
from unittest.mock import patch
from page_packages import browser, nav, handles, proc_pid, send, until
from wsproto.events import CloseConnection, Ping, Pong, TextMessage
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'demo/folio'))
from local_ws_server import accept, PAGE

class Site(BaseHTTPRequestHandler):
    def do_GET(self):
        s=self.server; s.hits[self.path]+=1
        if self.path in ('/scores','/idle'):
            try:
                assert self.headers['Origin']==s.origin
                self.connection.settimeout(8); ws=accept(self)
                if self.path=='/idle':
                    s.idle.set(); assert not self.connection.recv(128); s.left.set(); return
                if not s.push.wait(8): return
                data=json.dumps(dict(home=s.home,away=s.away)); cut=len(data)//2
                self.connection.sendall(ws.send(TextMessage(data=data[:cut],message_finished=False))+ws.send(Ping(payload=b'tb'))+ws.send(TextMessage(data=data[cut:])))
                ws.receive_data(self.connection.recv(4096)); assert any(isinstance(e,Pong) and e.payload==b'tb' for e in ws.events()); s.pong.set()
                if not s.burst.wait(8): return
                frames=[ws.send(TextMessage(data=json.dumps(dict(seq=i)))) for i in range(1,18)]
                self.connection.sendall(b''.join(frames))
                if not s.close_now.wait(8): return
                self.connection.sendall(ws.send(CloseConnection(code=1000))); ws.receive_data(self.connection.recv(4096)); assert any(isinstance(e,CloseConnection) for e in ws.events())
            except Exception as e: s.errors.append(repr(e))
            return
        if self.path=='/bad':
            self.send_response_only(101); self.send_header('Upgrade','websocket'); self.send_header('Connection','Upgrade'); self.send_header('Sec-WebSocket-Accept','invalid'); self.end_headers(); return
        if self.path not in ('/page','/cross','/bad-page','/idle-page','/missing-api','/no-script'): return self.send_error(404)
        data=PAGE.replace(b'</script>',b'</script>'+b'<p>Extra article line</p>'*70)
        data=data.replace('已连接'.encode(),b'CONNECTED').replace('已断开，请刷新重连'.encode(),b'CLOSED').replace('本机脚本未启动'.encode(),b'FALLBACK').replace('本客户端没有 WebSocket 接口'.encode(),b'NO WS API').replace('本机未能创建连接'.encode(),b'DENIED').replace('连接失败'.encode(),b'ERROR')
        data=data.replace(b'var stream =',b'var serial=0; var stream =').replace(b'    score.textContent =', b'    if (data.seq) { serial=(serial+1===data.seq)?data.seq:-100; score.textContent="EVENT "+serial; return; }\n    score.textContent =')
        if self.path=='/missing-api': data=data.replace(b'<script>',b'<script>var WebSocket=void 0;')
        if self.path=='/cross': data=data.replace(b"'/scores'",b"'ws://localhost:1/denied'")
        if self.path=='/bad-page': data=data.replace(b"'/scores'",b"'/bad'")
        if self.path=='/idle-page': data=data.replace(b"'/scores'",b"'/idle'")
        self.send_response(200)
        if self.path=='/no-script': self.send_header('Content-Security-Policy',"script-src 'none'")
        self.send_header('Content-Type','text/html; charset=utf-8'); self.send_header('Content-Length',str(len(data))); self.end_headers(); self.wfile.write(data)
    def log_message(self,*args): pass

def run(exe,tmp,ctx):
    with ThreadingHTTPServer(('127.0.0.1',0),Site) as s:
        if ctx: s.socket=ctx.wrap_socket(s.socket,server_side=True)
        s.origin=f"{'https' if ctx else 'http'}://localhost:{s.server_port}"; s.hits=Counter(); s.errors=[]
        s.push,s.burst,s.close_now,s.pong,s.idle,s.left=[threading.Event() for _ in range(6)]
        threading.Thread(target=s.serve_forever,daemon=True).start()
        try:
            with patch.dict(os.environ,TIMEBRIDGE_RENDER_URL=''),browser(exe,tmp) as (win,edit):
                def body():
                    for h,c in handles(win,proc_pid(win)):
                        if c==b'edit' and h!=edit:
                            buf=ct.create_string_buffer(9000); send(h,13,len(buf),ct.addressof(buf)); return h,buf.value
                    return 0,b''
                nav(win,edit,s.origin+'/page'); until(lambda:b'CONNECTED' in body()[1]); h,_=body();send(win,0x100,0x23,0)
                bottom=send(h,0xce,0,0); assert bottom>10
                s.home=secrets.randbelow(8000)+1000; s.away=secrets.randbelow(1000); s.push.set()
                until(lambda:f'{s.home} : {s.away}'.encode() in body()[1]); assert send(h,0xce,0,0)==bottom and s.pong.wait(3)
                s.burst.set(); until(lambda:b'EVENT 17' in body()[1]); assert send(h,0xce,0,0)==bottom
                s.close_now.set(); until(lambda:b'CLOSED' in body()[1]); assert s.hits=={'/page':1,'/scores':1}
                nav(win,edit,s.origin+'/bad-page'); until(lambda:b'ERROR' in body()[1]); assert b'CONNECTED' not in body()[1]
                nav(win,edit,s.origin+'/missing-api'); until(lambda:b'NO WS API' in body()[1])
                nav(win,edit,s.origin+'/no-script'); until(lambda:b'FALLBACK' in body()[1]); assert s.hits['/scores']==1
                nav(win,edit,s.origin+'/idle-page'); until(lambda:b'CONNECTED' in body()[1]); assert s.idle.wait(1)
                nav(win,edit,s.origin+'/cross'); until(lambda:b'DENIED' in body()[1]); assert s.left.wait(2)
                assert not s.errors,s.errors
                print('PASS',s.origin, 'one GET + upgrade, server-chosen score, fragmented text + ping/pong, 17 ordered burst callbacks, footer held, close, bad accept, idle navigation')
        finally: s.push.set(); s.burst.set(); s.close_now.set(); s.shutdown()

if __name__=='__main__':
    with tempfile.TemporaryDirectory() as tmp:
        d=Path(tmp); exe=d/Path(sys.argv[1]).name; shutil.copyfile(sys.argv[1],exe); (d/'timebridge.ini').write_text('[Prerender]\nMode=Local\n')
        run(exe,tmp,None)
        openssl=sys.argv[2] if len(sys.argv)>2 else 'openssl'
        subprocess.run([openssl,'req','-x509','-newkey','rsa:2048','-nodes','-subj','/CN=localhost','-days','2','-keyout','key.pem','-out','cacert.pem','-addext','subjectAltName=DNS:localhost','-addext','basicConstraints=critical,CA:TRUE'],cwd=d,check=True,stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL)
        ctx=ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER); ctx.maximum_version=ssl.TLSVersion.TLSv1_2; ctx.load_cert_chain(d/'cacert.pem',d/'key.pem'); run(exe,tmp,ctx)
