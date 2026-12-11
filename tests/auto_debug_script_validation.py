"""Exercise the debug opt-out and parse-failure paths in the signed UI build."""
from pathlib import Path
import shutil
import subprocess
import sys
from tempfile import TemporaryDirectory
import time


def prepare(folder: Path, exe: Path, enabled: bool, line='UNKNOWN_COMMAND') -> Path:
    app = folder / 'TimeBridge.exe'
    shutil.copyfile(exe, app)
    (folder / 'timebridge.ini').write_text(
        f'[Debug]\nauto_develop={"true" if enabled else "false"}\n', encoding='ascii')
    (folder / 'test.tbs').write_text(f'TBDEBUG 1\n{line}\nEXIT\n', encoding='ascii')
    return app


def main(exe: Path) -> None:
    exe = exe.resolve(strict=True)
    with TemporaryDirectory(prefix='tb-script-check-') as temp:
        root = Path(temp)
        disabled = root / 'disabled'
        disabled.mkdir()
        app = prepare(disabled, exe, False)
        process = subprocess.Popen([str(app)], cwd=disabled)
        try:
            time.sleep(2)
            assert not (disabled / 'OUT').exists(), 'auto_develop=false executed the script'
        finally:
            if process.poll() is None:
                process.terminate()
                process.wait(timeout=5)

        for i, line in enumerate(('UNKNOWN_COMMAND', 'CLICK_READER -1 2', 'CLICK_READER 0 768',
                                  'DRAG_READER 1 2 3', 'DRAG_READER 1 2 3 4 5', 'READER_HEIGHT 99', 'READER_HEIGHT 581',
                                  'OPEN video:file:///C:/media.mp4', 'OPEN video:about:blank')):
            invalid = root / f'invalid-{i}'
            invalid.mkdir()
            app = prepare(invalid, exe, True, line)
            code = subprocess.run([str(app)], cwd=invalid, timeout=20, check=False).returncode
            result = invalid / 'OUT' / 'RESULT.TXT'
            assert result.is_file(), f'parser failure did not emit a result (exit={code}): {line}'
            lines = result.read_text(encoding='ascii').splitlines()
            assert lines == ['status=script_invalid', 'line=2', 'screenshots=0'], (line, lines)
        print('PASS: disabled mode emits no debug artifacts; malformed script and reader points report source line')



if __name__ == '__main__':
    main(Path(sys.argv[1]))
