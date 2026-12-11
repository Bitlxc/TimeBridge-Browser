"""Run the same first-screen assertions in a desktop or an enrolled Win98 guest."""
import argparse
from collections import Counter
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
from threading import Thread
import time

from http.server import ThreadingHTTPServer

from PIL import Image

from first_screen_window import Origin, long_article

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools' / 'auto_debug'))
from server import Coordinator, Handler, PUBLISHER, atomic_text, lan, queue, register


class MixedOrigin(Origin):
    long_payload = long_article(mixed=True)


SCRIPT = '''TBDEBUG 1
ON_FAILURE_SHOT failure
OPEN {base}/long
WAIT FIRST_PAINT 15000
ASSERT_VISIBLE "First screen heading"
ASSERT_UNLAID "Last section marker"
SCROLL 2
MARK_VIEW "Reading line 005 with text"
SHOT first
WAIT_LAYOUT 15
SHOT mid-progress
WAIT_LAYOUT 25
SHOT advancing
WAIT COMPLETE 15000
ASSERT_VIEW "Reading line 005 with text"
JUMP "Last section marker"
ASSERT_VISIBLE "Last section marker"
SHOT tail
OPEN {base}/jump
WAIT FIRST_PAINT 15000
CLICK_PENDING "Jump to last section"
WAIT COMPLETE 15000
ASSERT_VISIBLE "Last section marker"
BACK
ASSERT_VISIBLE "First screen heading"
OPEN {base}/cancel
WAIT FIRST_PAINT 15000
ASSERT_UNLAID "Last section marker"
CLICK_PENDING "Open next document"
WAIT COMPLETE 15000
ASSERT_VISIBLE "Independent destination"
ASSERT_ABSENT "Last section marker"
SHOT destination
EXIT
'''


def check_status(result):
    # Check the app's actual composed footer, not merely an internal counter.
    def read(label):
        path, = result.glob(f'*-{label}.bmp')
        with Image.open(path) as image:
            assert image.size == (1024, 768), path
            bar = list(image.crop((832, 751, 896, 752)).getdata())
            # The right-aligned estimate can change before its last 24 pixels.
            eta = image.crop((960, 737, 1008, 767)).tobytes()
        return bar, eta

    first, first_eta = read('first')
    middle, middle_eta = read('mid-progress')
    advancing, advancing_eta = read('advancing')
    tail, tail_eta = read('tail')
    destination, destination_eta = read('destination')
    palettes = [((184, 137, 137), (232, 229, 227), (247, 245, 243)),
                ((93, 122, 140), (221, 225, 230), (244, 246, 248))]
    (fill, track, surface), = [p for p in palettes if first[-1] == p[1]]
    counts = [bar.count(fill) for bar in (first, middle, advancing)]
    assert 0 < counts[0] < counts[1] < counts[2] < 64, counts
    for bar, n in zip((first, middle, advancing), counts):
        assert bar == [fill] * n + [track] * (64 - n)
    assert tail == destination == [surface] * 64
    # Early ETA samples can round to the same displayed tenth of a second.
    assert len({first_eta, middle_eta, advancing_eta}) > 1
    assert tail_eta == destination_eta == bytes(surface) * (48 * 30)
    assert all(eta != tail_eta for eta in (first_eta, middle_eta, advancing_eta))
    print(f'PASS: progress fill {counts[0]} -> {counts[1]} -> {counts[2]} px; ETA redraws; both clear on completion/navigation')


def check(args):
    if not lan(args.bind) or (args.guest and args.bind.startswith('127.')):
        raise ValueError('Use a private IPv4 interface reachable by the enrolled guest')
    if not args.guest and args.bind != '127.0.0.1':
        raise ValueError('Desktop tests must use loopback')
    commands = SCRIPT
    if args.trace_nav:
        commands = commands.replace('OPEN {base}/long', 'LOG before-open\nOPEN {base}/long', 1)
        commands = commands.replace('ASSERT_VISIBLE "First screen heading"',
                                    'ASSERT_VISIBLE "First screen heading"\nLOG at-first-screen', 1)
    with tempfile.TemporaryDirectory(prefix='tb-first-screen-') as directory:
        scratch = Path(directory)
        host = args.root if args.guest else scratch / 'host'
        with (ThreadingHTTPServer((args.bind, 0), MixedOrigin) as site,
              Coordinator((args.bind, args.port if args.guest else 0), host) as coordinator):
            site.hits = Counter()
            for service in (site, coordinator):
                Thread(target=service.serve_forever, daemon=True).start()
            process = None
            job = None
            try:
                script = scratch / 'first-screen.tbs'
                script.write_text(commands.format(base=f'http://{args.bind}:{site.server_port}'), encoding='ascii')
                device = args.guest or 'desktop'
                if not args.guest:
                    runner = scratch / 'runner'
                    runner.mkdir()
                    shutil.copyfile(ROOT / 'build' / 'tbagent.exe', runner / 'tbagent.exe')
                    register(host, device, args.bind, coordinator.server_port, runner / 'AGENT.INI')
                    with (runner / 'AGENT.INI').open('a') as config:
                        config.write('Once=1\n')
                job_id = queue(host, device, args.exe.resolve(), script, PUBLISHER, 8)
                job = Handler.find_job(host / device, job_id)
                print(job, flush=True)
                if not args.guest:
                    process = subprocess.Popen([str(runner / 'tbagent.exe')], cwd=runner)
                result = job / 'result'
                deadline = time.monotonic() + args.timeout
                while not (result / 'AGENT.LOG').exists():
                    if time.monotonic() >= deadline:
                        raise TimeoutError(f'No returned artifacts from {job.name}; cancelling this task')
                    if process is not None and process.poll() is not None:
                        raise RuntimeError(f'Desktop runner exited {process.returncode} without artifacts')
                    time.sleep(.1)
                if not args.guest:
                    saved = ROOT / 'build' / 'first-screen-autodebug-desktop' / job.name
                    shutil.copytree(job, saved, ignore=shutil.ignore_patterns('TB98.EXE'))
                else:
                    saved = job
                print('Evidence:', saved)
                report = (result / 'RESULT.TXT').read_text() if (result / 'RESULT.TXT').exists() else ''
                log = (result / 'DEBUG.LOG').read_text() if (result / 'DEBUG.LOG').exists() else ''
                print(log, end='')
                assert report.splitlines() == ['status=ok', f'line={len(commands.splitlines())}', 'screenshots=5'], report
                assert (result / 'AGENT.LOG').read_text().splitlines() == ['state=exited', 'exit=0']
                assert site.hits == Counter({'/long': 1, '/jump': 1, '/cancel': 1, '/next': 1}), site.hits
                check_status(result)
                print('PASS: published prefix, stable scroll, distant anchor/back, and cancellation to a real linked page')
            finally:
                if job is not None and not (job / 'result' / 'AGENT.LOG').exists():
                    atomic_text(job / 'cancel', 'cancel\n')
                if process is not None:
                    try:
                        process.wait(timeout=4)
                    except subprocess.TimeoutExpired:
                        process.terminate()
                        process.wait(timeout=5)
                coordinator.shutdown()
                site.shutdown()


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('exe', type=Path)
    parser.add_argument('--guest', help='name of an already enrolled and running AutoDebug agent')
    parser.add_argument('--bind', default='127.0.0.1')
    parser.add_argument('--port', type=int, default=8089)
    parser.add_argument('--root', type=Path, default=ROOT / 'build' / 'auto-debug-vm-acceptance')
    parser.add_argument('--timeout', type=int, default=90)
    parser.add_argument('--trace-nav', action='store_true', help='flush navigation diagnostics at first screen')
    check(parser.parse_args())
