"""Drive the signed fMP4 Range probe against local HTTP, HTTPS and the Win98 VM."""
import argparse
from collections import defaultdict
from contextlib import contextmanager
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import os
from pathlib import Path
import re
import ssl
import struct
import subprocess
import sys
import tempfile
from threading import Thread
import time

ROOT = Path(__file__).resolve().parents[1]
EXE = ROOT / 'build/test_media_http.exe'
AV_TLS_EXE = ROOT / 'build/test_media_network_av_tls_fixture.exe'
AV_EXE = ROOT / 'build/test_media_network_av.exe'
PROBE_SCRIPT = ROOT / 'tests/auto-debug/media-http-smoke.tbs'
PREFIX = 48 * 1024
PADDING = 70 * 1024


def fixture():
    original = bytearray((ROOT / 'tests/fixtures/media-colorbars.mp4').read_bytes())
    def boxes(start, end):
        while start < end:
            n, name = struct.unpack_from('>I4s', original, start)
            assert n >= 8 and start+n <= end
            yield start, n, name
            start += n
    mdat = None
    for at, n, tag in boxes(0, len(original)):
        if tag == b'moof':
            for child, size, name in boxes(at+8, at+n):
                if name != b'traf':
                    continue
                for i, _, leaf in boxes(child+8, child+size):
                    if leaf == b'tfhd':
                        assert original[i+11] & 1, 'Fixture must declare absolute base data offset'
                        base, = struct.unpack_from('>Q', original, i+16)
                        struct.pack_into('>Q', original, i+16, base+PREFIX)
        elif tag == b'mdat':
            mdat = at, n
    at, n = mdat
    struct.pack_into('>I', original, at, n+PADDING)
    original[at+n:at+n] = bytes(PADDING)
    return struct.pack('>I4s', PREFIX, b'free') + bytes(PREFIX-8) + original


BODY = fixture()
SEQUENTIAL = ('partial_untagged', 'weak', 'sequence_short', 'sequence_cancel',
              'sequence_incomplete', 'sequence_unframed', 'sequence_tail',
              'sequence_probe_close', 'sequence_probe_slow', 'sequence_reuse_closed')


class Origin(BaseHTTPRequestHandler):
    protocol_version = 'HTTP/1.1'

    def log_message(self, *_):
        pass

    def handle(self):
        try:
            super().handle()
        except (ConnectionError, ssl.SSLError):
            pass  # the negative fixtures intentionally close sockets early

    def do_GET(self):
        mode = self.path[1:]
        if mode in ('page', 'busy'):
            if mode == 'busy':
                self.server.busy.set()
                time.sleep(.6)
            data = b'<!doctype html><title>Range probe</title><article><h1>Reading after network video</h1></article>'
            self.send_response(200)
            self.send_header('Content-Type', 'text/html; charset=utf-8')
            self.send_header('Content-Length', len(data))
            self.end_headers()
            self.wfile.write(data)
            return
        body = self.server.media_bodies.get(mode, BODY)
        start, last_byte = re.fullmatch(r'bytes=(\d+)-(\d*)', self.headers['Range']).groups()
        start, end = int(start), int(last_byte) if last_byte else None
        with self.server.trace_lock:
            history = self.server.trace[mode]
            history.append((start, end, self.headers.get('If-Match'), self.client_address[1]))
            bad = len(history) == 3
        assert self.headers.get('Accept-Encoding') == 'identity'
        assert self.headers.get('Cookie') is None and self.headers.get('Authorization') is None
        if mode == 'unranged' or end is None:
            assert start == 0 and self.headers.get('If-Match') is None
            assert mode == 'unranged' or mode in SEQUENTIAL
            if mode == 'sequence_reuse_closed' and len(history) == 2:
                self.close_connection = True
                return
            data = body[:32768] if mode == 'sequence_incomplete' else body
            self.send_response(200 if mode in ('unranged', 'sequence_unframed') else 206)
            if mode not in ('unranged', 'sequence_unframed'):
                self.send_header('Content-Range', f'bytes 0-{len(data)-1}/{len(body)}')
            if mode != 'sequence_unframed':
                self.send_header('Content-Length', len(data))
            self.send_header('Connection', 'close')
            self.end_headers()
            self.close_connection = True
            if mode == 'sequence_cancel':
                self.wfile.write(data[:-40000])
                time.sleep(2.5)
            elif mode == 'sequence_short':
                self.wfile.write(data[:-1024])  # truncate inside the last mdat
            elif mode == 'sequence_tail':
                self.wfile.write(data[:-3])  # truncate inside the trailing mfra
            else:
                self.wfile.write(data)
            return
        if mode == 'ignore' and bad:
            self.send_response(200)
            self.send_header('Content-Length', len(BODY))
            self.send_header('Connection', 'close')
            self.end_headers()  # no full-body download should be attempted
            self.close_connection = True
            return
        if (mode == 'precondition' and bad) or mode == 'redirect':
            self.send_response(302 if mode == 'redirect' else 412)
            if mode == 'redirect':
                self.send_header('Location', '/not-requested')
            self.send_header('Content-Length', 0)
            self.end_headers()
            return
        last = min(end, len(body)-1)
        data = body[start:last+1]
        if mode in SEQUENTIAL:
            data = bytes(len(data))  # the rejected response must never reach the demuxer
        assert start <= last
        self.send_response(206)
        total = len(body) + (mode == 'resized' and bad)
        self.send_header('Content-Range', f'bytes {start + (mode == "shift" and bad)}-{last}/{total}')
        self.send_header('Content-Length', len(data))
        if mode == 'ambiguous':
            self.send_header('Transfer-Encoding', 'chunked')
        if mode == 'encoded':
            self.send_header('Content-Encoding', 'gzip')
        changed = (mode in ('changed', 'break') and bad) or (mode == 'retry_changed' and len(history) == 4)
        tag = 'W/"original"' if mode == 'weak' else '"different"' if changed else '"original"'
        untagged = mode in ('whole', 'whole_window', 'truncated_whole') or mode in SEQUENTIAL and mode != 'weak'
        if not (untagged or mode == 'missing_validator' and bad):
            self.send_header('ETag', tag)
        truncate = (mode == 'truncated_whole' or
                    (mode in ('short', 'recover', 'retry_changed') and bad) or
                    (mode == 'short' and len(history) == 4))
        if mode in ('close', 'sequence_probe_close') or truncate:
            self.send_header('Connection', 'close')
            self.close_connection = True
        self.end_headers()
        try:
            if mode == 'sequence_probe_slow':
                self.wfile.write(data[:512])
                time.sleep(2.5)
                return
            if mode in ('buffer', 'abort') and bad:
                self.wfile.write(data[:1024])
                if mode == 'abort':
                    self.server.stalled.set()
                time.sleep(2.35)
                self.wfile.write(data[1024:])
                return
            if mode == 'interrupted' and bad:
                self.wfile.write(data[:1024])
                time.sleep(2.5)  # the probe must cancel the pending read before this ends
                return
            self.wfile.write(data[:-3] if truncate else data)
        except (ConnectionError, ssl.SSLError):
            pass  # expected when intentionally corrupted headers are rejected


@contextmanager
def origin(bind, port, tls=None, media_bodies=None):
    from threading import Event, Lock
    with ThreadingHTTPServer((bind, port), Origin) as srv:
        if tls:
            srv.socket = tls.wrap_socket(srv.socket, server_side=True)
        small = (ROOT/'tests/fixtures/media-buffer-colors.mp4').read_bytes()
        padding = 32768 - len(small)
        exact = small + struct.pack('>I4s', padding, b'free') + bytes(padding-8)
        srv.media_bodies = {'whole': small, 'whole_window': exact, 'truncated_whole': small,
                            **(media_bodies or {})}
        srv.trace = defaultdict(list)
        srv.trace_lock = Lock()
        srv.stalled = Event()
        srv.busy = Event()
        t = Thread(target=srv.serve_forever, daemon=True)
        t.start()
        try:
            yield srv
        finally:
            srv.shutdown()
            t.join()


def check_trace(srv, av=False):
    expected = dict(media=4, close=4, recover=5, retry_changed=4, ignore=3, shift=3, changed=3, resized=3,
                    precondition=3, short=4, interrupted=3,
                    encoded=1, ambiguous=1, redirect=1, cancel=1, whole=1,
                    whole_window=1, truncated_whole=1, missing_validator=3, unranged=1,
                    **dict.fromkeys(SEQUENTIAL, 2))
    expected['sequence_reuse_closed'] = 3
    if av:
        expected = dict(av=4, buffer=4, hold=4, **{'break': 3})
    assert {p: len(q) for p, q in srv.trace.items()} == expected, dict(srv.trace)
    for name, requests in srv.trace.items():
        assert requests[0][:3] == (0, 32767, None), requests
        if name in SEQUENTIAL:
            assert all(row[:3] == (0, None, None) for row in requests[1:]), requests
            split = name in ('sequence_probe_close', 'sequence_probe_slow')
            assert (requests[0][3] != requests[1][3]) == split, requests
            if name == 'sequence_reuse_closed':
                assert requests[2][3] != requests[1][3], requests
            continue
        for start, end, etag, _ in requests[1:]:
            assert start >= PREFIX and start <= end and etag == '"original"', requests
        if len(requests) > 1:
            assert requests[1][:2] == (PREFIX, PREFIX + 32767), requests
            assert requests[2][0] == PREFIX + 32768 and requests[2][1] - requests[2][0] + 1 >= 32768, requests
        if name in ('recover', 'retry_changed', 'short'):
            assert requests[2][:3] == requests[3][:3] and requests[2][3] != requests[3][3], requests
        if name in ('media', 'close', 'av', 'buffer', 'break', 'hold'):
            expected_ports = 4 if name == 'close' else 1
            assert len({q[3] for q in requests}) == expected_ports, requests
    print('PASS: exact ranges, bounded probe drain/reuse, reconnect and cancel, payload verification', flush=True)


def desktop(openssl, av, device):
    with tempfile.TemporaryDirectory() as work:
        variants = [('http', None)]
        if openssl:
            subprocess.run([openssl, 'req', '-x509', '-nodes', '-newkey', 'rsa:2048', '-days', '2',
                            '-subj', '/CN=localhost', '-addext', 'subjectAltName=DNS:localhost',
                            '-keyout', 'key.pem', '-out', 'cacert.pem'], cwd=work, stdout=subprocess.DEVNULL,
                           stderr=subprocess.DEVNULL, check=True)
            tls = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
            tls.minimum_version = tls.maximum_version = ssl.TLSVersion.TLSv1_2
            tls.load_cert_chain(Path(work)/'cacert.pem', Path(work)/'key.pem')
            variants.append(('https', tls))
        command = ['pwsh', '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', 'win32/run.ps1',
                   '-Name', (AV_EXE if av else EXE).name, '-WorkingDirectory', work]
        for protocol, tls in variants:
            with origin('127.0.0.1', 0, tls) as srv:
                env = dict(os.environ, TB_MEDIA_ORIGIN=f'{protocol}://localhost:{srv.server_port}',
                           TB_MEDIA_EXPECT_CERT_FAILURE='0', TB_MEDIA_TEST_DEVICE='1' if device else '0')
                subprocess.run(command, cwd=ROOT, env=env, check=True)
                check_trace(srv, av)
                print(f'{protocol.upper()} fMP4 source passed', flush=True)
                if tls and not av:
                    # The certificate has DNS:localhost but no IP SAN.
                    env['TB_MEDIA_ORIGIN'] = f'https://127.0.0.1:{srv.server_port}'
                    env['TB_MEDIA_EXPECT_CERT_FAILURE'] = '1'
                    subprocess.run(command, cwd=ROOT, env=env, check=True)
                    check_trace(srv)


def run_guest(av, tls=None, exe=None):
    sys.path.insert(0, str(ROOT/'tools/auto_debug'))
    from server import Coordinator, Handler, PUBLISHER, atomic_text, queue
    jobs = ROOT/'build/auto-debug-vm-acceptance'
    address, device = '192.168.64.1', 'win98-vm'
    with origin(address, 8086, tls) as srv, Coordinator((address, 8089), jobs) as coordinator:
        t = Thread(target=coordinator.serve_forever, daemon=True)
        t.start()
        directory = None
        try:
            job = queue(jobs, device, exe or (AV_EXE if av else EXE), PROBE_SCRIPT, PUBLISHER, 30 if av else 8)
            directory = Handler.find_job(jobs/device, job)
            print(directory.name, flush=True)
            results = directory/'result'
            deadline = time.monotonic()+100
            while not (results/'AGENT.LOG').is_file():
                if time.monotonic() >= deadline:
                    raise TimeoutError(f'No result for {directory.name}')
                time.sleep(.4)
            state = (results/'RESULT.TXT').read_text(encoding='ascii')
            print((results/'DEBUG.LOG').read_text(encoding='ascii'), flush=True)
            assert 'status=ok' in state and 'exit=0' in (results/'AGENT.LOG').read_text(encoding='ascii')
            check_trace(srv, av)
            if tls:
                print('PASS: Win98 SE A/V over certificate-verified TLS 1.2 (silent PCM model)', flush=True)
        finally:
            if directory is not None and not (directory/'result'/'AGENT.LOG').is_file():
                atomic_text(directory/'cancel', 'cancel\n')
            coordinator.shutdown()
            t.join()


def guest(av, openssl, faad):
    if not openssl:
        run_guest(av)
        return
    if not av or not faad:
        raise ValueError('For guest TLS, use --av --openssl PATH --faad PATH')
    from tls_fixture import certs
    with tempfile.TemporaryDirectory(prefix='tb-media-tls-') as folder:
        fixture = Path(folder)
        tls, = certs(fixture, openssl, '192.168.64.1')
        subprocess.run(['pwsh', '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', 'tests/check_aac_decode.ps1',
                        '-NetworkAv', '-FaadSource', faad, '-NetworkFixtureCa', str(fixture/'root.pem')],
                       cwd=ROOT, check=True)
        run_guest(True, tls, AV_TLS_EXE)


if __name__ == '__main__':
    cli = argparse.ArgumentParser()
    cli.add_argument('--openssl')
    cli.add_argument('--faad', help='Pinned local FAAD source for the guest TLS fixture build')
    cli.add_argument('--guest', action='store_true')
    cli.add_argument('--av', action='store_true')
    cli.add_argument('--device', action='store_true', help='Use the host waveOut device in the A/V probe')
    args = cli.parse_args()
    if args.guest:
        guest(args.av, args.openssl, args.faad)
    else:
        desktop(args.openssl, args.av, args.device)
