"""Check foreground pixels in the actual signed client's reading control."""
import ctypes as ct
import sys
import tempfile
from functools import partial
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from threading import Thread
from PIL import ImageGrab
from search_home_window import children, nav, send, signed_browser, ui, until

URL = 'https://wpt.live/css/CSS2/selectors/child-selector-003.xht'


def check(theme, url=URL):
    name = f'TimeBridge-Interactive-{theme}-Win98-MMX.exe'
    with tempfile.TemporaryDirectory() as tmp, signed_browser(name, tmp) as (win, addr):
        nav(win, addr, url)
        last = ''
        def ready():
            nonlocal last
            for h, cls in children(win):
                if h != addr and cls == b'edit' and ui.IsWindowVisible(h):
                    buf = ct.create_unicode_buffer(4096)
                    ui.SendMessageW(h, 13, len(buf), ct.cast(buf, ct.c_void_p))
                    last = buf.value
                    if last.rstrip().endswith('Filler Text'):
                        return h, last.rindex('Filler Text')
        try:
            edit, index = until(ready, 25)
        except AssertionError:
            raise AssertionError(f'No article: {last[:180]!r}') from None
        pos = send(edit, 0xd6, index, 0)
        assert pos != -1
        x, y = pos & 65535, ct.c_short(pos >> 16).value
        def ink():
            img = ImageGrab.grab(window=edit).convert('RGB')
            crop = img.crop((x, y, x+100, y+24))
            return sum(n for n, rgb in crop.getcolors(2400) if rgb == (0,128,0))
        try:
            pixels = until(ink, 3)
        except AssertionError:
            raise AssertionError(f'{theme}: no #008000 heading pixels at {x},{y}') from None
        print(theme, 'green heading pixels:', pixels)


if __name__ == '__main__':
    if len(sys.argv) == 3 and Path(sys.argv[2]).is_file():
        page = Path(sys.argv[2]).resolve()
        class HtmlReplay(SimpleHTTPRequestHandler):
            # Same bytes, deliberately testing the supported HTML parser, not XHTML.
            def guess_type(self, path):
                return 'text/html' if Path(path).name == page.name else super().guess_type(path)
        with ThreadingHTTPServer(('127.0.0.1', 0), partial(HtmlReplay, directory=page.parent)) as server:
            thread = Thread(target=server.serve_forever, daemon=True)
            thread.start()
            try:
                check(sys.argv[1], f'http://127.0.0.1:{server.server_port}/{page.name}')
            finally:
                server.shutdown()
                thread.join()
    else:
        check(*sys.argv[1:])
