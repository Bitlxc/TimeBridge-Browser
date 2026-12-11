"""Modern host article converter. See win32/README.md for Win98 setup."""
import argparse
from collections import OrderedDict
import hashlib
import http.client
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import ipaddress
from pathlib import Path
import re
import socket
import ssl
import threading
import time
from urllib.parse import urljoin, urlsplit
from PIL import ImageFont
from article import encode_article

ROOT = Path(__file__).resolve().parent
SAMPLES = {'/sample/h5.html': ('text/html; charset=utf-8','h5.html'),
           '/sample/article.html': ('text/html; charset=utf-8','article.html'),
           '/sample/next.html': ('text/html; charset=utf-8','next.html'),
           '/sample/teams.png': ('image/png','teams.png'),
           '/sample/letters.png': ('image/png','../specimen.png')}


def fetch(url, origins, deadline, limit, image=False, *, fixed_origin=None, resource=False):
    for _ in range(6):
        u = urlsplit(url)
        if (u.scheme not in ('https','http') or not u.hostname or u.username is not None or
                any(ord(c)<33 or ord(c)>126 or c=='\\' for c in url)):
            raise ValueError('invalid source URL')
        if fixed_origin and f'{u.scheme}://{u.netloc}' != fixed_origin:
            raise ValueError('cross-origin H5 resource')
        port = u.port or (443 if u.scheme=='https' else 80)
        trusted = f'{u.scheme}://{u.netloc}' in origins
        if not trusted and port not in (80,443):
            raise ValueError('source port requires --origin')
        timeout = min(8,deadline-time.monotonic())
        if timeout<=0:
            raise TimeoutError('conversion deadline')
        # Connect to the checked address. Preserve the original host for TLS and HTTP.
        entries = socket.getaddrinfo(u.hostname,port,socket.AF_INET,socket.SOCK_STREAM)
        addr = next((s[4] for s in entries if trusted or (ipaddress.ip_address(s[4][0]).is_global and
                    not ipaddress.ip_address(s[4][0]).is_multicast)),None)
        if addr is None:
            raise ValueError('private source requires --origin')
        conn = http.client.HTTPConnection(u.hostname,port,timeout=timeout)
        try:
            conn.sock = socket.create_connection(addr,timeout=timeout)
            if u.scheme=='https':
                conn.sock = ssl.create_default_context().wrap_socket(conn.sock,server_hostname=u.hostname)
            conn.request('GET',(u.path or '/')+('?' + u.query if u.query else ''),headers={
                'User-Agent':'TimeBridge-Reader/1','Accept-Encoding':'identity'})
            response = conn.getresponse()
            if response.status in (301,302,303,307,308):
                if fixed_origin:
                    raise ValueError('redirected H5 resource')
                loc = response.getheader('Location')
                if not loc: raise ValueError('missing redirect')
                url = urljoin(url,loc)
                if u.scheme=='https' and urlsplit(url).scheme!='https': raise ValueError('TLS downgrade')
                continue
            mime = response.headers.get_content_type()
            if response.status!=200 or (not (image or resource) and mime not in ('text/html','application/xhtml+xml')):
                raise ValueError('unsupported page response')
            if response.getheader('Content-Encoding','identity')!='identity': raise ValueError('unsupported encoding')
            data = bytearray()
            while len(data)<=limit:
                if time.monotonic()>=deadline: raise TimeoutError('conversion deadline')
                part = response.read1(min(65536,limit+1-len(data)))
                if not part: break
                data.extend(part)
            if len(data)>limit: raise ValueError('source exceeds size limit')
            if resource:
                return bytes(data), response.headers.get('Content-Type', 'application/octet-stream'), ', '.join(response.headers.get_all('Content-Security-Policy', []))
            return bytes(data), response.headers.get_content_charset(), url
        finally:
            conn.close()
    raise ValueError('redirect limit')


def decode_html(data, charset):
    if not charset:
        meta = re.search(rb'<meta\b[^>]{0,300}?charset\s*=\s*["\']?([a-z0-9_-]+)',data[:8192],re.I)
        charset = meta[1].decode() if meta else 'utf-8-sig'
    if charset.lower() in ('gb2312','gbk'): charset = 'gb18030'
    return data.decode(charset)


class Converter(ThreadingHTTPServer):
    def __init__(self,address,font,origins,h5_pages=()):
        super().__init__(address,Handler)
        self.score_start = time.monotonic()
        self.font = font
        self.origins = set(origins)
        self.busy = threading.BoundedSemaphore(2)
        self.assets = OrderedDict()
        self.lock = threading.Lock()
        self.total = 0
        self.h5 = None
        self.score_sockets = threading.BoundedSemaphore(4)
        self.stopping = threading.Event()
        if h5_pages:
            self.enable_h5(h5_pages)

    def enable_h5(self, urls):
        from h5_pages import H5Pages
        def resource(url, origin):
            return fetch(url, self.origins, time.monotonic()+5, 1024*1024,
                         fixed_origin=origin, resource=True)
        self.h5 = H5Pages(urls, self.font, resource)

    def server_close(self):
        self.stopping.set()
        if self.h5:
            self.h5.close()
        super().server_close()

    def publish(self, assets):
        with self.lock:
            for key,value in assets.items():
                if key in self.assets: self.assets.move_to_end(key)
                else:
                    self.assets[key] = value
                    self.total += len(value)
            while self.total > 8*1024*1024:
                self.total -= len(self.assets.popitem(last=False)[1])


class Handler(BaseHTTPRequestHandler):
    def reply(self,mime,data,headers=()):
        self.send_response(200)
        for name,value in headers:
            self.send_header(name,value)
        self.send_header('Content-Type',mime)
        self.send_header('Content-Length',str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    def do_GET(self):
        server = self.server
        if self.path == '/sample/score-stream' and server.h5:
            from score_stream import serve_score
            return serve_score(self)
        if self.path=='/sample/score.html':
            score = int((time.monotonic()-server.score_start)//6)%2
            html = (ROOT/'sample'/'score.html').read_text(encoding='utf-8-sig').replace('{away}',str(score))
            return self.reply('text/html; charset=utf-8',html.encode('utf-8'))
        if self.path in SAMPLES:
            mime,file = SAMPLES[self.path]
            return self.reply(mime,(ROOT/'sample'/file).read_bytes())
        match = re.fullmatch(r'/res/([a-f0-9]{64})\.b',self.path)
        if match:
            with server.lock: blob = server.assets.get(match[1])
            if blob is None: return self.send_error(404)
            return self.reply('application/octet-stream',blob)
        if self.path!='/render': return self.send_error(404)
        url = self.headers.get('X-TimeBridge-URL','')
        if not url or len(url)>255: return self.send_error(400)
        if not server.busy.acquire(False): return self.send_error(503)
        try:
            if server.h5 and url in server.h5.urls:
                layout, assets, seconds, tag = server.h5.render(url)
            else:
                deadline = time.monotonic()+25
                data,charset,base = fetch(url,server.origins,deadline,512*1024)
                def load_image(ref):
                    try: return fetch(ref,server.origins,deadline,1024*1024,image=True)[0]
                    except (ValueError,http.client.HTTPException) as exc: raise OSError('image unavailable') from exc
                fonts = [ImageFont.truetype(server.font,n) for n in (20,32)]
                layout, assets, seconds = encode_article(decode_html(data,charset),base,fonts,load_image)
                tag = '"'+hashlib.sha256(layout).hexdigest()+'"'
            if seconds and self.headers.get('If-None-Match')==tag:
                self.send_response(304)
                self.send_header('X-TimeBridge-Refresh',str(seconds))
                self.end_headers()
                return
            server.publish(assets)
        except (OSError,ValueError,LookupError,http.client.HTTPException) as exc:
            self.log_message('Conversion unavailable: %s',exc)
            return self.send_error(422)
        finally:
            server.busy.release()
        self.reply('application/x-timebridge-page',layout, [('ETag',tag),('X-TimeBridge-Refresh',str(seconds))])


if __name__=='__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--bind',default='127.0.0.1')
    parser.add_argument('--port',type=int,default=8081)
    parser.add_argument('--font',default='msyh.ttc')
    parser.add_argument('--origin',action='append',default=[],help='permit a private source origin, e.g. http://192.168.64.1:8081')
    parser.add_argument('--h5-page', action='append', default=[], help='exact URL of a trusted, read-only dynamic page')
    args = parser.parse_args()
    ImageFont.truetype(args.font,20)
    with Converter((args.bind,args.port),args.font,args.origin,args.h5_page) as server:
        print(f'Converter listening on {args.bind}:{server.server_port}',flush=True)
        try: server.serve_forever()
        except KeyboardInterrupt: pass
