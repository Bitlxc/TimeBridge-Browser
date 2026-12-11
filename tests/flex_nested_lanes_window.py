"""Check nested boxes, tables and images share the committed lane bounds."""
from collections import Counter
import ctypes as ct
from http.server import ThreadingHTTPServer
import sys
import tempfile
from threading import Thread

from PIL import ImageGrab

from document_structure_window import Origin
from image_flow_window import COLOR, PICTURE
from page_packages import click
from search_home_window import children, nav, root, send, signed_browser, ui, until


class LaneOrigin(Origin):
    paths = {**Origin.paths, '/flex-nested-lanes.html': 'text/html; charset=utf-8',
             '/flex-shrink.html': 'text/html; charset=utf-8',
             '/flex-wrap.html': 'text/html; charset=utf-8',
             '/flex-auto-wrapper.html': 'text/html; charset=utf-8',
             '/flex-column.html': 'text/html; charset=utf-8',
             '/flex-full-row.html': 'text/html; charset=utf-8',
             '/flex-nested-fallback.html': 'text/html; charset=utf-8'}

    def do_GET(self):
        if self.path != '/local-half.png':
            return super().do_GET()
        self.server.hits[self.path] += 1
        self.send_response(200)
        self.send_header('Content-Type', 'image/png')
        self.send_header('Content-Length', str(len(PICTURE)))
        self.end_headers()
        self.wfile.write(PICTURE)


def check(exe):
    with tempfile.TemporaryDirectory() as tmp, ThreadingHTTPServer(('127.0.0.1', 0), LaneOrigin) as site, signed_browser(exe, tmp) as (win, addr):
        site.hits = Counter()
        worker = Thread(target=site.serve_forever, daemon=True)
        worker.start()
        try:

            def read(marker):
                for h, kind in children(win):
                    if h == addr or kind != b'edit' or not ui.IsWindowVisible(h):
                        continue
                    buf = ct.create_unicode_buffer(4096)
                    ui.SendMessageW(h, 13, len(buf), ct.cast(buf, ct.c_void_p))
                    if marker in buf.value:
                        return h, buf.value

            def xy(index):
                packed = ct.c_int32(send(edit, 0xd6, index, 0)).value
                assert packed != -1, index
                return packed & 65535, ct.c_short(packed >> 16).value

            def pos(marker):
                return xy(text.index(marker))

            if '--wrapper-only' not in sys.argv and '--column-only' not in sys.argv:
                nav(win, addr, f'http://127.0.0.1:{site.server_port}/flex-full-row.html')
                marker = 'End of full row sample.'
                edit, text = until(lambda: read(marker))
                x, y = pos('Source directory')
                sx, sy = pos('Project overview')
                assert (sx, sy) == (x+264, y), (x, y, sx, sy)
                assert pos('Tags and branches') == (x, y+25)
                hx, hy = pos('Repository heading')
                assert pos('Current revision') == (hx, hy+25)
                assert pos('Revision details') == (hx+264, hy+25)
                nx, ny = pos('Narrow directory')
                assert pos('Narrow overview') == (nx, ny+31)
                lx, ly = pos('Limited directory')
                assert pos('Limited overview') == (lx, ly+25)
                gx, gy = pos('Grid directory')
                assert pos('Grid overview') == (gx+264, gy)
                cx, cy = pos('Chained directory')
                assert pos('Chained overview') == (cx+264, cy)
                dx, dy = pos('Source order first')
                assert pos('Source order second') == (dx, dy+25)
                kx, ky = pos('Capped chain directory')
                assert pos('Capped chain overview') == (kx, ky+25)
                point = (sx+4) | ((sy+8) << 16)
                send(edit, 0x201, 1, point)
                send(edit, 0x202, 0, point)
                until(lambda: read('\u53e6\u4e00\u7bc7\u6587\u7ae0'))
                click(win, 193, 23)
                edit, text = until(lambda: read(marker))
                assert pos('Project overview') == (sx, sy)
                if 'PinkGreen' in exe:
                    ImageGrab.grab(window=win).save(root / 'output/flex-full-row-desktop.png')
                print('PASS', exe, 'wrapped full-row wrappers, independent inner lanes, local fallback and Back')
                if '--full-row-only' in sys.argv:
                    return

            if '--wrapper-only' not in sys.argv:
                nav(win, addr, f'http://127.0.0.1:{site.server_port}/flex-column.html')
                edit, text = until(lambda: read('End of Flex column sample'))
                x, y = pos('Repository source')
                assert pos('Current milestone') == (x+341, y), (x, y, pos('Current milestone'))
                assert pos('Open issues') == (x+341, y+25)
                assert pos('Open release notes') == (x+9, y+36)
                assert pos('Change history') == (x+9, y+68)
                assert pos('Build results') == (x, y+104)
                assert pos('End of repository')[1] == y+129
                a, ay = pos('Archive entry')
                assert pos('Archive details') == (a, ay+33)
                assert 'Hidden job' not in text
                hit = (x+14) | ((y+32) << 16)
                # Caret picking may choose the neighboring visible lane.
                picked = send(edit, 0xd7, 0, hit)
                assert picked & 65535 == text.index('Open issues'), picked
                send(edit, 0x201, 1, hit)
                send(edit, 0x202, 0, hit)
                assert read('End of Flex column sample')
                if 'PinkGreen' in exe:
                    ImageGrab.grab(window=win).save(root / 'output/flex-column-desktop.png')
                point = (x+14) | ((y+42) << 16)
                send(edit, 0x201, 1, point)
                send(edit, 0x202, 0, point)
                until(lambda: read('\u53e6\u4e00\u7bc7\u6587\u7ae0'))
                click(win, 193, 23)
                edit, text = until(lambda: read('End of Flex column sample'))
                assert pos('Open release notes') == (x+9, y+36)
                print('PASS', exe, 'vertical Flex, nested gap, independent sidebar, hidden child, hit testing and Back')
                if '--column-only' in sys.argv:
                    return

            nav(win, addr, f'http://127.0.0.1:{site.server_port}/flex-auto-wrapper.html')
            edit, text = until(lambda: read('End of wrapper sample'))
            x, y = pos('Recent commits')
            sx, sy = pos('Release details')
            assert (sx, sy) == (x+252, y), (x, y, sx, sy)
            assert 'Hidden divider' not in text
            assert pos('Project maintainers') == (sx, sy+25)
            assert pos('End of release overview')[1] == y+50
            x, y = pos('Project files')
            assert pos('Repository contents') == (x+251, y)
            x, y = pos('Narrow source list')
            assert pos('Narrow sidebar') == (x+7, y+42), (x, y, pos('Narrow sidebar'))
            for first, second, inset in (
                ('Extra child fallback', 'First aside child', 7),
                ('Percentage fallback', 'Percentage child', 0),
                ('Anonymous text fallback', 'Bare heading', 0),
            ):
                x, y = pos(first)
                fx, fy = pos(second)
                assert fx == x+inset and fy > y, (first, x, y, fx, fy)
            if 'PinkGreen' in exe:
                ImageGrab.grab(window=win).save(root / 'output/flex-auto-wrapper-desktop.png')
            point = (sx+4) | ((sy+8) << 16)
            send(edit, 0x201, 1, point)
            send(edit, 0x202, 0, point)
            until(lambda: read('\u53e6\u4e00\u7bc7\u6587\u7ae0'))
            click(win, 193, 23)
            edit, text = until(lambda: read('End of wrapper sample'))
            assert pos('Release details') == (sx, sy)
            print('PASS', exe, 'automatic Flex wrapper basis, hidden child, box sizing, narrow wrap, unsupported fallback, link and Back')
            if '--wrapper-only' in sys.argv:
                return

            nav(win, addr, f'http://127.0.0.1:{site.server_port}/flex-nested-fallback.html')
            marker = 'End of nested repository lanes.'
            edit, text = until(lambda: read(marker))
            x, y = pos('Before the grid')
            assert pos('Nested notes') == (x, y+25), (x, y, pos('Nested notes'))
            assert pos('Nested files') == (x+126, y+25), pos('Nested files')
            assert pos('Another note') == (x, y+50)
            assert pos('Main continuation') == (x, y+75)
            assert pos('Aside starts') == (x+320, y)
            assert pos('Aside second') == (x+320, y+25)
            assert pos('After lanes')[1] == y+100
            rx, ry = pos('Left reference')
            assert pos('Log') == (rx+320, ry)
            assert pos('Files') == (rx+398, ry), (rx, ry, pos('Files'))
            assert pos('Right continuation') == (rx+320, ry+25), (rx, ry, pos('Right continuation'))
            assert pos('After right grid')[1] == ry+50
            fx, fy = pos('Fallback first')
            assert pos('Fallback second') == (fx, fy+25)
            assert pos('Outer aside intact') == (fx+320, fy)
            gx, gy = pos('Builds')
            assert pos('Tests') == (gx+99, gy) and pos('Grid aside') == (gx+320, gy), (gx, gy, pos('Tests'), pos('Grid aside'))
            for word in ('Nested notes', 'Nested files', 'Aside second', 'Log', 'Files'):
                # Preserve visual X order in the pick index, not source-lane order.
                index = text.index(word, text.index('Left reference')) if word == 'Files' else text.index(word)
                sx, sy = xy(index)
                picked = send(edit, 0xd7, 0, (sx+1) | ((sy+6) << 16))
                assert picked & 65535 == index, (word, picked, index, sx, sy)
            # A third simultaneous column must not turn a center gap into a link.
            gap = (x+120) | ((y+31) << 16)
            send(edit, 0x201, 1, gap)
            send(edit, 0x202, 0, gap)
            assert read(marker)
            if 'PinkGreen' in exe:
                ImageGrab.grab(window=win).save(root / 'output/flex-nested-grid-desktop.png')
            point = (x+4) | ((y+31) << 16)
            send(edit, 0x201, 1, point)
            send(edit, 0x202, 0, point)
            until(lambda: read('\u53e6\u4e00\u7bc7\u6587\u7ae0'))
            click(win, 193, 23)
            edit, text = until(lambda: read(marker))
            assert pos('Nested files') == (x+126, y+25)
            print('PASS', exe, 'nested two-track Grid in either Flex lane, three-way hit testing, local fallback and Back')
            if '--nested-grid-only' in sys.argv:
                return

            nav(win, addr, f'http://127.0.0.1:{site.server_port}/flex-nested-lanes.html')
            edit, text = until(lambda: read('End of repository layout sample.'))
            lx, top = pos('Project index')
            rx, rtop = pos('Project files')
            assert (rx-lx, rtop-top) == (197, 0), text
            assert pos('Index inset') == (lx+10, top+25)
            assert pos('Files inset') == (rx+11, top+25)
            assert 'Key \t Value' in text and 'Mode \t Local' in text, text
            assert pos('Value')[0] == pos('Local')[0] and pos('Key')[0] == lx+10
            picx, picy = xy(text.index('Files inset')+len('Files inset\r\n'))
            assert (picx, picy) == (rx+11+57, top+50), (picx, picy)
            assert pos('Open documentation') == (rx+11, picy+57)
            assert pos('After both columns')[1] == picy+57+25
            narrow, ny = pos('Narrow left')
            vertical, vy = pos('Initially vertical')
            assert narrow == vertical and ny < vy
            sx, sy = pos('Second left')
            ex, ey = pos('Second right')
            assert (ex-sx, ey-sy) == (320, 0)
            fx, fy = pos('Library files')
            assert pos('Release notes') == (fx+238, fy)
            nx, ny = pos('Package index')
            bx, by = pos('Build status')
            assert (bx-nx, by-ny) == (77, 0), (nx, ny, bx, by)
            zx, zy = pos('Browse')
            assert pos('Get started') == (zx+178, zy)
            assert site.hits['/local-half.png'] == 1, site.hits

            def painted():
                image = ImageGrab.grab(window=edit).convert('RGB')
                pic = image.crop((picx, picy, picx+114, picy+57))
                return pic.getcolors(1) == [(114*57, COLOR)] and image.getpixel((picx+114,picy)) != COLOR

            until(painted)
            if 'PinkGreen' in exe:
                ImageGrab.grab(window=win).save(root / 'output/flex-nested-lanes-desktop.png')

            x, y = pos('Open documentation')
            point = (x+4) | ((y+8) << 16)
            send(edit, 0x201, 1, point)
            send(edit, 0x202, 0, point)
            until(lambda: read('\u53e6\u4e00\u7bc7\u6587\u7ae0'))
            click(win, 193, 23)
            edit, text = until(lambda: read('End of repository layout sample.'))
            assert pos('Open documentation') == (x, y)
            print('PASS', exe, 'nested x/y, same-width table stops, 114x57 lane image, percentage and zero flex bases, narrow fallback, link and Back')

            nav(win, addr, f'http://127.0.0.1:{site.server_port}/flex-shrink.html')
            edit, text = until(lambda: read('End of width constraints.'))
            for first, second, difference in (
                ('Shrinking directory', 'Shrinking files', 197),
                ('Minimum directory', 'Minimum files', 217),
                ('Fixed directory', 'Flexible files', 257),
                ('Capped directory', 'Growing files', 137),
                ('Automatic directory', 'Automatic files', 197),
            ):
                x, y = pos(first)
                assert pos(second) == (x+difference, y), (first, second, x, y, pos(second))
            x, y = pos('Overwide directory')
            xx, yy = pos('Overwide files')
            assert (x == xx and y < yy), (x, y, xx, yy)
            auto_x, auto_y = pos('MMMMMMMMMMMMMMM')
            measured_x, measured_y = pos('Measured files')
            assert auto_y == measured_y and 197 < measured_x-auto_x < 260, (auto_x, auto_y, measured_x, measured_y)
            for first, second in (('Long word directory', 'Long word files'),
                                  ('Fallback directory', 'Unsupported text fallback')):
                x, y = pos(first)
                xx, yy = pos(second)
                assert x == xx and y < yy, (first, x, y, xx, yy)
            chinese = '\uff08\u76ee\u5f55\uff09\u6587\u4ef6\u3002'
            if ui.IsWindowUnicode(edit) or ct.windll.kernel32.GetACP() == 936:
                assert chinese in text, text
                cx, cy = pos(chinese)
                assert pos('Chinese files') == (cx+197, cy)
                for offset in (3, 6):
                    assert xy(text.index(chinese)+offset)[1] == cy
            rx, ry = pos('Shrinking files')
            picx, picy = xy(text.index('Shrinking files')+len('Shrinking files\r\n'))
            assert (picx, picy) == (rx+35, ry+25), (picx, picy, rx, ry)
            until(lambda: ImageGrab.grab(window=edit).convert('RGB').crop(
                (picx, picy, picx+70, picy+35)).getcolors(1) == [(70*35, COLOR)])
            if 'PinkGreen' in exe:
                ImageGrab.grab(window=win).save(root / 'output/flex-shrink-desktop.png')
            x, y = pos('Open release notes')
            continuation_x, continuation_y = xy(text.index('Open release notes')+len('Open release '))
            assert (continuation_x, continuation_y) == (x, y+25)
            point = (continuation_x+4) | ((continuation_y+8) << 16)
            send(edit, 0x201, 1, point)
            send(edit, 0x202, 0, point)
            until(lambda: read('\u53e6\u4e00\u7bc7\u6587\u7ae0'))
            click(win, 193, 23)
            edit, text = until(lambda: read('End of width constraints.'))
            assert pos('Open release notes') == (x, y)
            print('PASS', exe, 'weighted shrink, min/max freeze, zero shrink, Chinese automatic minimum, 70x35 image, overflow fallback, link and Back')

            nav(win, addr, f'http://127.0.0.1:{site.server_port}/flex-wrap.html')
            edit, text = until(lambda: read('End of Flex wrap sample.'))
            x, y = pos('Source code')
            assert pos('Project documentation') == (x+197, y)
            assert pos('Three active branches') == (x, y+25)
            assert pos('Latest releases') == (x, y+61), pos('Latest releases')
            assert pos('Open issues') == (x+197, y+61)
            assert pos('Contributors') == (x, y+122)
            assert pos('After wrapped sections')[1] == y+147
            nx, ny = pos('Narrow repository')
            assert pos('Narrow activity') == (nx, ny+34)
            dx, dy = pos('Dense sources')
            assert pos('Dense activity') == (dx+137, dy)
            assert pos('Builds and tests') == (dx+137, dy+25)
            assert pos('Dense releases') == (dx+297, dy)
            assert pos('Release index') == (dx+297, dy+30)
            assert pos('Dense last row') == (dx, dy+71)
            ox, oy = pos('Overpacked one')
            for i, word in enumerate(('two', 'three', 'four'), 1):
                assert pos('Overpacked '+word) == (ox, oy+25*i)

            gap = x+197+4 | ((y+55) << 16)
            gap_hit = send(edit, 0xd7, 0, gap)
            assert ct.c_int32(gap_hit).value == -1, (gap_hit, x, y)
            send(edit, 0x201, 1, gap)
            send(edit, 0x202, 0, gap)
            assert read('End of Flex wrap sample.')
            source = text.index('Three active branches')
            send(edit, 0xb1, source, source)
            send(edit, 0x100, 0x28, 0)  # Down skips the row gap.
            packed_selection = send(edit, 0xb0, 0, 0)
            assert packed_selection & 65535 == text.index('Latest releases')
            if 'PinkGreen' in exe:
                ImageGrab.grab(window=win).save(root / 'output/flex-wrap-desktop.png')
            link = x+201 | ((y+8) << 16)
            send(edit, 0x201, 1, link)
            send(edit, 0x202, 0, link)
            until(lambda: read('\u53e6\u4e00\u7bc7\u6587\u7ae0'))
            click(win, 193, 23)
            edit, text = until(lambda: read('End of Flex wrap sample.'))
            assert pos('Project documentation') == (x+197, y)
            rx, ry = pos('Release index')
            point = (rx+4) | ((ry+8) << 16)
            send(edit, 0x201, 1, point)
            send(edit, 0x202, 0, point)
            until(lambda: read('\u53e6\u4e00\u7bc7\u6587\u7ae0'))
            click(win, 193, 23)
            edit, text = until(lambda: read('End of Flex wrap sample.'))
            assert pos('Release index') == (rx, ry)
            print('PASS', exe, 'Flex wrap rows, three independent columns, row gaps, atomic fallback, keyboard and link history')
        finally:
            site.shutdown()
            worker.join()


if __name__ == '__main__':
    for name in [arg for arg in sys.argv[1:] if not arg.startswith("--")]:
        check(name)
