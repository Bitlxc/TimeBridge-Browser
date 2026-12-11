"""Drive the real address control against loopback HTTP and TLS 1.2 servers."""
import argparse
import ctypes as ct
from ctypes import wintypes as wt
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
import re
import shutil
import socket
import ssl
import subprocess
import tempfile
import threading
import time

class Site(BaseHTTPRequestHandler):
    def do_GET(self):
        if self.path == '/redirect':
            self.send_response(302); self.send_header('Location', '/page'); self.end_headers(); return
        if self.path == '/page':
            self.send_response(200); self.send_header('Transfer-Encoding', 'chunked')
            self.send_header('Content-Type', 'text/html; charset=UTF-8'); self.end_headers()
            for piece in [b'<html><head><title>hidden</title></head><p>Time', b'Bridge online</p><a href="/next">Next</a></html>']:
                self.wfile.write(b'%x\r\n' % len(piece) + piece + b'\r\n')
            self.wfile.write(b'0\r\n\r\n'); return
        if self.path == '/slow':
            time.sleep(1)
        data = b'Second page' if self.path == '/next' else b'Other page'
        if self.path == '/long':
            data = b'Long reading line\r\n' * 400
        self.send_response(200); self.send_header('Content-Type','text/plain')
        self.send_header('Content-Length', str(len(data)+(10 if self.path=='/short' else 0)))
        self.end_headers()
        try: self.wfile.write(data)
        except OSError: pass
    def log_message(self, *args): pass

def until(fn, timeout=12):
    start=time.monotonic()
    while time.monotonic()-start<timeout:
        result=fn()
        if result: return result
        time.sleep(.04)
    raise AssertionError(f'timeout waiting for {fn}')

ui=ct.windll.user32
send=ui.SendMessageA
send.argtypes=[wt.HWND,wt.UINT,ct.c_size_t,ct.c_ssize_t]
send.restype=ct.c_ssize_t

def handles(parent,pid):
    result=[]
    @ct.WINFUNCTYPE(wt.BOOL,wt.HWND,wt.LPARAM)
    def collect(hwnd,_):
        owner=wt.DWORD(); ui.GetWindowThreadProcessId(hwnd,ct.byref(owner))
        if owner.value==pid:
            name=ct.create_string_buffer(80); ui.GetClassNameA(hwnd,name,80)
            result.append((hwnd,name.value.lower()))
        return True
    if parent: ui.EnumChildWindows(parent,collect,0)
    else: ui.EnumWindows(collect,0)
    return result

def verify(exe):
    proc=subprocess.Popen([exe],cwd=exe.parent)
    try:
        window=until(lambda:next((h for h,c in handles(None,proc.pid) if c==b'timebridgeminimal98'),0))
        def control(name,visible=False):
            return next((h for h,c in handles(window,proc.pid) if c==name and (not visible or ui.IsWindowVisible(h))),0)
        def click(x,y):
            send(window,0x201,1,x|(y<<16)); send(window,0x202,0,x|(y<<16))
        def nav(url):
            def focus():
                click(510,23); return control(b'edit',True) if ui.IsWindowVisible(address) else 0
            until(focus); buf=ct.create_string_buffer(url.encode()); send(address,0xc,0,ct.addressof(buf)); send(address,0x102,13,0)
        def text():
            for h,c in handles(window,proc.pid):
                if c==b'edit' and h!=address:
                    buf=ct.create_string_buffer(2048); send(h,0xd,len(buf),ct.addressof(buf)); return buf.value.decode('mbcs','replace')
            return ''
        def expect(value, timeout=12):
            try: until(lambda:value.lower() in text().lower(), timeout)
            except AssertionError: raise AssertionError(f'expected {value!r}, got {text()!r}')
        address=until(lambda:control(b'edit'))
        nav(http+'/redirect'); expect('TimeBridge online'); assert 'hidden' not in text()
        combo=until(lambda:control(b'combobox')); send(combo,0x14e,1,0); send(window,0x111,9<<16,combo)
        expect('Second page'); click(193,23); expect('TimeBridge online')
        rail = control(b'timebridgescroll')
        assert rail and not ui.IsWindowVisible(rail), 'short page has a visible track'
        nav(http+'/long'); expect('Long reading line')
        rail = until(lambda:control(b'timebridgescroll', True))
        reader = next(h for h,c in handles(window,proc.pid) if c==b'edit' and h!=address)
        assert not ui.GetWindowLongW(reader,-16) & 0x200000, 'native vertical scrollbar still enabled'
        first = lambda: send(reader,0xce,0,0)
        send(reader,0x20a,(-120 & 65535)<<16,0)
        assert first()==3, first()
        send(window,0x100,0x22,0); assert first()>3
        send(window,0x100,0x24,0); assert first()==0
        send(rail,0x201,1,5|(2<<16)); send(rail,0x200,1,5|(600<<16)); send(rail,0x202,0,5|(600<<16))
        bottom=first(); assert bottom>350, bottom
        send(window,0x100,0x23,0); assert first()==bottom
        nav(http+'/next'); expect('Second page'); assert not control(b'timebridgescroll',True)
        click(193,23); expect('Long reading line'); assert send(next(h for h,c in handles(window,proc.pid) if c==b'edit' and h!=address),0xce,0,0)==bottom
        print('PASS auto-hide, wheel, paging, drag to bottom, history scroll restore',flush=True)
        nav(http+'/short'); expect('Incomplete response body')
        nav(http+'/slow'); nav(http+'/next'); expect('Second page'); time.sleep(1.2); expect('Second page')
        nav(https+'/next'); expect('Second page')
        nav(https.replace('localhost','127.0.0.1')+'/next'); expect('certificate')
        if args.stalled_tls:
            with socket.socket() as listener:
                listener.bind(('127.0.0.1', 0))
                listener.listen(1)
                listener.settimeout(5)
                port = listener.getsockname()[1]
                nav(f'https://127.0.0.1:{port}/')
                with listener.accept()[0] as peer:
                    peer.settimeout(5)
                    assert peer.recv(1) == b'\x16', 'expected TLS handshake record'
                    expect('TLS handshake timed out', timeout=22)
                    detail = text()
                    match = re.search(
                        rf'TLS handshake timed out \(127\.0\.0\.1:{port}, '
                        r'DNS (\d+) ms, TCP (\d+) ms, TLS (\d+) ms, '
                        r'sent ([1-9]\d*) B, received 0 B\)', detail)
                    assert match, detail
                    assert int(match[3]) >= 10000, detail
                    print('PASS stalled TLS detail', detail, flush=True)
        if args.public:
            nav('https://example.com/'); expect('documentation examples')
            print('PASS public HTTPS reading view',flush=True)
        print('PASS redirect, chunked HTML, page link, Back, truncated length, superseded request, TLS 1.2, hostname rejection',flush=True)
    finally:
        if proc.poll() is None:
            for h,c in handles(None,proc.pid):
                if c==b'timebridgeminimal98': ui.PostMessageA(h,0x10,0,0)
            try: proc.wait(timeout=3)
            except subprocess.TimeoutExpired: proc.kill(); proc.wait()

if __name__=='__main__':
    ap=argparse.ArgumentParser(); ap.add_argument('exe',type=Path); ap.add_argument('--openssl',default='openssl'); ap.add_argument('--public',action='store_true'); ap.add_argument('--stalled-tls',action='store_true'); args=ap.parse_args()
    with tempfile.TemporaryDirectory() as d:
        work=Path(d); exe=work/args.exe.name; shutil.copyfile(args.exe,exe)
        def openssl(*cmd):
            subprocess.run([args.openssl,*cmd],cwd=work,check=True,stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL)
        openssl('req','-x509','-newkey','rsa:2048','-nodes','-subj','/CN=TimeBridge fixture CA','-days','2','-keyout','ca.key','-out','cacert.pem','-addext','basicConstraints=critical,CA:TRUE')
        openssl('req','-newkey','rsa:2048','-nodes','-subj','/CN=localhost','-keyout','host.key','-out','host.csr')
        (work/'ext').write_text('subjectAltName=DNS:localhost\nbasicConstraints=CA:FALSE\nextendedKeyUsage=serverAuth\n')
        openssl('x509','-req','-in','host.csr','-CA','cacert.pem','-CAkey','ca.key','-CAcreateserial','-days','2','-extfile','ext','-out','host.pem')
        with ThreadingHTTPServer(('127.0.0.1',0),Site) as plain, ThreadingHTTPServer(('127.0.0.1',0),Site) as secure:
            ctx=ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER); ctx.maximum_version=ssl.TLSVersion.TLSv1_2; ctx.load_cert_chain(work/'host.pem',work/'host.key'); secure.socket=ctx.wrap_socket(secure.socket,server_side=True)
            http=f'http://127.0.0.1:{plain.server_port}'; https=f'https://localhost:{secure.server_port}'
            for server in [plain,secure]: threading.Thread(target=server.serve_forever,daemon=True).start()
            try: verify(exe)
            finally: plain.shutdown(); secure.shutdown()
