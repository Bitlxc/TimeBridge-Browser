"""Run the same-origin image CSP allow/deny matrix on the enrolled Win98 guest."""
import argparse
from collections import Counter
from contextlib import ExitStack
from http.server import ThreadingHTTPServer
from pathlib import Path
import sys
import tempfile
from threading import Thread
from time import monotonic, sleep

from PIL import Image
from image_policy_window import CASES, Origin
from resource_cache_window import IMAGES

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools/auto_debug'))
from server import Coordinator, Handler, PUBLISHER, atomic_text, queue

CASES_TO_RUN = ('allow', 'star', 'star-default', 'star-override', 'star-intersection',
                'star-combined', 'star-sandbox', 'star-upgrade')


def check(exe, baseline):
    bind, device = '192.168.64.1', 'win98-vm'
    home = ROOT / 'build/auto-debug-vm-acceptance'
    with tempfile.TemporaryDirectory(prefix='tb-image-csp-') as temp, ExitStack() as stack:
        origin = stack.enter_context(ThreadingHTTPServer((bind, 0), Origin))
        origin.images, origin.hits = 0, Counter()
        coordinator = stack.enter_context(Coordinator((bind, 8089), home))
        for service in (origin, coordinator):
            Thread(target=service.serve_forever, daemon=True).start()
            stack.callback(service.shutdown)
        scenario = {case: CASES[case][1] and (not baseline or not case.startswith('star'))
                    for case in CASES_TO_RUN}
        lines = ['TBDEBUG 1']
        for case, allowed in scenario.items():
            lines.extend((f'OPEN http://{bind}:{origin.server_port}/{case}', 'WAIT FIRST_PAINT 15000',
                          f'LOG {case}-first', 'WAIT COMPLETE 15000', f'LOG {case}-complete',
                          f'ASSERT_VISIBLE "Image policy [{case}]"',
                          ('ASSERT_ABSENT' if allowed else 'ASSERT_VISIBLE') + ' "Image fallback marker"',
                          f'SHOT {case}'))
        lines += ['EXIT']
        script = Path(temp) / 'image-csp.tbs'
        script.write_text('\n'.join(lines) + '\n', encoding='ascii')
        job = Handler.find_job(home / device, queue(home, device, exe.resolve(), script, PUBLISHER, 8))
        result = job / 'result'
        print(result, flush=True)
        try:
            deadline = monotonic() + 100
            while not (result / 'AGENT.LOG').is_file():
                if monotonic() >= deadline:
                    raise TimeoutError(job)
                sleep(.2)
            print((result / 'DEBUG.LOG').read_text(), end='')
            assert (result / 'AGENT.LOG').read_text().splitlines() == ['state=exited', 'exit=0']
            assert (result / 'RESULT.TXT').read_text().splitlines() == [
                'status=ok', f'line={len(lines)}', f'screenshots={len(scenario)}']
            expect = Counter('/' + case for case in scenario)
            expect.update(f'/sample.png?case={case}' for case, allow in scenario.items() if allow)
            assert origin.hits == expect, origin.hits
            for case, allowed in scenario.items():
                shot, = result.glob(f'*-{case}.bmp')
                with Image.open(shot) as canvas:
                    region = canvas.convert('RGB').crop((24, 104, 992, 280))
                    pixels = sum(px == IMAGES[1][0] for px in region.getdata())
                assert (pixels > 1000 if allowed else pixels == 0), (case, pixels)
            print('PASS: wildcard images, validator controls, fallback alt and exact GET/paint matrix', flush=True)
        finally:
            if not (result / 'AGENT.LOG').is_file():
                atomic_text(job / 'cancel', 'cancel\n')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('exe', type=Path)
    parser.add_argument('--baseline', action='store_true', help='expect old rejection of bare wildcard')
    args = parser.parse_args()
    check(args.exe, args.baseline)
