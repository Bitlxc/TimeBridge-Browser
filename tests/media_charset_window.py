"""Verify HTTP parameter parsing through the installed, signed reading client."""
import ctypes as ct
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from threading import Thread
from tempfile import TemporaryDirectory
from collections import Counter
from page_packages import click

from search_home_window import children, nav, send, signed_browser, ui, until

cases = {
    '/spaces': ('Text/HTML \t; Charset="UTF-8"', 'utf-8', '间距正文'),
    '/quoted': (r'text/html; note="old\";charset=GBK"; charset=utf-8', 'utf-8', '引号正文'),
    '/other': ('text/plain; x-charset=windows-1252', 'utf-8', '默认正文'),
    '/legacy': ('text/plain; note=ignored; CHARSET="GB2312"', 'gbk', '中文旧页'),
    '/legacy-html': ('text/html; charset=GBK', 'gbk', '跨界中文'),
    '/notes.md?rev=1': ('text/plain; charset=gbk', 'gbk', '旧版手记'),
    '/western-notes': ('text/markdown; charset=windows-1252', 'cp1252', 'Café'),
    '/long-notes.md': ('text/markdown; charset=gbk', 'gbk', '长篇末记'),
    '/unsupported': ('application/xml; note=text/html', 'utf-8', 'This content type is not readable'),
}


class Site(BaseHTTPRequestHandler):
    def do_GET(self):
        self.server.hits[self.path] += 1
        if self.path not in cases:
            return self.send_error(404)
        media, encoding, marker = cases[self.path]
        text = 'Unsupported' if self.path == '/unsupported' else marker
        if media.lower().startswith('text/html'):
            text = f'<html><body><p>{text}</p></body></html>'
        if self.path == '/legacy-html':
            prefix = '<html><head><style>.inset{margin-left:32px}</style></head><body><!--'
            middle = '--><p class="inset">'
            text = prefix + 'x'*(2047-len(prefix)-len(middle)) + middle + marker + '</p><p><a href="/legacy">下一篇</a></p></body></html>'
        if self.path in ('/notes.md?rev=1','/western-notes'):
            text = f'# {marker}\n\n**Notes** and `code`\n'
        if self.path == '/notes.md?rev=1':
            text += '`[示例](/example-only)` ![图片](/never.png)\n[下一篇](/legacy)\n'
        if self.path == '/long-notes.md':
            text = '# 长篇手记\n\n' + ''.join(f'第{i}段 阅读记录\n' for i in range(180)) + f'{marker} [继续阅读](/legacy)\n'
        body = text.encode(encoding)
        self.send_response(200)
        self.send_header('Content-Type', media)
        self.send_header('Content-Length', str(len(body)))
        self.end_headers()
        self.wfile.write(body)


def check(theme, base, hits):
    with TemporaryDirectory() as tmp, signed_browser(f'TimeBridge-Interactive-{theme}-Win98-MMX.exe', tmp) as (win, addr):
        for path, (_, _, marker) in cases.items():
            nav(win, addr, base+path)
            def read():
                for h, cls in children(win):
                    if h != addr and cls == b'edit' and ui.IsWindowVisible(h):
                        buf = ct.create_unicode_buffer(8192)
                        ui.SendMessageW(h, 13, len(buf), ct.cast(buf, ct.c_void_p))
                        if marker in buf.value:
                            return h, buf.value
            edit, value = until(read)
            if path == '/long-notes.md':
                idx = value.index('继续阅读')
                if not ui.IsWindowUnicode(edit):idx=len(value[:idx].encode('mbcs'))
                send(edit,0xb6,0,8000)
                bottom=send(edit,0xce,0,0);assert bottom>100,bottom
                point=send(edit,0xd6,idx,0);assert point!=-1
                x,y=ct.c_short(point&65535).value,ct.c_short(point>>16).value
                r=ct.wintypes.RECT();ui.GetClientRect(edit,ct.byref(r))
                assert 0<=x+2<r.right and 0<=y+4<r.bottom,(x,y,r.bottom)
                before=hits['/legacy'];point=(x+2)|((y+4)<<16)
                send(edit,0x201,1,point);send(edit,0x202,0,point)
                marker=cases['/legacy'][2];until(read);assert hits['/legacy']==before+1
                click(win,193,23);marker=cases[path][2];edit,restored=until(read)
                assert restored==value
                until(lambda:send(edit,0xce,0,0)==bottom)
                assert send(edit,0xd6,idx,0)==(x|(y<<16))
                print(theme,'Markdown first visible line restored:',bottom,'link:',(x,y),flush=True)
            if path in ('/notes.md?rev=1','/western-notes'):
                expected=[marker,'','Notes and code']
                if path.startswith('/notes.md'):expected+=['[示例](/example-only) ![图片](/never.png)','下一篇']
                assert value.splitlines()==expected,value
            if path in ('/legacy-html','/notes.md?rev=1'):
                def pos(s):
                    prefix = value[:value.index(s)]
                    idx = len(prefix) if ui.IsWindowUnicode(edit) else len(prefix.encode('mbcs'))
                    result = send(edit, 0xd6, idx, 0)
                    assert result != -1
                    return result & 65535, result >> 16 & 65535
                x, y = pos('下一篇')
                if path == '/legacy-html':assert pos(marker)[0] - x == 32
                else:
                    before=hits['/legacy'];sx,sy=pos('示例');example=(sx+2)|((sy+4)<<16)
                    send(edit,0x201,1,example);send(edit,0x202,0,example)
                    start=(x+2)|((y+4)<<16);ex,ey=pos('篇');end=(ex+2)|((ey+4)<<16)
                    send(edit,0x201,1,start);send(edit,0x200,1,end);send(edit,0x202,0,end)
                    selection=send(edit,0xb0,0,0)
                    assert selection & 65535 < (selection >> 16 & 65535)
                    assert hits['/legacy']==before and hits['/example-only']==0
                point = (x+2) | ((y+4)<<16)
                send(edit, 0x201, 1, point)
                send(edit, 0x202, 0, point)
                marker = cases['/legacy'][2]
                until(read)
                if path.startswith('/notes.md'):
                    assert hits['/legacy']==before+1 and hits['/never.png']==0
                    click(win,193,23);marker=cases[path][2];assert until(read)[1]==value
            print('PASS', theme, path, flush=True)


if __name__ == '__main__':
    with ThreadingHTTPServer(('127.0.0.1', 0), Site) as site:
        site.hits=Counter()
        worker = Thread(target=site.serve_forever, daemon=True)
        worker.start()
        try:
            for theme in ('Elegant', 'PinkGreen'):
                check(theme, f'http://127.0.0.1:{site.server_port}', site.hits)
        finally:
            site.shutdown()
            worker.join()
