"""Regression for bounded 12-track tables and table-local readable fallback."""
import ctypes as ct
from collections import Counter
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import sys
import tempfile
from threading import Thread

from PIL import ImageGrab

from page_packages import click
from search_home_window import children, nav, root, send, signed_browser, ui, until


END = 'End of fixture.'
TARGET = 'Independent destination.'
LABELS = tuple(f'Field {i:02d}' for i in range(1, 13))
COMPACT = ('Inventory', 'Current Operations', 'Shipping Status', 'Assigned Office', 'Schedule',
           'Processing Group', 'Future Activity', 'Operators', 'Objects', 'Symbols', 'Flags', 'Total')
VALUES = tuple(f'{i:03d}' for i in range(101, 113))


def row(cells, tag='td'):
    return '<tr>' + ''.join(f'<{tag}>{c}</{tag}>' for c in cells) + '</tr>'


def table(*rows, attrs=''):
    return f'<table{attrs}>' + ''.join(rows) + '</table>'


def page(body):
    return f'<!doctype html><h1>Stock Report</h1>{body}<p>{END}</p>'


linked = (VALUES[0], '<a href="/target">102</a>', *VALUES[2:])
short_table = table(row(LABELS, 'th'), row(linked))
compact_table = table(row(COMPACT, 'th'), row(linked),
                      '<tr><td colspan="12">Merged note in normal typography</td></tr>')
budget_table = table(*(row(['x'] * 12) for _ in range(164)))
md = ['# Stock Report', '', '| ' + ' | '.join(LABELS) + ' |',
      '| ' + ' | '.join(['---'] * 12) + ' |', '| ' + ' | '.join(VALUES) + ' |', '', END]
PAGES = {'/natural': page(short_table), '/compact': page(compact_table),
         '/narrow': page('<div style="width:240px">' + compact_table + '</div><p>Narrow container fixture</p>'),
         '/thirteen': page(table(row(LABELS + ('Thirteenth',)), row(VALUES + ('113',)))),
         '/oversized': page(table(row(tuple(v + (' W' * 8) for v in COMPACT)), row(VALUES))),
         '/budget': page(budget_table + short_table), '/wide.md': '\n'.join(md), '/target': page(TARGET)}


class Origin(BaseHTTPRequestHandler):
    def log_message(self, *_):
        pass

    def do_GET(self):
        self.server.hits[self.path] += 1
        if self.path not in PAGES:
            self.send_error(404)
            return
        body = PAGES[self.path].encode('utf-8')
        self.send_response(200)
        self.send_header('Content-Type', ('text/markdown' if self.path.endswith('.md') else 'text/html') + '; charset=utf-8')
        self.send_header('Content-Length', str(len(body)))
        self.end_headers()
        self.wfile.write(body)


def check(exe):
    with ThreadingHTTPServer(('127.0.0.1', 0), Origin) as site, tempfile.TemporaryDirectory() as temp:
        site.hits = Counter()
        worker = Thread(target=site.serve_forever, daemon=True)
        worker.start()
        try:
            with signed_browser(exe, temp) as (win, addr):
                def read(marker):
                    for handle, cls in children(win):
                        if cls == b'edit' and handle != addr and ui.IsWindowVisible(handle):
                            buf = ct.create_unicode_buffer(12000)
                            ui.SendMessageW(handle, 13, len(buf), ct.cast(buf, ct.c_void_p))
                            if marker in buf.value:
                                return handle, buf.value

                def open_case(path, marker=END):
                    nav(win, addr, f'http://127.0.0.1:{site.server_port}{path}')
                    # Some cases share the same tail; wait for the new response first.
                    until(lambda: site.hits[path] == 1)
                    return until(lambda: read(marker))

                def pos(label):
                    packed = send(edit, 0xd6, text.index(label), 0)
                    assert packed != -1, label
                    return packed & 65535, ct.c_short(packed >> 16).value

                def bounds(labels):
                    first = [pos(s) for s in labels]
                    second = [pos(s) for s in VALUES]
                    assert len({y for _, y in first}) == len({y for _, y in second}) == 1, (first, second)
                    assert [x for x, _ in first] == [x for x, _ in second], (first, second)
                    assert all(first[i][0] < first[i + 1][0] for i in range(11)), first
                    return first, second

                edit, text = open_case('/natural', LABELS[0])
                natural = until(lambda: bounds(LABELS))
                assert text.count('\t') == 22
                edit, text = open_case('/compact', 'Merged note')
                compact = until(lambda: bounds(COMPACT))
                assert text.count('\t') == 22
                assert compact[0][-1][0] < 940
                assert compact[1][0][1] - compact[0][0][1] < natural[1][0][1] - natural[0][0][1]
                assert pos('Merged note')[1] > compact[1][0][1]

                def frame():
                    ui.RedrawWindow(edit, None, None, 0x101)
                    return ImageGrab.grab(window=edit).convert('RGB')

                before = frame()
                link_x, link_y = pos('102')
                begin = link_x + 2 | ((link_y + 4) << 16)
                end = (pos('108')[0] + 6) | ((link_y + 5) << 16)
                send(edit, 0x201, 1, begin)
                send(edit, 0x200, 1, end)
                send(edit, 0x202, 0, end)
                selected = send(edit, 0xb0, 0, 0)
                assert (selected & 65535) < (selected >> 16) and not site.hits['/target']
                send(edit, 0x201, 1, begin)
                send(edit, 0x202, 0, begin)
                until(lambda: read(TARGET))
                click(win, 193, 23)
                edit, text = until(lambda: read('Merged note'))
                assert bounds(COMPACT) == compact and frame().tobytes() == before.tobytes()
                preview = root / 'output/wide-table-desktop.png'
                before.save(preview)

                for path, marker in (('/narrow', 'Narrow container fixture'), ('/thirteen', 'Thirteenth'),
                                     ('/oversized', 'Current Operations W'), ('/budget', 'x |')):
                    edit, text = open_case(path, marker)
                    assert ' | ' in text, text[:500]
                    if path == '/budget':
                        # A failed large group cannot consume slots needed by a later one.
                        assert text.count('\t') == 22, text[-500:]
                    else:
                        assert '\t' not in text, text[:500]
                edit, text = open_case('/wide.md', '\t Field 02')
                assert text.count('\t') == 22
                until(lambda: bounds(LABELS))
                assert site.hits == Counter({path: 1 for path in PAGES}), site.hits
                print('PASS', exe, 'natural/compact 12-track HTML and Markdown, span, drag, link, Back pixels, and local limits')
        finally:
            site.shutdown()
            worker.join()


if __name__ == '__main__':
    for name in sys.argv[1:]:
        check(name)
