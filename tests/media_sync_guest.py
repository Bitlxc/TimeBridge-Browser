"""Run the signed local A/V cue probe on the registered Win98 SE VM."""
import argparse
from pathlib import Path
import re
import sys
import tempfile
from threading import Thread
import time

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools/auto_debug'))
from server import Coordinator, Handler, PUBLISHER, atomic_text, queue


def check(exe, device, player=False):
    bind, guest = '192.168.64.1', 'win98-vm'
    home = ROOT / 'build/auto-debug-vm-acceptance'
    with tempfile.TemporaryDirectory(prefix='tb-av-sync-') as folder, Coordinator((bind, 8089), home) as coordinator:
        script = Path(folder) / 'media-sync.tbs'
        script.write_text('TBDEBUG 1\n' + ('LOG waveout\n' if device else '') + 'EXIT\n', encoding='ascii')
        worker = Thread(target=coordinator.serve_forever, daemon=True)
        worker.start()
        job = None
        try:
            job = Handler.find_job(home / guest, queue(home, guest, exe.resolve(), script, PUBLISHER, 20))
            print(job, flush=True)
            result = job / 'result'
            end = time.monotonic() + 90
            while not (result / 'AGENT.LOG').is_file():
                if time.monotonic() >= end:
                    raise TimeoutError(str(job))
                time.sleep(.2)
            log = (result / 'DEBUG.LOG').read_text(encoding='ascii')
            agent = (result / 'AGENT.LOG').read_text(encoding='ascii').splitlines()
            state = (result / 'RESULT.TXT').read_text(encoding='ascii').splitlines()
            print(log, end='', flush=True)
            if device and log.startswith('Mode=waveOut; physical output devices=0\n'):
                assert state == ['status=failed'] and agent == ['state=exited', 'exit=1'], (state, agent)
                print('NOT ACCEPTED: Win98 SE has no waveOut output device; no silent fallback was used.')
                return False
            assert state == ['status=ok'] and agent == ['state=exited', 'exit=0'], (state, agent)
            if player:
                from PIL import Image
                assert 'Video-only resumed and reached EOF' in log
                assert log.count('Player closed and restored owner enable state') == 2
                if log.startswith('waveOut devices=0\n'):
                    assert 'A/V popup reached no-device error' in log
                ref = Image.frombytes('RGBA', (160, 120),
                    (ROOT / 'tests/fixtures/media-colorbars-bt601.bgra').read_bytes(), 'raw', 'BGRA').convert('RGB')
                with Image.open(result / '002-2-videoonly.bmp') as image:
                    shot = image.convert('RGB')
                assert shot.size == (640, 398)
                for y in (10, 50):
                    for x in (20, 42, 66, 88, 109, 132):
                        assert max(abs(a-b) for a, b in zip(shot.getpixel((240+x, 120+y)), ref.getpixel((x, y)))) <= 3
                shot.save(ROOT / 'output/win98-video-only-local.png')
                print('PASS: Win98 popup pixels, pause/resume, EOF and owner restored')
                return True
            mode = 'waveOut' if device else 'model'
            assert re.findall(rf'^Cue ([1-3]) {mode}: .*delta [+-]\d+ us$', log, re.M) == ['1', '2', '3']
            assert 'Four queued cancellations passed' in log
            print(f'PASS: Win98 SE {mode} A/V cue and lifecycle probe (not speaker or screen capture).')
            return True
        finally:
            if job is not None and not (job / 'result/AGENT.LOG').is_file():
                atomic_text(job / 'cancel', 'cancel\n')
            coordinator.shutdown()
            worker.join()


if __name__ == '__main__':
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('exe', type=Path)
    modes = cli.add_mutually_exclusive_group()
    modes.add_argument('--device', action='store_true', help='Require the actual guest waveOut device')
    modes.add_argument('--player', action='store_true', help='Verify screenshots from the fixed popup probe')
    options = cli.parse_args()
    raise SystemExit(not check(options.exe, options.device, options.player))
