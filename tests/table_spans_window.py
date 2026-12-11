"""Check merged cells, container origin and fallback in the signed native reader."""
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
                nav(win, addr, f'http://127.0.0.1:{site.server_port}/table-spans.html')

                def read(marker):
                    for h, cls in children(win):
                        if cls == b'edit' and h != addr and ui.IsWindowVisible(h):
                            buf = ct.create_unicode_buffer(4096)
                            ui.SendMessageW(h, 13, len(buf), ct.cast(buf, ct.c_void_p))
                            if marker in buf.value:
                                return h, buf.value

                h, text = until(lambda: read('End of table sample.'))
                assert 'Row span \t First note' in text and 'Column too wide for this table | Still readable' in text, repr(text)

                def pos(label):
                    packed = send(h, 0xd6, text.index(label), 0)
                    assert packed != -1, label
                    return packed & 65535, ct.c_short(packed >> 16).value

                assert pos('First note')[0] == pos('Second note')[0] > pos('Row span')[0]
                left, top = pos('File inventory')
                first, regular_y = pos('Branch')
                release, merged_y = pos('Release notes')
                assert left == first == release == pos('Stable')[0] == pos('Back to the document')[0]+46, (left, first, release)
                assert pos('Commit')[0] == pos('Updated')[0]
                assert pos('Owner')[0] == pos('Editor')[0] == pos('Maintainer')[0], repr(text)
                edge = (232, 229, 227) if 'PinkGreen' in exe else (221, 225, 230)

                def pixels():
                    image = ImageGrab.grab(window=h).convert('RGB')
                    row = image.crop((left, regular_y+3, pos('Owner')[0], regular_y+4))
                    lines = [left+i for i, rgb in enumerate(row.getdata()) if rgb == edge]
                    if len(lines) != 3 or lines[0] != left:
                        return False
                    _, col1, col2 = lines
                    return (image.getpixel((col1, merged_y+3)) != edge and
                            image.getpixel((col2, merged_y+3)) == edge and
                            image.getpixel((col1, top+3)) != edge and image.getpixel((col2, top+3)) != edge)

                until(pixels)
                if 'PinkGreen' in exe:
                    ImageGrab.grab(window=win).save(root / 'output/table-spans-desktop.png')

                def point(x, y):
                    return x | ((y+8) << 16)

                p = point(release+3, merged_y)
                send(h, 0x201, 1, p)
                send(h, 0x202, 0, p)
                until(lambda: read('\u53e6\u4e00\u7bc7\u6587\u7ae0'))
                click(win, 193, 23)
                h, text = until(lambda: read('End of table sample.'))
                assert pos('Release notes') == (release, merged_y)
                print('PASS', exe, 'colspan edges, 46px container offset, stable columns, link, Back and readable fallback')
        finally:
            site.shutdown()
            worker.join()


if __name__ == '__main__':
    for name in sys.argv[1:]:
        check(name)
