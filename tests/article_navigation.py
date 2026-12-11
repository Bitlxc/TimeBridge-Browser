"""Drive plain Chinese HTML through the real address bar, links and fallback."""
from pathlib import Path
import ctypes as ct
import os
import sys
import tempfile
import threading
import time
from unittest.mock import patch
from collections import Counter
from page_packages import browser, nav, settled, image, click, handles, proc_pid, until, send, ui
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'demo/folio'))
from prerender import Converter, Handler


def main(exe):
    hits = Counter()
    entered, release = threading.Event(), threading.Event()
    pause_return, resume_return = threading.Event(), threading.Event()
    hold_asset, release_asset = threading.Event(), threading.Event()
    original = Handler.do_GET
    def counted(handler):
        hits[(handler.path,handler.headers.get('X-TimeBridge-URL'))] += 1
        if handler.path=='/render' and not entered.is_set():
            entered.set(); release.wait(4)
        if handler.path=='/render' and hits[(handler.path,handler.headers.get('X-TimeBridge-URL'))]==4 and pause_return.is_set():
            resume_return.wait(4)
        if handler.path.startswith('/res/') and not release_asset.is_set():
            asset_count = sum(n for (path,_),n in hits.items() if path.startswith('/res/'))
            if asset_count==1:
                time.sleep(.35)
            if asset_count==2:
                hold_asset.set(); release_asset.wait(4)
        original(handler)
    with Converter(('127.0.0.1',0),'msyh.ttc',[]) as server, tempfile.TemporaryDirectory() as temp:
        root = f'http://127.0.0.1:{server.server_port}'
        first, second = [root+'/sample/'+name+'.html' for name in ('article','next')]
        server.origins.add(root)
        threading.Thread(target=server.serve_forever,daemon=True).start()
        with patch.object(Handler,'do_GET',counted), patch.dict(os.environ,TIMEBRIDGE_RENDER_URL=root+'/render'):
            with browser(exe,temp) as (win,edit):
                nav(win,edit,first); assert entered.wait(3)
                # Wait for the delayed card, then hold the second asset to read
                # the first measured ETA without racing a local cache fill.
                until(lambda: image(win).getpixel((512,290-88))!=image(win).getpixel((300,290-88)))
                layout_card=image(win); eta_box=(530,434-88,636,454-88)
                release.set(); assert hold_asset.wait(3)
                until(lambda:image(win).crop(eta_box).tobytes()!=layout_card.crop(eta_box).tobytes())
                with_eta=image(win)
                assert with_eta.getpixel((387,375-88))!=layout_card.getpixel((387,375-88))
                if len(sys.argv)>2:
                    with_eta.crop((348,176,676,406)).save(sys.argv[2])
                release_asset.set(); settled(win,edit)
                top = image(win); send(win,0x100,0x23,0); ui.UpdateWindow(win); foot=image(win)
                assert top.tobytes()!=foot.tobytes() and hits[('/render',first)]==1
                assert hits[('/sample/letters.png',None)]==1 and hits[('/sample/article.html',None)]==1
                click(win,245,670); until(lambda:hits[('/render',second)]); settled(win,edit)
                assert image(win).tobytes()!=foot.tobytes()
                click(win,193,23); until(lambda:hits[('/render',first)]==2); settled(win,edit)
                assert image(win).tobytes()==foot.tobytes()
                click(win,245,670); until(lambda:hits[('/render',second)]==2); settled(win,edit)
                click(win,245,565); until(lambda:hits[('/render',first)]==3); settled(win,edit)
                assert image(win).tobytes()==foot.tobytes(), 'article return link lost the departure position'
                # Re-enter the link and refresh during the pending Back load.
                click(win,245,670); until(lambda:hits[('/render',second)]==3); settled(win,edit)
                pause_return.set(); click(win,193,23); until(lambda:hits[('/render',first)]==4)
                send(win,0x100,0x74,0); resume_return.set()
                until(lambda:hits[('/render',first)]==5); settled(win,edit)
                assert image(win).tobytes()==foot.tobytes(), 'refresh during Back erased the saved offset'
                assert all(n==1 for (path,_),n in hits.items() if path.startswith('/res/'))
            # An unavailable converter must preserve the original text reader.
            with patch.dict(os.environ,TIMEBRIDGE_RENDER_URL=root+'/missing'), browser(exe,temp) as (win,edit):
                nav(win,edit,first)
                def fallback():
                    for h,cls in handles(win,proc_pid(win)):
                        if h!=edit and cls==b'edit' and ui.IsWindowVisible(h):
                            buf=ct.create_string_buffer(4096); send(h,0xd,len(buf),ct.addressof(buf))
                            if len(buf.value)>100: return True
                until(fallback); assert hits[('/missing',first)]==1
        server.shutdown()
    print('PASS ordinary article, Chinese layout, linked image, relative link, back scroll, shared cache and fallback')

if __name__=='__main__': main(Path(sys.argv[1]).resolve())
