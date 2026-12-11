"""Exercise wrapped HTML cells through the signed reader's real layout and hit test."""
import ctypes as ct
from functools import partial
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
import sys
import tempfile
from threading import Thread

from PIL import ImageGrab
from page_packages import click
from search_home_window import children, nav, root, sample, send, signed_browser, ui, until


def check(exe):
    handler = partial(SimpleHTTPRequestHandler, directory=str(sample))
    with ThreadingHTTPServer(('127.0.0.1', 0), handler) as site, tempfile.TemporaryDirectory() as tmp:
        worker = Thread(target=site.serve_forever, daemon=True)
        worker.start()
        try:
            with signed_browser(exe, tmp) as (win, addr):
                nav(win, addr, f'http://127.0.0.1:{site.server_port}/table-wrapped-cells.html')

                def read(marker):
                    for h, cls in children(win):
                        if cls == b'edit' and h != addr and ui.IsWindowVisible(h):
                            buf = ct.create_unicode_buffer(4096)
                            ui.SendMessageW(h, 13, len(buf), ct.cast(buf, ct.c_void_p))
                            if marker in buf.value:
                                return h, buf.value

                end = 'End of wrapped table sample.'
                edit, text = until(lambda: read(end))
                assert 'Compact ' not in text and text.count('\t') == 8, repr(text)
                assert 'First block\r\nSecond block | Other cell' in text, repr(text)
                assert 'Explicit\r\nline break | Other line' in text, repr(text)
                trailing = text.split('Trailing blanks', 1)[1].split('\r\n', 1)[0]
                assert not trailing.strip() and 'Middle blank |   | Last cell' in text, repr(text)

                def pos(label):
                    packed = send(edit, 0xd6, text.index(label), 0)
                    assert packed != -1, label
                    return packed & 65535, ct.c_short(packed >> 16).value

                alpha, beta, gamma = [pos(f'{name}.c') for name in ('alpha', 'beta', 'gamma')]
                assert alpha[0] == beta[0] == gamma[0] == pos('Name')[0], (alpha, beta, gamma)
                assert 0 < gamma[1] - beta[1] == beta[1] - alpha[1] < 32, (alpha, beta, gamma)
                for header, row1, row2 in [('Last activity', 'Update tests', 'Add sample'), ('Date', 'Nov 30', 'Nov 29')]:
                    assert pos(header)[0] == pos(row1)[0] == pos(row2)[0] > alpha[0], header
                    assert pos(row1)[1] == beta[1] and pos(row2)[1] == gamma[1], (row1, row2)

                # Drag across rows without following the link.
                def point(x, y):
                    return x | ((y + 5) << 16)

                start, end_drag = point(alpha[0]+2, alpha[1]), point(beta[0]+30, beta[1])
                send(edit, 0x201, 1, start)
                send(edit, 0x200, 1, end_drag)
                send(edit, 0x202, 0, end_drag)
                selected = send(edit, 0xb0, 0, 0)
                assert (selected & 65535) < (selected >> 16) and read(end), selected

                if 'PinkGreen' in exe:
                    ui.RedrawWindow(edit, None, None, 0x101)
                    ImageGrab.grab(window=win).save(root / 'output/table-wrapped-cells-desktop.png')
                send(edit, 0x201, 1, start)
                send(edit, 0x202, 0, start)
                until(lambda: read('Wrapped cell link target'))
                click(win, 193, 23)
                edit, text = until(lambda: read(end))
                assert pos('alpha.c') == alpha and pos('gamma.c') == gamma
                print('PASS', exe, 'wrapped cells, empty cells, mixed font sizes, fallback, selection, link and Back')
        finally:
            site.shutdown()
            worker.join()


if __name__ == '__main__':
    for name in sys.argv[1:]:
        check(name)
