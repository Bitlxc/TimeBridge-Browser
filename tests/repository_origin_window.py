"""Observe a real public navigation and optionally assert two visible columns."""
import ctypes as ct
import sys
import tempfile
import time

from PIL import ImageGrab
from search_home_window import children, nav, root, send, signed_browser, ui, until


def observe(exe, url, marker, slug, sidebar=None):
    assert slug.isascii() and all(c.isalnum() or c in '-_' for c in slug)
    with tempfile.TemporaryDirectory() as tmp, signed_browser(exe, tmp) as (win, addr):
        started = time.monotonic()
        nav(win, addr, url)
        last = ''

        def coordinates(edit, index):
            packed = ct.c_int32(send(edit, 0xd6, index, 0)).value
            if packed != -1:
                return packed & 65535, ct.c_short(packed >> 16).value

        def read():
            nonlocal last
            for h, cls in children(win):
                if cls != b'edit' or h == addr or not ui.IsWindowVisible(h):
                    continue
                buf = ct.create_unicode_buffer(60001)
                ui.SendMessageW(h, 13, len(buf), ct.cast(buf, ct.c_void_p))
                last = buf.value
                if marker in last and coordinates(h, 0) is not None:
                    return h, last
                if last.startswith(('TCP connect ', 'TLS handshake timed out',
                                    'DNS lookup failed', 'Connection deadline expired')):
                    return 0, last

        try:
            edit, text = until(read, 65)
        except AssertionError:
            edit = 0
        if not edit:
            print('ORIGIN NOT VERIFIED', url, f'{time.monotonic() - started:.2f}s', repr(last[:300]))
            return False
        image = root / 'output' / (slug + '-origin-first-screen.png')
        ui.RedrawWindow(edit, None, None, 0x101)  # RDW_INVALIDATE | RDW_UPDATENOW
        ImageGrab.grab(window=win).save(image)
        print('BODY AVAILABLE', url, f'{time.monotonic() - started:.2f}s', len(text), 'native characters', image)
        if sidebar is None:
            return True
        left = text.index(marker)
        right = text.find('\r\n' + sidebar + '\r\n', left)
        if right == -1:
            print('COLUMNS NOT VERIFIED', f'No standalone {sidebar!r} heading')
            return False
        right += 2

        def columns():
            points = (coordinates(edit, left), coordinates(edit, right))
            return points if all(p is not None for p in points) else None

        try:
            main, side = until(columns, 15)
        except AssertionError:
            print('COLUMNS NOT VERIFIED', 'Layout coordinates unavailable')
            return False
        print('COLUMN COORDINATES', marker, main, sidebar, side)
        if side[0] - main[0] < 120 or abs(side[1] - main[1]) > 400:
            return False
        if min(main[1], side[1]) > 400:
            send(edit, 0xb6, 0, 20)
            main, side = until(columns, 10)
        if not all(0 < point[1] < 550 for point in (main, side)):
            return False
        ui.RedrawWindow(edit, None, None, 0x101)
        ImageGrab.grab(window=win).save(root / 'output' / (slug + '-origin-columns.png'))
        return True


if __name__ == '__main__':
    sys.exit(not observe(*sys.argv[1:]))
