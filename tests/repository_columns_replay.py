"""Replay a saved repo page with same-origin styles; inspect actual reader coordinates."""
import argparse
import ctypes as ct
import gzip
import re
import tempfile
from collections import Counter
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from threading import Thread
from PIL import ImageGrab

from search_home_window import children, nav, send, signed_browser, ui, until

root = Path(__file__).resolve().parents[1]
css = {p.name: p.read_bytes() for p in (root/'build/bitlxc-css').glob('*.css')}
page = (root/'build/bitlxc-repro.html').read_bytes()
page = re.sub(rb'href="https://github\.githubassets\.com/assets/([^"/]+\.css)"',
              rb'href="/styles/\1"', page)
hits = Counter()
cli = argparse.ArgumentParser(description=__doc__)
cli.add_argument('exe', help='signed EXE filename in build/')
cli.add_argument('mode', nargs='?', default='', choices=('', 'primer-react-css.', 'code-', 'gzip', 'origin', 'images'))
cli.add_argument('--without-computed-padding', action='store_true', help='diagnostic replay with computed padding declarations removed')
args = cli.parse_args()
missing = args.mode
if args.without_computed_padding:
    computed_padding = re.compile(rb'(?<![\w-])padding(?:-(?:left|right|top|bottom))?\s*:\s*'
                                  rb'[^;{}"]*(?:var|calc|min|max|clamp)\([^;{}"]*(?=[;}"])', re.I)
    css = {name: computed_padding.sub(b'', data) for name, data in css.items()}
    page = computed_padding.sub(b'', page)
if missing == 'images':
    page = re.sub(rb'(<img\b[^>]*?\bsrc=")https://avatars\.githubusercontent\.com/[^"<>]+', rb'\1/avatar', page)
    page = re.sub(rb'(<img\b[^>]*?\bsrc=")https://github\.com/Bitlxc/TimeBridge-AI/raw/[^"<>]+', rb'\1/screenshot', page)


class Origin(BaseHTTPRequestHandler):
    def do_GET(self):
        if self.path == '/repo':
            data, mime = page, 'text/html; charset=utf-8'
        elif self.path in ('/avatar', '/screenshot'):
            key = 'avatar' if self.path == '/avatar' else 'readme'
            data = (root / f'build/bitlxc-{key}-sample.png').read_bytes()
            mime = 'image/png' if data.startswith(b'\x89PNG') else 'image/jpeg'
            hits[self.path] += 1
        elif self.path == '/contrast':
            data, mime = (b'<body><p style="color:#fff">Light sample</p>'
                          b'<p><a style="background:#202020;color:#fff" href="/repo">Dark sample</a></p></body>', 'text/html')
        elif self.path.startswith('/styles/') and self.path[8:] in css:
            data, mime = css[self.path[8:]], 'text/css'
            hits[self.path] += 1
            if missing and self.path[8:].startswith(missing):
                return self.send_error(503)
            if missing == 'gzip':
                assert 'gzip' in self.headers.get('Accept-Encoding','')
                data = gzip.compress(data)
        else:
            return self.send_error(404)
        self.send_response(200)
        self.send_header('Content-Type', mime)
        if missing == 'gzip' and mime == 'text/css':
            self.send_header('Content-Encoding', 'gzip')
        self.send_header('Content-Length', str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    def log_message(self, *args):
        pass


with ThreadingHTTPServer(('127.0.0.1', 0), Origin) as server, tempfile.TemporaryDirectory() as tmp:
    Thread(target=server.serve_forever, daemon=True).start()
    try:
        with signed_browser(args.exe, tmp) as (win, addr):
            nav(win, addr, 'https://github.com/Bitlxc/TimeBridge-AI' if missing == 'origin' else f'http://127.0.0.1:{server.server_port}/repo')

            def sample():
                for h, name in children(win):
                    if h == addr or name != b'edit' or not ui.IsWindowVisible(h):
                        continue
                    buf = ct.create_unicode_buffer(60001)
                    ui.SendMessageW(h, 13, len(buf), ct.cast(buf, ct.c_void_p))
                    text = buf.value
                    files = re.search(r'(?m)^build\b', text)
                    headings = list(re.finditer(r'(?m)^About\r?$', text))
                    if not files or not headings:
                        continue
                    if missing in ('','gzip'):
                        assert 'Navigation Menu' not in text, ascii(text[:600])
                        assert 'Bitlxc / TimeBridge-AI' in text, ascii(text[:600])
                        features=text.index('\u7279\u6027',text.index('\u6838\u5fc3\u4eae\u70b9'))
                        grid=text[features:text.index('\u6280\u672f\u67b6\u6784',features)]
                        assert grid.count('\t') == 9 and ' | ' not in grid, ascii(grid)
                        for labels in [('Code','Issues (1)','Pull requests'), ('Notifications','Fork (0)','Star (1)')]:
                            assert ' '.join(labels) in text
                            coords=[]
                            for label in labels:
                                at=len(text[:text.index(label)].encode('utf-16le'))//2
                                point=ct.c_int32(send(h,0xd6,at,0)).value
                                assert point!=-1
                                coords.append((point & 65535,ct.c_short(point>>16).value))
                            assert len({y for _,y in coords})==1 and coords==sorted(coords), coords
                        print('feature table: nine rows; navigation and action coordinates verified')
                    xy = [ct.c_int32(send(h, 0xd6, len(text[:pos.start()].encode('utf-16le')) // 2, 0)).value for pos in (files, headings[-1])]
                    if -1 not in xy:
                        return ([(v & 65535, ct.c_short(v >> 16).value) for v in xy],
                                text[files.start():].splitlines()[0],len(headings))

            (files, about), row, headings = until(sample, 45)
            print('File row:', files, 'About:', about, flush=True)
            if missing == 'images':
                assert hits.pop('/avatar',0) == hits.pop('/screenshot',0) == 1, hits
                reader = next(h for h, kind in children(win) if h != addr and kind == b'edit' and ui.IsWindowVisible(h))
                # The original screenshot has a large teal Win98 desktop, absent from both reader themes.
                for _ in range(30):
                    image = ImageGrab.grab(window=reader).convert('RGB')
                    teal = sum(n for n,c in image.getcolors(image.width*image.height) if c==(0,128,128))
                    if teal > 500: break
                    send(win,0x100,0x22,0)
                assert teal > 500, 'README screenshot pixels never painted'
                print('README screenshot:', teal, 'visible teal pixels')
            print('local CSS GETs:', len(hits), 'file row:', files, repr(row), 'About:', about,'headings:',headings)
            if missing in ('','gzip','origin'):
                assert headings == 1, headings
            if missing != 'origin':
                assert len(hits) == 19 and max(hits.values()) == 1, hits
            paired = about[0] - files[0] >= 200 and abs(about[1] - files[1]) < 400
            if missing != 'code-':
                assert row.count('build') == 1, row
            else:
                assert row.count('build') == 2, row
            if missing != 'code-':
                assert paired == (missing != 'primer-react-css.'), (missing, files, about)
            if missing == 'images':
                assert row.count('\t') == 2, ('file table lost its column stops', row)
            if not missing:
                ImageGrab.grab(window=win).save(root / ('output/repository-header-' + ('pink' if 'PinkGreen' in args.exe else 'gray') + '.png'))
                nav(win, addr, f'http://127.0.0.1:{server.server_port}/contrast')
                def contrast():
                    for h, kind in children(win):
                        if kind != b'edit' or h == addr or not ui.IsWindowVisible(h): continue
                        buf = ct.create_unicode_buffer(128)
                        ui.SendMessageW(h, 13, len(buf), ct.cast(buf, ct.c_void_p))
                        if 'Dark sample' not in buf.value: continue
                        im = ImageGrab.grab(window=h).convert('RGB')
                        for label in ('Light sample','Dark sample'):
                            at = buf.value.index(label)
                            pt = send(h,0xd6,at,0)
                            x,y = pt & 65535,ct.c_short(pt>>16).value
                            # Exclude the underline; require both ink and backdrop inside the label.
                            pixels = list(im.crop((x,y,x+35,y+18)).getdata())
                            if sum(max(c)<130 for c in pixels)<10 or sum(min(c)>222 for c in pixels)<10: return False
                            if label.startswith('Dark') and pixels.count((32,32,32))<30: return False
                        return True
                until(contrast)
    finally:
        server.shutdown()
