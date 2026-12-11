"""Local TimeBridge fixture runner coordinator. No command execution comes from HTTP."""
from __future__ import annotations

import argparse
import hashlib
import hmac
import json
import os
from pathlib import Path
import re
import secrets
import shutil
import struct
import subprocess
import tempfile
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from ipaddress import IPv4Address, IPv4Network

PUBLISHER = '67965D98433A334F46A689C0E1EFFB4740985257'
FILES = ('TB98.EXE', 'test.tbs', 'timebridge.ini')
LIMIT = 24 * 1024 * 1024
WIRE_LIMIT = LIMIT + 65536
NAMES = re.compile(r'(?:DEBUG\.LOG|RESULT\.TXT|AGENT\.LOG|[0-9]{3}-[1-8]-[A-Za-z0-9_-]{1,32}\.bmp)\Z')
DEVICE = re.compile(r'[a-z0-9][a-z0-9-]{0,31}\Z')
ID = re.compile(r'[0-9a-f]{32}\Z')
DIGEST = re.compile(r'[0-9a-f]{64}\Z')
MAX_JOB = 9_999_999
DIAGNOSTICS = {'STATUS', 'DISK', 'VERSION'}


def sha(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def auth(key: bytes, verb: str, path: str, digest: str) -> str:
    return hmac.digest(key, f'{verb} {path} {digest}'.encode('ascii'), 'sha256').hex()


def atomic_text(path: Path, text: str) -> None:
    fd, tmp = tempfile.mkstemp(dir=path.parent)
    try:
        with os.fdopen(fd, 'w', encoding='ascii', newline='\n') as output:
            output.write(text)
            output.flush()
            os.fsync(output.fileno())
        os.replace(tmp, path)
    finally:
        Path(tmp).unlink(missing_ok=True)


def signed_exe(path: Path, publisher: str) -> None:
    env = dict(os.environ, TB_VERIFY_PATH=str(path.resolve()), TB_VERIFY_PUBLISHER=publisher)
    env.pop('PSModulePath', None)
    subprocess.run(['powershell.exe', '-NoProfile', '-NonInteractive', '-Command',
                    r"Import-Module ($PSHOME + '\Modules\Microsoft.PowerShell.Security\Microsoft.PowerShell.Security.psd1') -ErrorAction Stop; "
                    "$ErrorActionPreference='Stop'; $s=Get-AuthenticodeSignature -LiteralPath $env:TB_VERIFY_PATH; "
                    "if($s.Status -ne 'Valid' -or $s.SignerCertificate.Thumbprint -ne $env:TB_VERIFY_PUBLISHER){exit 1}"],
                   env=env, check=True, timeout=20)


def device_dir(root: Path, device: str) -> Path:
    if not DEVICE.fullmatch(device):
        raise ValueError('Invalid device name')
    return root / device


def register(root: Path, device: str, address: str, port: int, config: Path) -> None:
    if not lan(address) or not 0 < port < 65536:
        raise ValueError('Use a private or loopback IPv4 address and a valid port')
    home = device_dir(root, device)
    home.mkdir(parents=True, exist_ok=True)
    try:
        with (home / 'key').open('x', encoding='ascii') as key_file:
            key_file.write(secrets.token_hex(32))
    except FileExistsError:
        pass
    key = (home / 'key').read_text(encoding='ascii').strip()
    if not DIGEST.fullmatch(key):
        raise ValueError('Invalid enrolled key')
    # Do not print credentials or overwrite an existing agent configuration.
    with config.open('x', encoding='ascii') as ini:
        ini.write(f'[Agent]\nServer={address}\nPort={port}\nDevice={device}\nKey={key}\n')


def list_jobs(home: Path) -> list[Path]:
    return sorted(p for p in home.glob('J[0-9]*-*') if
                  re.fullmatch(r'J[0-9]{7}-[0-9a-f]{32}', p.name) and p.is_dir())


def queue(root: Path, device: str, exe: Path, script: Path, publisher: str, css_wait: int) -> str:
    home = device_dir(root, device)
    if not (home / 'key').is_file():
        raise ValueError('Register the runner first')
    data = script.read_bytes()
    if not 0 < len(data) <= 16384 or b'\0' in data or data.decode('utf-8').splitlines()[0] != 'TBDEBUG 1':
        raise ValueError('Expected a UTF-8 TBDEBUG 1 script up to 16 KiB')
    text = f'[Prerender]\nMode=Local\nCssWaitSeconds={css_wait}\n[Debug]\nauto_develop=true\n'.encode('ascii')
    with tempfile.TemporaryDirectory(prefix='stage-', dir=home) as temp:
        stage = Path(temp) / 'job'
        stage.mkdir()
        signed = stage / FILES[0]
        if not 0 < exe.stat().st_size <= 16 * 1024 * 1024:
            raise ValueError('Invalid executable size')
        shutil.copyfile(exe, signed)
        signed_exe(signed, publisher)
        binary = signed.read_bytes()
        if b'TBDEBUG 1\0' not in binary:
            raise ValueError('Build the browser with -AutoDebug')
        (stage / FILES[1]).write_bytes(data)
        (stage / FILES[2]).write_bytes(text)
        job_id = secrets.token_hex(16)
        with (home / 'queue.lock').open('a+b') as lock:
            # Only local Windows processes queue jobs. Keep the sequence allocation exclusive.
            import msvcrt
            lock.seek(0)
            msvcrt.locking(lock.fileno(), msvcrt.LK_LOCK, 1)
            try:
                old = list_jobs(home)
                seq = int(old[-1].name[1:8]) + 1 if old else 1
                if seq > MAX_JOB:
                    raise ValueError('Runner task sequence exhausted')
                lines = ''.join(f'{len(part)} {sha(part)}\n' for part in (binary, data, text))
                (stage / 'manifest').write_bytes(f'TB1 {seq} {job_id}\n{lines}'.encode('ascii'))
                dest = home / f'J{seq:07d}-{job_id}'
                stage.rename(dest)
            finally:
                lock.seek(0)
                msvcrt.locking(lock.fileno(), msvcrt.LK_UNLCK, 1)
    return job_id


def diagnose(root: Path, device: str, action: str) -> str:
    if action not in DIAGNOSTICS:
        raise ValueError(f'Unsupported diagnostic action: {action}')
    home = device_dir(root, device)
    if not (home / 'key').is_file():
        raise ValueError('Register the runner first')
    pending = home / 'diagnostic.json'
    with (home / 'queue.lock').open('a+b') as lock:
        import msvcrt
        lock.seek(0)
        msvcrt.locking(lock.fileno(), msvcrt.LK_LOCK, 1)
        try:
            if pending.exists():
                raise ValueError('A diagnostic action is already pending')
            request_id = secrets.token_hex(16)
            atomic_text(pending, json.dumps({'id': request_id, 'action': action}) + '\n')
        finally:
            lock.seek(0)
            msvcrt.locking(lock.fileno(), msvcrt.LK_UNLCK, 1)
    return request_id


def unpack_cab(source: Path, target: Path) -> None:
    """Read only the uncompressed, single-folder CAB dialect emitted by tbagent."""
    def read(f, size):
        data = f.read(size)
        if len(data) != size:
            raise ValueError('Incomplete cabinet')
        return data

    with source.open('rb') as f:
        magic, r1, length, r2, files_at, r3, minor, major, folders, count, flags, _, number = struct.unpack(
            '<4s5IBB5H', read(f, 36))
        if (magic != b'MSCF' or any((r1, r2, r3, flags, number)) or length != source.stat().st_size or
                files_at != 44 or (major, minor, folders) != (1, 3, 1) or not 1 <= count <= 16):
            raise ValueError('Unsupported cabinet header')
        data_at, blocks, compression = struct.unpack('<IHH', read(f, 8))
        if not 44 <= data_at <= length or compression:
            raise ValueError('Unsupported cabinet folder')
        members = []
        offset = 0
        seen = set()
        for _ in range(count):
            size, start, folder, _, _, attr = struct.unpack('<II4H', read(f, 16))
            name = bytearray()
            while len(name) < 64:
                ch = read(f, 1)
                if ch == b'\0':
                    break
                name.extend(ch)
            entry = name.decode('ascii')
            if (f.tell() > data_at or not NAMES.fullmatch(entry) or entry.lower() in seen or
                    folder or attr != 0x20 or start != offset or size > LIMIT - offset):
                raise ValueError('Invalid cabinet member')
            seen.add(entry.lower())
            members.append((entry, size))
            offset += size
        if f.tell() != data_at or not offset or blocks != (offset + 32767) // 32768:
            raise ValueError('Invalid cabinet data size')
        data = b''
        pos = consumed = 0
        for name, member_size in members:
            with (target / name).open('xb') as output:
                while member_size:
                    if pos == len(data):
                        check, stored, plain = struct.unpack('<IHH', read(f, 8))
                        expected = min(32768, offset - consumed)
                        if check or not expected or stored != expected or plain != stored:
                            raise ValueError('Invalid cabinet data block')
                        data = read(f, stored)
                        consumed += stored
                        pos = 0
                    n = min(member_size, len(data) - pos)
                    output.write(data[pos:pos + n])
                    pos += n
                    member_size -= n
        if consumed != offset or f.tell() != length or pos != len(data):
            raise ValueError('Trailing cabinet data')


class Handler(BaseHTTPRequestHandler):
    def setup(self):
        super().setup()
        self.connection.settimeout(15)

    def log_message(self, *_):
        pass

    def send_bytes(self, code, data=b'', key=None):
        self.send_response(code)
        self.send_header('Content-Length', str(len(data)))
        self.send_header('Cache-Control', 'no-store')
        if key:
            self.send_header('X-TB-Reply', auth(key, 'R', self.path, sha(data)))
        self.end_headers()
        try:
            self.wfile.write(data)
        except OSError:
            # Interrupted uploads can close their socket before the error reply.
            pass

    def authorized(self, verb):
        parts = self.path.split('/')
        if len(self.path) > 220 or len(parts) < 4 or parts[:2] != ['', 'v1'] or not DEVICE.fullmatch(parts[2]):
            return None
        if not self.path.isascii() or not re.fullmatch(r'[A-Za-z0-9/-]+', self.path):
            return None
        home = self.server.root / parts[2]
        try:
            key = bytes.fromhex((home / 'key').read_text(encoding='ascii').strip())
        except (OSError, ValueError):
            return None
        mac = self.headers.get('X-TB-Auth', '')
        digest = self.headers.get('X-TB-SHA256', '')
        if (len(key) != 32 or not DIGEST.fullmatch(mac) or
                (digest != '-' if verb == 'GET' else not DIGEST.fullmatch(digest)) or
                not hmac.compare_digest(mac, auth(key, verb, self.path, digest))):
            return None
        return parts[3:], home, key, digest

    @staticmethod
    def find_job(home, job_id):
        if ID.fullmatch(job_id):
            return next((p for p in list_jobs(home) if p.name.endswith('-' + job_id)), None)
        return None

    def do_GET(self):
        info = self.authorized('GET')
        if info is None:
            return self.send_bytes(403)
        parts, home, key, _ = info
        if parts == ['diagnostic']:
            pending = home / 'diagnostic.json'
            try:
                item = json.loads(pending.read_text(encoding='ascii'))
                if not ID.fullmatch(item['id']) or item['action'] not in DIAGNOSTICS:
                    raise ValueError('Invalid queued diagnostic')
            except FileNotFoundError:
                return self.send_bytes(204)
            except (OSError, ValueError, KeyError, TypeError):
                return self.send_bytes(500)
            return self.send_bytes(200, f"D1 {item['id']} {item['action']}\n".encode('ascii'), key)
        if len(parts) == 3 and parts[0] == 'next' and re.fullmatch(r'[0-9]{1,7}', parts[1]):
            cursor = int(parts[1])
            job = next((p for p in list_jobs(home) if int(p.name[1:8]) > cursor), None)
            return self.send_bytes(200, (job / 'manifest').read_bytes(), key) if job else self.send_bytes(204)
        if len(parts) == 3 and parts[0] == 'file' and parts[2] in ('0', '1', '2'):
            job = self.find_job(home, parts[1])
            if job:
                source = job / FILES[int(parts[2])]
                with source.open('rb') as f:
                    self.send_response(200)
                    self.send_header('Content-Length', str(source.stat().st_size))
                    self.send_header('Cache-Control', 'no-store')
                    self.end_headers()
                    shutil.copyfileobj(f, self.wfile, 32768)
                return
        if (len(parts) == 5 and parts[0] == 'beat' and parts[2] in ('run', 'pack', 'upload') and
                re.fullmatch(r'[0-9]{1,10}', parts[3]) and re.fullmatch(r'[0-9]{1,10}-[0-9]{1,10}', parts[4])):
            job = self.find_job(home, parts[1])
            if job:
                self.server.note_beat(home.name, job, parts[2], int(parts[3]), parts[4])
                return self.send_bytes(200, b'cancel\n' if (job / 'cancel').is_file() else b'continue\n', key)
        return self.send_bytes(404)

    def do_POST(self):
        info = self.authorized('POST')
        if info is None:
            return self.send_bytes(403)
        parts, home, key, digest = info
        if len(parts) == 2 and parts[0] == 'diagnostic' and ID.fullmatch(parts[1]):
            lengths = self.headers.get_all('Content-Length', [])
            if (len(lengths) != 1 or not re.fullmatch(r'[0-9]{1,4}', lengths[0]) or
                    self.headers.get('Transfer-Encoding')):
                return self.send_bytes(400)
            length = int(lengths[0])
            if not 1 <= length <= 512:
                return self.send_bytes(413)
            data = self.rfile.read(length)
            if len(data) != length or not hmac.compare_digest(sha(data), digest):
                return self.send_bytes(422)
            try:
                text = data.decode('ascii')
                result = home / f'diagnostic-{parts[1]}.txt'
                if result.exists():
                    same = result.read_text(encoding='ascii') == text
                    return self.send_bytes(200 if same else 409, b'ok\n' if same else b'', key if same else None)
                pending = home / 'diagnostic.json'
                item = json.loads(pending.read_text(encoding='ascii'))
                if item['id'] != parts[1] or item['action'] not in DIAGNOSTICS:
                    return self.send_bytes(409)
                atomic_text(result, text)
                pending.unlink()
                return self.send_bytes(200, b'ok\n', key)
            except (OSError, UnicodeError, ValueError, KeyError, TypeError):
                return self.send_bytes(422)
        job = self.find_job(home, parts[1]) if len(parts) == 2 and parts[0] == 'result' else None
        lengths = self.headers.get_all('Content-Length', [])
        if (not job or len(lengths) != 1 or not re.fullmatch(r'[0-9]{1,8}', lengths[0]) or
                self.headers.get('Transfer-Encoding')):
            return self.send_bytes(400)
        length = int(lengths[0])
        if not 44 <= length <= WIRE_LIMIT:
            return self.send_bytes(413)
        try:
            with tempfile.TemporaryDirectory(prefix='receive-', dir=job) as tmp:
                stage = Path(tmp) / 'verified'
                stage.mkdir()
                cab = stage / 'result.cab'
                calculated = hashlib.sha256()
                with cab.open('xb') as f:
                    remaining = length
                    while remaining:
                        data = self.rfile.read(min(remaining, 32768))
                        if not data:
                            raise ValueError('Incomplete upload')
                        f.write(data)
                        calculated.update(data)
                        remaining -= len(data)
                if not hmac.compare_digest(calculated.hexdigest(), digest):
                    return self.send_bytes(422)
                destination = job / 'result'
                with self.server.lock:
                    if destination.is_dir():
                        same = (destination / 'result.sha256').read_text().split()[0] == digest
                        return self.send_bytes(200 if same else 409, b'ok\n' if same else b'', key if same else None)
                    unpack_cab(cab, stage)
                    atomic_text(stage / 'result.sha256', f'{digest}  result.cab\n')
                    stage.rename(destination)
                return self.send_bytes(200, b'ok\n', key)
        except (OSError, ValueError):
            return self.send_bytes(422)


def lan(value: str) -> bool:
    ip = IPv4Address(value)
    return any(ip in IPv4Network(net) for net in ('127.0.0.0/8', '192.168.0.0/16', '172.16.0.0/12', '10.0.0.0/8'))


class Coordinator(ThreadingHTTPServer):
    daemon_threads = True

    def __init__(self, address, root: Path):
        super().__init__(address, Handler)
        self.root = root
        self.lock = threading.Lock()
        self.last = {}
        self.recent_beats = {}
        self.last_reset = {}

    def note_beat(self, device, job, phase, disk_mib, request_id):
        with self.lock:
            requests = self.recent_beats.setdefault(device, {})
            # A recorded heartbeat cannot keep moving the watchdog deadline.
            if request_id in requests:
                return
            requests[request_id] = None
            if len(requests) > 512:
                requests.pop(next(iter(requests)))
            self.last[device] = (job, phase, time.monotonic(), request_id)
            atomic_text(job / 'status.json', json.dumps({'phase': phase, 'free_mib': disk_mib,
                        'seen_utc': time.strftime('%Y-%m-%dT%H:%M:%SZ', time.gmtime())}) + '\n')

    def watchdog(self, device, vmrun: Path, vmx: Path, delay: int, stop: threading.Event):
        while not stop.wait(5):
            with self.lock:
                sample = self.last.get(device)
            if sample is None:
                continue
            job, phase, since, _ = sample
            marker = job / 'reset.json'
            if (phase != 'run' or time.monotonic() - since < delay or marker.exists() or
                    (job / 'result').exists() or (job / 'cancel').exists()):
                continue
            now = time.time()
            cooldown = self.last_reset.get(device, 0.0)
            cooldown_file = device_dir(self.root, device) / 'reset-cooldown.json'
            try:
                cooldown = max(cooldown, float(json.loads(cooldown_file.read_text())['time']))
            except (OSError, ValueError, KeyError, TypeError):
                pass
            if now - cooldown < delay:
                continue
            try:
                listed = subprocess.run([str(vmrun), 'list'], check=True, capture_output=True,
                                        text=True, timeout=15).stdout
                # Never start a guest or reset one other than this exact registered path.
                if not any(Path(line.strip()).resolve() == vmx for line in listed.splitlines()[1:] if line.strip()):
                    continue
                subprocess.run([str(vmrun), 'captureScreen', str(vmx), str(job / 'vm-before-reset.png')],
                               capture_output=True, timeout=15, check=False)
            except (OSError, subprocess.SubprocessError):
                continue
            with self.lock:
                if self.last.get(device) != sample or (job / 'result').exists() or (job / 'cancel').exists():
                    continue
                # Reserve the single attempt before issuing the command.
                atomic_text(marker, '{"state":"attempting"}\n')
                self.last_reset[device] = time.time()
                atomic_text(cooldown_file, json.dumps({'time': self.last_reset[device]}) + '\n')
            try:
                result = subprocess.run([str(vmrun), 'reset', str(vmx), 'hard'], capture_output=True, timeout=30)
                outcome = {'state': 'issued' if result.returncode == 0 else 'failed', 'exit': result.returncode}
            except (OSError, subprocess.SubprocessError):
                outcome = {'state': 'failed'}
            outcome['time_utc'] = time.strftime('%Y-%m-%dT%H:%M:%SZ', time.gmtime())
            atomic_text(marker, json.dumps(outcome) + '\n')


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('--root', type=Path, default=Path('build/auto-debug'))
    sub = cli.add_subparsers(dest='action', required=True)
    enrol = sub.add_parser('register')
    enrol.add_argument('device')
    enrol.add_argument('address')
    enrol.add_argument('config', type=Path)
    enrol.add_argument('--port', type=int, default=8089)
    run = sub.add_parser('serve')
    run.add_argument('--bind', default='127.0.0.1')
    run.add_argument('--port', type=int, default=8089)
    run.add_argument('--vm-device')
    run.add_argument('--vmx', type=Path)
    run.add_argument('--vmrun', type=Path)
    run.add_argument('--reset-after', type=int, default=120)
    add = sub.add_parser('queue')
    add.add_argument('device')
    add.add_argument('exe', type=Path)
    add.add_argument('script', type=Path)
    add.add_argument('--publisher', default=PUBLISHER)
    add.add_argument('--css-wait', type=int, default=8, choices=range(8, 31))
    for name in ('status', 'cancel'):
        cmd = sub.add_parser(name)
        cmd.add_argument('device')
        cmd.add_argument('job')
    diag = sub.add_parser('diagnose')
    diag.add_argument('device')
    diag.add_argument('diagnostic_action', choices=sorted(DIAGNOSTICS))
    diag_status = sub.add_parser('diagnostic-status')
    diag_status.add_argument('device')
    diag_status.add_argument('request')
    args = cli.parse_args()
    try:
        if args.action == 'register':
            register(args.root, args.device, args.address, args.port, args.config)
        elif args.action == 'queue':
            print(queue(args.root, args.device, args.exe, args.script, args.publisher.upper(), args.css_wait))
        elif args.action == 'diagnose':
            print(diagnose(args.root, args.device, args.diagnostic_action.upper()))
        elif args.action == 'diagnostic-status':
            if not ID.fullmatch(args.request):
                raise ValueError('Invalid diagnostic request ID')
            result = device_dir(args.root, args.device) / f'diagnostic-{args.request}.txt'
            print(result.read_text(encoding='ascii') if result.is_file() else 'pending')
        elif args.action in ('status', 'cancel'):
            job = Handler.find_job(device_dir(args.root, args.device), args.job)
            if not job:
                raise ValueError('Unknown job')
            if args.action == 'cancel':
                atomic_text(job / 'cancel', 'cancel\n')
            else:
                for filename in ('status.json', 'reset.json', 'result/AGENT.LOG',
                                  'result/RESULT.TXT', 'result/DEBUG.LOG'):
                    path = job / filename
                    if path.is_file():
                        print(path.read_text(encoding='ascii', errors='replace'))
        else:
            if not lan(args.bind):
                raise ValueError('Bind to a private or loopback IPv4 address')
            with Coordinator((args.bind, args.port), args.root) as service:
                stopped = threading.Event()
                if any((args.vm_device, args.vmx, args.vmrun)):
                    if not all((args.vm_device, args.vmx, args.vmrun)) or args.reset_after < 90:
                        raise ValueError('Provide the registered machine, VMX, vmrun and at least 90 seconds')
                    if not (device_dir(args.root, args.vm_device) / 'key').is_file():
                        raise ValueError('Register the VM runner first')
                    vmx = args.vmx.resolve(strict=True)
                    vmrun = args.vmrun.resolve(strict=True)
                    if vmx.suffix.lower() != '.vmx' or vmrun.name.lower() != 'vmrun.exe':
                        raise ValueError('Invalid VMX or vmrun path')
                    threading.Thread(target=service.watchdog,
                                     args=(args.vm_device, vmrun, vmx, args.reset_after, stopped), daemon=True).start()
                try:
                    print(f'Listening on {args.bind}:{service.server_port}', flush=True)
                    service.serve_forever()
                finally:
                    stopped.set()
    except (OSError, ValueError, subprocess.SubprocessError) as error:
        cli.exit(1, f'{error}\n')


if __name__ == '__main__':
    main()
