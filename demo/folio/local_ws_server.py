"""Manual score origin only: no converter, Chromium, automatic scores or polling."""
import argparse
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
import select
from pathlib import Path
import threading
from wsproto import ConnectionType, WSConnection
from wsproto.events import AcceptConnection, CloseConnection, TextMessage
from wsproto.utilities import RemoteProtocolError

PAGE = (Path(__file__).parent/'sample/local-ws.html').read_bytes()

def accept(handler):
    conn = WSConnection(ConnectionType.SERVER)
    headers = [(k.encode('ascii'),v.encode('latin1')) for k,v in handler.headers.items()]
    conn.initiate_upgrade_connection(headers,handler.path)
    list(conn.events())
    handler.connection.sendall(conn.send(AcceptConnection()))
    return conn

class Site(BaseHTTPRequestHandler):
    def do_GET(self):
        if self.path in ('/', '/local-ws.html'):
            self.send_response(200); self.send_header('Content-Type','text/html; charset=utf-8')
            self.send_header('Content-Length',str(len(PAGE))); self.end_headers(); self.wfile.write(PAGE); return
        if self.path!='/scores': return self.send_error(404)
        if self.headers.get('Upgrade','').lower()!='websocket': return self.send_error(426)
        if self.headers.get('Origin')!='http://'+self.headers.get('Host',''): return self.send_error(403)
        if not self.server.slot.acquire(False): return self.send_error(503)
        try:
            self.connection.settimeout(3); conn=accept(self); version=-1
            self.log_message("WS /scores: handshake accepted")
            while True:
                with self.server.changed:
                    if self.server.version==version and not self.server.stopping:
                        self.server.changed.wait(1)
                    stopped=self.server.stopping
                    current,score=self.server.version,self.server.score
                if stopped:
                    self.connection.sendall(conn.send(CloseConnection(code=1000))); return
                if current!=version:
                    # Never hold the producer lock during a socket write.
                    self.connection.sendall(conn.send(TextMessage(data=score))); version=current
                    self.log_message("WS /scores: sent %s", score)
                if select.select([self.connection],[],[],0)[0]: return
        except (OSError,RemoteProtocolError) as exc:
            self.log_message("WS /scores: %s", exc)
        finally:
            self.server.slot.release()
            self.log_message("WS /scores: peer finished")

if __name__=='__main__':
    ap=argparse.ArgumentParser(description=__doc__); ap.add_argument('--bind',default='127.0.0.1'); ap.add_argument('--port',type=int,default=8083); args=ap.parse_args()
    with ThreadingHTTPServer((args.bind,args.port),Site) as s:
        s.slot=threading.BoundedSemaphore(4); s.changed=threading.Condition(); s.stopping=False
        s.version=0; s.score=json.dumps(dict(home=0,away=0)); threading.Thread(target=s.serve_forever,daemon=True).start()
        print(f'Open http://{args.bind}:{s.server_port}/local-ws.html then enter two scores, e.g. 37 12')
        try:
            while True:
                parts=input('score> ').split()
                if len(parts)!=2 or not all(x.isascii() and x.isdigit() and len(x)<=4 for x in parts):
                    print('Expected two scores between 0 and 9999'); continue
                with s.changed:
                    s.score=json.dumps(dict(home=int(parts[0]),away=int(parts[1]))); s.version+=1; s.changed.notify_all()
        except (KeyboardInterrupt,EOFError): pass
        finally:
            with s.changed: s.stopping=True; s.changed.notify_all()
            s.shutdown()
