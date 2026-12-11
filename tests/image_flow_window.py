"""Exercise image rows, typography and source indices through normal HTTP navigation."""
from collections import Counter
import ctypes as ct
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from io import BytesIO
import sys
import tempfile
from threading import Thread

from PIL import Image, ImageGrab

from page_packages import click
from search_home_window import children, nav, root, send, signed_browser, ui, until


COLOR = (238, 45, 113)
with BytesIO() as stream:
    Image.new('RGB', (320, 160), COLOR).save(stream, format='PNG')
    PICTURE = stream.getvalue()
ARTICLE = ('''<body>
<div style="font-size:32px;line-height:48px">Large heading</div>
<div style="width:160px;margin-left:30px;font-size:14px;line-height:24px">
<div>Small introduction</div><img src="/picture.png"><img src="/picture.png">
<div><a href="/next">Link after images</a></div></div>
<div style="width:280px;margin-left:100px"><img src="/picture.png"></div>
<div><img src="/missing.png" alt="Missing picture label"></div>
''' + '<div>Keep scrolling</div>' * 45 + '<div>End marker</div></body>').encode()


class Origin(BaseHTTPRequestHandler):
    def do_GET(self):
        self.server.hits[self.path] += 1
        if self.path == '/picture.png':
            mime, data = 'image/png', PICTURE
        elif self.path == '/article':
            mime, data = 'text/html', ARTICLE
        elif self.path == '/sizes':
            mime, data = 'text/html', b'''<html><head><style>.responsive {display:block;width:50%;max-width:30%}
                .height { width:auto; height:30px }</style></head><body>
                <div style="width:200px"><div>Responsive</div><img class="responsive" width="10" src="/picture.png"></div>
                <div>Height</div><img class="height" width="300" src="/picture.png">
                <div>Both axes</div><img width="200" height="60" src="/picture.png">
                <div>Upscaled</div><img width="400" src="/picture.png">
                <img style="width:0" src="/zero.png"><div>End sizes</div></body>'''
        elif self.path == '/table':
            mime, data = 'text/html', (b'<body><p>Native table and picture</p><img src="/picture.png">'
                                       b'<table><tr><td>Left cell</td><td>Right cell</td></tr></table>'
                                       b'<a href="/next">Native link</a></body>')
        elif self.path == '/only':
            mime, data = 'text/html', b'<body><img src="/picture.png"></body>'
        elif self.path == '/next':
            mime, data = 'text/html', b'<body>Image layout destination</body>'
        else:
            self.send_error(404)
            return
        self.send_response(200)
        self.send_header('Content-Type', mime)
        self.send_header('Content-Length', str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    def log_message(self, *args):
        pass


def check(executable):
    with (tempfile.TemporaryDirectory() as directory,
          ThreadingHTTPServer(('127.0.0.1', 0), Origin) as site,
          signed_browser(executable, directory) as (window, address)):
        site.hits = Counter()
        Thread(target=site.serve_forever, daemon=True).start()
        base = f'http://127.0.0.1:{site.server_port}'

        def reader(marker, *, exact=False):
            for handle, kind in children(window):
                if kind == b'edit' and handle != address and ui.IsWindowVisible(handle):
                    buf = ct.create_unicode_buffer(8192)
                    ui.SendMessageW(handle, 13, len(buf), ct.cast(buf, ct.c_void_p))
                    if (buf.value == marker if exact else marker in buf.value):
                        return handle, buf.value

        def pos(handle, index):
            p = send(handle, 0xd6, index, 0)
            return ct.c_short(p & 65535).value, ct.c_short(p >> 16).value

        def snapshot(handle):
            return ImageGrab.grab(window=handle).convert('RGB')

        nav(window, address, base + '/article')
        edit, text = until(lambda: reader('End marker'))
        heading, intro, link = (text.index(s) for s in ('Large heading', 'Small introduction', 'Link after images'))
        first = intro + len('Small introduction\r\n')
        second = first + 2
        third = link + len('Link after images\r\n')
        assert text[first:link] == '\r\n\r\n' and text[third:third+2] == '\r\n'
        assert 'Missing picture label' in text
        assert site.hits['/picture.png'] == 1 and site.hits['/missing.png'] == 1, site.hits
        x, y = pos(edit, first)
        xx, yy = pos(edit, third)
        assert pos(edit, intro)[1] - pos(edit, heading)[1] == 48
        assert y - pos(edit, intro)[1] == 24
        assert pos(edit, second) == (x, y+80) and pos(edit, link) == (x, y+160)
        assert xx-x == 70 and yy-pos(edit, link)[1] == 24

        def pixels():
            im = snapshot(edit)
            for left, top, width, height in ((x, y, 160, 160), (xx, yy, 280, 140)):
                if im.crop((left, top, left+width, top+height)).getcolors(1) != [(width*height, COLOR)]:
                    return None
                assert im.getpixel((left-1, top)) != COLOR and im.getpixel((left+width, top)) != COLOR
            return im

        until(pixels)
        if 'PinkGreen' in executable:
            ImageGrab.grab(window=window).save(root / 'output/image-typography-desktop.png')

        def point(index):
            a, b = pos(edit, index)
            return a | ((b+5) << 16)

        send(edit, 0x201, 1, point(intro))
        send(edit, 0x200, 1, point(link+4))
        send(edit, 0x202, 0, point(link+4))
        assert send(edit, 0xb0, 0, 0) == intro | ((link+4) << 16)
        assert site.hits['/next'] == 0
        send(edit, 0x201, 1, point(link+1))
        send(edit, 0x202, 0, point(link+1))
        until(lambda: reader('Image layout destination'))
        click(window, 193, 23)
        edit, text = until(lambda: reader('End marker'))
        until(pixels)
        send(window, 0x100, 0x23, 0)
        assert pos(edit, first)[1] < 0 and 0 < pos(edit, text.index('End marker'))[1] < snapshot(edit).height
        send(window, 0x100, 0x24, 0)
        until(pixels)

        nav(window, address, base + '/only')
        handle, _ = until(lambda: reader('\r\n', exact=True))
        until(lambda: COLOR in snapshot(handle).getdata())
        requests_before_sizes = site.hits['/picture.png']
        nav(window, address, base + '/sizes')
        edit, text = until(lambda: reader('End sizes'))
        assert site.hits['/zero.png'] == 0
        assert site.hits['/picture.png'] == requests_before_sizes + 1

        def declared_sizes():
            im = snapshot(edit)
            for label, width, height in [('Responsive', 60, 30), ('Height', 60, 30),
                                         ('Both axes', 200, 60), ('Upscaled', 400, 200)]:
                left, top = pos(edit, text.index(label) + len(label+'\r\n'))
                region = im.crop((left, top, left+width, top+height))
                if region.getcolors(1) != [(width*height, COLOR)]:
                    return None
                assert im.getpixel((left-1, top)) != COLOR
                assert im.getpixel((left+width, top)) != COLOR
                assert im.getpixel((left, top+height)) != COLOR
            return im

        until(declared_sizes)
        nav(window, address, base + '/table')
        edit, text = until(lambda: reader('Native table and picture'))
        assert '\t' in text and 'Native link' in text
        until(lambda: COLOR in snapshot(edit).getdata())
        link = text.index('Native link')
        send(edit, 0x201, 1, point(link+1))
        send(edit, 0x202, 0, point(link+1))
        until(lambda: reader('Image layout destination'))
        site.shutdown()
        print('PASS', executable, 'picture-only page, author dimensions, exact image geometry, mixed typography, selection, links, scroll, Back and table fallback')


if __name__ == '__main__':
    for name in sys.argv[1:]:
        check(name)
