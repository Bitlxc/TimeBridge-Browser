"""Verify closed navigation fallback and the forward block anchor in a signed window."""
from collections import Counter
from contextlib import ExitStack
import ctypes as ct
from functools import partial
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
import sys
import tempfile
from threading import Thread

from PIL import ImageGrab

from page_packages import click
from search_home_window import children, nav, root, sample, send, signed_browser, ui, until


class Origin(SimpleHTTPRequestHandler):
    def do_GET(self):
        self.server.hits[self.path] += 1
        super().do_GET()

    def log_message(self, *_args):
        pass


def check(exe):
    with ExitStack() as stack:
        site = stack.enter_context(ThreadingHTTPServer(('127.0.0.1', 0), partial(Origin, directory=str(sample))))
        site.hits = Counter()
        worker = Thread(target=site.serve_forever, daemon=True)
        worker.start()
        stack.callback(worker.join)
        stack.callback(site.shutdown)
        tmp = stack.enter_context(tempfile.TemporaryDirectory())
        win, addr = stack.enter_context(signed_browser(exe, tmp))
        nav(win, addr, f'http://127.0.0.1:{site.server_port}/navigation-panels.html')

        def read(marker):
            for h, cls in children(win):
                if cls == b'edit' and h != addr and ui.IsWindowVisible(h):
                    buf = ct.create_unicode_buffer(4096)
                    ui.SendMessageW(h, 13, len(buf), ct.cast(buf, ct.c_void_p))
                    if marker in buf.value:
                        return h, buf.value

        edit, text = until(lambda: read('End of repository navigation sample.'))
        assert 'Closed product panel content' not in text and 'Open menu destination' in text, text
        assert not any(line.strip() == '-' for line in text.splitlines()), text
        assert 'Author keeps this panel visible.' in text, text
        assert site.hits == Counter({'/navigation-panels.html': 1}), site.hits

        def pos(token):
            packed = send(edit, 0xd6, text.index(token), 0)
            assert packed != -1, token
            return packed & 65535, ct.c_short(packed >> 16).value

        def click_word(token):
            x, y = pos(token)
            point = (x+3) | ((y+8) << 16)
            send(edit, 0x201, 1, point)
            send(edit, 0x202, 0, point)

        repo_y = pos('Sample repository')[1]
        assert 0 < repo_y < 400, repo_y
        if 'PinkGreen' in exe:
            ImageGrab.grab(window=win).save(root / 'output/navigation-panels-desktop.png')

        click_word('Skip to repository')
        until(lambda: 0 <= pos('Sample repository')[1] < repo_y)
        assert site.hits == Counter({'/navigation-panels.html': 1}), site.hits
        after_jump = pos('Sample repository')
        click_word('Open repository README')
        until(lambda: read('\u53e6\u4e00\u7bc7\u6587\u7ae0'))
        click(win, 193, 23)
        edit, text = until(lambda: read('End of repository navigation sample.'))
        assert pos('Sample repository') == after_jump, (pos('Sample repository'), after_jump)
        print('PASS', exe, 'closed pairs, author override, no hidden image request, block jump and Back')


if __name__ == '__main__':
    for name in sys.argv[1:]:
        check(name)
