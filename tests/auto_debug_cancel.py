"""Verify a queued cancellation closes a live browser and returns its report."""
from http.server import ThreadingHTTPServer
from pathlib import Path
import shutil
import subprocess
import sys
from tempfile import TemporaryDirectory
from threading import Thread
import time

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tests'))
sys.path.insert(0, str(ROOT / 'tools' / 'auto_debug'))
from auto_debug_window import Fixture, FixtureServer
from server import Coordinator, PUBLISHER, queue, register


class SlowFixture(Fixture):
    def do_GET(self):
        if self.path != '/slow':
            return super().do_GET()
        time.sleep(25)
        body = b'<article><h1>Slow response</h1></article>'
        self.send_response(200)
        self.send_header('Content-Type', 'text/html; charset=utf-8')
        self.send_header('Content-Length', str(len(body)))
        self.end_headers()
        self.wfile.write(body)


def main(exe: Path) -> None:
    with TemporaryDirectory(prefix='tb-cancel-') as temp:
        root = Path(temp)
        host, runner = root / 'host', root / 'runner'
        runner.mkdir()
        shutil.copyfile(ROOT / 'build' / 'tbagent.exe', runner / 'tbagent.exe')
        script = root / 'cancel.tbs'
        with FixtureServer(('127.0.0.1', 0), SlowFixture) as fixture, \
                Coordinator(('127.0.0.1', 0), host) as coordinator:
            for server in (fixture, coordinator):
                Thread(target=server.serve_forever, daemon=True).start()
            register(host, 'cancel-vm', '127.0.0.1', coordinator.server_port, runner / 'AGENT.INI')
            (runner / 'AGENT.INI').write_text(
                (runner / 'AGENT.INI').read_text(encoding='ascii') + 'Once=1\n', encoding='ascii')
            script.write_text(
                f'TBDEBUG 1\nOPEN http://127.0.0.1:{fixture.server_port}/slow\n'
                'WAIT FIRST_PAINT 60000\nEXIT\n', encoding='ascii')
            try:
                job_id = queue(host, 'cancel-vm', exe.resolve(strict=True), script, PUBLISHER, 8)
                job = next((host / 'cancel-vm').glob(f'*-{job_id}'))
                process = subprocess.Popen([str(runner / 'tbagent.exe')], cwd=runner)
                try:
                    deadline = time.monotonic() + 15
                    while time.monotonic() < deadline:
                        status = job / 'status.json'
                        if status.is_file() and '"phase": "run"' in status.read_text(encoding='ascii'):
                            break
                        if process.poll() is not None:
                            raise AssertionError('runner exited before executing the browser')
                        time.sleep(0.1)
                    else:
                        raise AssertionError('runner did not publish its run heartbeat')
                    (job / 'cancel').write_text('cancel\n', encoding='ascii')
                    assert process.wait(timeout=30) == 0
                finally:
                    if process.poll() is None:
                        process.terminate()
                        process.wait(timeout=5)
                assert 'state=cancelled' in (job / 'result' / 'AGENT.LOG').read_text(encoding='ascii')
                assert 'status=cancelled' in (job / 'result' / 'RESULT.TXT').read_text(encoding='ascii')
                print('PASS: authenticated cancellation closed the browser and returned a cancelled CAB')
            finally:
                coordinator.shutdown()
                fixture.shutdown()


if __name__ == '__main__':
    main(Path(sys.argv[1]))
