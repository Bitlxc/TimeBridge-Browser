"""Compare both tables in the guest fixture in a signed local reader."""
import ctypes as ct
from functools import partial
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
import re
import sys
import tempfile
from threading import Thread

from PIL import ImageGrab
from search_home_window import children, nav, root, sample, send, signed_browser, ui, until


def check(exe):
    handler = partial(SimpleHTTPRequestHandler, directory=str(sample))
    with ThreadingHTTPServer(('127.0.0.1', 0), handler) as site, tempfile.TemporaryDirectory() as tmp:
        Thread(target=site.serve_forever, daemon=True).start()
        try:
            with signed_browser(exe, tmp) as (win, addr):
                nav(win, addr, f'http://127.0.0.1:{site.server_port}/table-peers.html')

                def read():
                    for h, cls in children(win):
                        if cls == b'edit' and h != addr and ui.IsWindowVisible(h):
                            buf = ct.create_unicode_buffer(2048)
                            ui.SendMessageW(h, 13, len(buf), ct.cast(buf, ct.c_void_p))
                            if '表格结束。' in buf.value:
                                return h, buf.value

                h, text = until(read)
                rows = list(re.finditer(r'(?m)^(车站|河西|东岸)[^\r\n]*', text))
                assert len(rows) == 6 and all('\t' in r[0] for r in rows), repr(text)
                assert [r[0] for r in rows[:3]] == [r[0] for r in rows[3:]], repr(text)
                starts = [send(h, 0xd6, r.start(), 0) for r in rows]
                cols = [send(h, 0xd6, r.start() + r[0].rindex('\t') + 2, 0) for r in rows]
                assert -1 not in starts + cols and len({v & 65535 for v in cols}) == 1, cols
                ys = [v >> 16 for v in starts]
                height = ys[2] - ys[0] + ys[1] - ys[0]
                assert height > 0 and ys[3] >= ys[0] + height, ys
                edge = (232, 229, 227) if 'PinkGreen' in exe else (221, 225, 230)

                def same_pixels():
                    pic = ImageGrab.grab(window=h).convert('RGB')
                    a, b = [pic.crop((0, y, pic.width, y + height)) for y in (ys[0], ys[3])]
                    return list(a.crop((0, 0, a.width, 1)).getdata()).count(edge) > 100 and a.tobytes() == b.tobytes()

                until(same_pixels, 5)
                if 'PinkGreen' in exe:
                    ImageGrab.grab(window=win).save(root / 'output/table-peers-desktop.png')
                print('PASS', exe, 'six aligned rows, identical grid and text pixels')
        finally:
            site.shutdown()


if __name__ == '__main__':
    for name in sys.argv[1:]:
        check(name)
