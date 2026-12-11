"""End-to-end H5 protocol regression using a real Chromium and WebSocket."""
from collections import Counter
from http.client import HTTPConnection
from pathlib import Path
import sys
import threading
import time
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'demo/folio'))
import h5_pages
from prerender import Converter, Handler


def check():
    hits = Counter()
    socket_closed = threading.Event()
    original = Handler.do_GET
    def record(handler):
        hits[handler.path] += 1
        original(handler)
        if handler.path == '/sample/score-stream':
            socket_closed.set()

    with Converter(('127.0.0.1', 0), 'msyh.ttc', []) as server:
        root = f'http://127.0.0.1:{server.server_port}'
        url = root + '/sample/h5.html'
        server.origins.add(root)
        # Same opt-in as CLI, with a short lease for the cleanup check.
        server.enable_h5([url])
        server.h5.idle = 2
        threading.Thread(target=server.serve_forever, daemon=True).start()
        def poll(tag=None):
            conn = HTTPConnection('127.0.0.1', server.server_port, timeout=26)
            try:
                headers = {'X-TimeBridge-URL': url}
                if tag:
                    headers['If-None-Match'] = tag
                conn.request('GET', '/render', headers=headers)
                resp = conn.getresponse()
                data = resp.read()
                assert resp.status in (200,304), (resp.status, data)
                assert resp.getheader('X-TimeBridge-Refresh') == '2'
                return resp.status, resp.getheader('ETag'), data
            finally:
                conn.close()
        try:
            with patch.object(Handler, 'do_GET', record), patch.object(h5_pages, 'encode_article', wraps=h5_pages.encode_article) as encode:
                server.score_start = time.monotonic()
                _, tag, layout = poll()
                end = time.monotonic()+5
                while '1 : 0' not in encode.call_args.args[0] and time.monotonic()<end:
                    time.sleep(.1)
                    _,tag,layout = poll()
                assert '1 : 0' in encode.call_args.args[0]
                count = encode.call_count
                assert poll(tag) == (304,None,b'') and encode.call_count == count
                server.score_start = time.monotonic()-6
                end = time.monotonic()+4
                while time.monotonic()<end:
                    time.sleep(.25)
                    status, new_tag, new_layout = poll(tag)
                    if status == 200:
                        break
                assert status == 200 and new_tag != tag and '1 : 1' in encode.call_args.args[0]
                records = lambda data: [data[14+i*41+9:14+(i+1)*41] for i in range(int.from_bytes(data[8:10],'little'))]
                assert len(set(records(new_layout))-set(records(layout))) == 1
                assert hits['/sample/teams.png'] == hits['/sample/h5.html'] == hits['/sample/score-stream'] == 1, hits
                # Drop the upstream socket while the client is reading. The page's
                # reconnect logic must recover in the same host context.
                server.stopping.set()
                assert socket_closed.wait(1.8)
                assert poll(new_tag)[0] == 304
                server.score_start = time.monotonic()
                server.stopping.clear()
                end = time.monotonic()+5
                while time.monotonic()<end:
                    time.sleep(.2)
                    status, back_tag, restored = poll(new_tag)
                    if status == 200:
                        break
                assert (back_tag, restored) == (tag, layout)
                assert hits['/sample/score-stream'] == 2 and hits['/sample/h5.html'] == 1
                thread = server.h5.workers[url][1]
                thread.join(timeout=6)
                assert not thread.is_alive() and not server.h5.workers
                print('PASS WebSocket DOM scores, 304 without encoding, one changed sprite, one source load, one image, upstream reconnect, idle cleanup')
        finally:
            server.shutdown()

def check_image_recovery():
    # The DOM stays identical while the upstream image recovers.
    hits = Counter()
    original = Handler.do_GET
    def respond(handler):
        hits[handler.path] += 1
        if handler.path == '/image-recovery.html':
            return handler.reply('text/html', b'<main><p>Score</p><img src="/sample/teams.png" alt="Teams"></main>')
        if handler.path == '/sample/teams.png' and hits[handler.path] == 1:
            return handler.send_error(503)
        original(handler)

    with Converter(('127.0.0.1', 0), 'msyh.ttc', []) as server:
        root = f'http://127.0.0.1:{server.server_port}'
        url = root + '/image-recovery.html'
        server.origins.add(root)
        server.enable_h5([url])
        threading.Thread(target=server.serve_forever, daemon=True).start()
        try:
            with patch.object(Handler, 'do_GET', respond):
                layout, _, _, tag = server.h5.render(url)
                assert hits['/sample/teams.png'] == 1
                assert server.h5.render(url)[3] == tag
                assert hits['/sample/teams.png'] == 1
                end = time.monotonic() + 4
                while time.monotonic() < end:
                    time.sleep(.25)
                    restored, _, _, new_tag = server.h5.render(url)
                    if tag != new_tag:
                        break
                assert restored != layout and new_tag != tag, 'recovered source image never reached the layout'
                assert hits['/sample/teams.png'] == 2 and hits['/image-recovery.html'] == 1
                assert server.h5.render(url)[3] == new_tag and hits['/sample/teams.png'] == 2
                print('PASS source image 503, readable fallback, bounded retry, recovery with stable DOM')
        finally:
            server.shutdown()

def check_block_reuse():
    from PIL import ImageFont
    from article import encode_article
    import article
    fonts = [ImageFont.truetype('msyh.ttc', n) for n in (20,32)]
    old = '<p>1</p><p>Stable</p><a href="next">Next</a>'
    new = '<p>2</p><p>Added</p><p>Stable</p><a href="next">Next</a>'
    cache = {}
    args = ('http://localhost/', fonts, None)
    encode_article(old, *args, cache)
    with patch.object(article, 'mask_asset', wraps=article.mask_asset) as raster:
        actual = encode_article(new, *args, cache)
        assert raster.call_count == 2
    assert actual == encode_article(new, *args)
    print('PASS moved text and link coordinates match full encoding; only two new lines baked')

if __name__ == '__main__':
    check_image_recovery()
    check_block_reuse()
    check()
