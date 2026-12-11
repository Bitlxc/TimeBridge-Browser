"""Cold Win98 comparison: fixed wide-table fixture, exact Back pixels and GETs."""
import argparse
from collections import Counter
from contextlib import ExitStack
from http.server import ThreadingHTTPServer
from pathlib import Path
import re
import sys
import tempfile
from threading import Thread
from time import monotonic, sleep

from PIL import Image

from wide_tables_window import COMPACT, Origin

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools/auto_debug'))
from server import Coordinator, Handler, PUBLISHER, atomic_text, queue

BIND = '192.168.64.1'
DEVICE = 'win98-vm'
HOME = ROOT / 'build/auto-debug-vm-acceptance'


def compare(old, new):
    with tempfile.TemporaryDirectory(prefix='tb-wide-table-') as temp, ExitStack() as stack:
        origin = stack.enter_context(ThreadingHTTPServer((BIND, 0), Origin))
        origin.hits = Counter()
        coordinator = stack.enter_context(Coordinator((BIND, 8089), HOME))
        for service in (origin, coordinator):
            Thread(target=service.serve_forever, daemon=True).start()
            stack.callback(service.shutdown)
        script = Path(temp) / 'wide-table.tbs'
        markers = ('Inventory', 'Schedule', 'Flags')
        probes = [f'ASSERT_VISIBLE "{label}"' for label in markers]
        lines = ['TBDEBUG 1', 'ON_FAILURE_SHOT failure', f'OPEN http://{BIND}:{origin.server_port}/compact',
                 'WAIT FIRST_PAINT 15000', 'LOG table-first', 'WAIT COMPLETE 15000', 'LOG table-complete',
                 *probes, 'SHOT before', 'CLICK_TEXT "102"', 'WAIT COMPLETE 15000',
                 'ASSERT_VISIBLE "Independent destination."', 'BACK', 'WAIT COMPLETE 15000',
                 *probes, 'SHOT restored', 'EXIT']
        assert all(label in COMPACT for label in markers)
        script.write_text('\n'.join(lines) + '\n', encoding='ascii')
        for exe, fit in ((old, False), (new, True)):
            origin.hits.clear()
            job = Handler.find_job(HOME / DEVICE, queue(HOME, DEVICE, exe.resolve(), script, PUBLISHER, 8))
            print(exe.name, job, flush=True)
            result = job / 'result'
            try:
                deadline = monotonic() + 90
                while not (result / 'AGENT.LOG').exists():
                    if monotonic() >= deadline:
                        raise TimeoutError(job)
                    sleep(.2)
                log = (result / 'DEBUG.LOG').read_text()
                print(log, end='')
                assert (result / 'AGENT.LOG').read_text().splitlines() == ['state=exited', 'exit=0']
                assert (result / 'RESULT.TXT').read_text().splitlines() == [
                    'status=ok', f'line={len(lines)}', 'screenshots=2']
                assert origin.hits == Counter({'/compact': 1, '/target': 1}), origin.hits
                marker_re = '|'.join(re.escape(label) for label in markers)
                points = [tuple(map(int, m)) for m in re.findall(
                    rf'layout-probe (?:{marker_re}) rows=.* x=(\d+) y=(\d+) visible=1', log)]
                assert len(points) == 6 and points[:3] == points[3:], points
                aligned = len({y for _, y in points[:3]}) == 1
                if fit:
                    assert aligned and 0 <= points[0][0] < points[1][0] < points[2][0] < 950, points
                    assert re.search(r'table-compact .*font=(12|14).*fit=1', log)
                else:
                    assert not aligned, points
                def frame(label):
                    path, = result.glob(f'*-{label}.bmp')
                    with Image.open(path) as img:
                        return img.convert('RGB').crop((24, 100, 1000, 718))
                assert frame('before').tobytes() == frame('restored').tobytes()
                print('GETs', dict(origin.hits), 'header coordinates', points[:3], 'same Back pixels', flush=True)
            finally:
                if not (result / 'AGENT.LOG').is_file():
                    atomic_text(job / 'cancel', 'cancel\n')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('old', type=Path)
    parser.add_argument('new', type=Path)
    args = parser.parse_args()
    compare(args.old, args.new)
