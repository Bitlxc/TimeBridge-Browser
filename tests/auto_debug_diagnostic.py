"""Run authenticated fixed diagnostics through the signed WinINet runner."""
from pathlib import Path
import shutil
import subprocess
import sys
from tempfile import TemporaryDirectory
from threading import Thread

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools' / 'auto_debug'))
from server import Coordinator, diagnose, register


def main(runner_exe: Path) -> None:
    with TemporaryDirectory(prefix='tb-diagnostic-') as temp:
        root = Path(temp) / 'host'
        guest = Path(temp) / 'guest'
        guest.mkdir()
        runner = guest / 'tbagent.exe'
        shutil.copyfile(runner_exe.resolve(strict=True), runner)
        with Coordinator(('127.0.0.1', 0), root) as service:
            Thread(target=service.serve_forever, daemon=True).start()
            register(root, 'win98-vm', '127.0.0.1', service.server_port, guest / 'AGENT.INI')
            with (guest / 'AGENT.INI').open('a', encoding='ascii') as config:
                config.write('Once=1\n')
            try:
                for action in ('STATUS', 'DISK', 'VERSION'):
                    request_id = diagnose(root, 'win98-vm', action)
                    try:
                        diagnose(root, 'win98-vm', 'STATUS')
                    except ValueError as error:
                        assert 'already pending' in str(error)
                    else:
                        raise AssertionError('server accepted overlapping diagnostic requests')
                    process = subprocess.run([str(runner)], cwd=guest, timeout=20, check=False)
                    assert process.returncode == 0, (action, process.returncode)
                    result = root / 'win98-vm' / f'diagnostic-{request_id}.txt'
                    assert result.is_file(), action
                    text = result.read_text(encoding='ascii')
                    assert f'action={action} ' in text, (action, text)
                    assert not (root / 'win98-vm' / 'diagnostic.json').exists()
                print('PASS: signed WinINet runner completed authenticated STATUS, DISK and VERSION actions')
            finally:
                service.shutdown()


if __name__ == '__main__':
    main(Path(sys.argv[1]))
