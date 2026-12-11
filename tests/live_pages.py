"""Check live score updates through an installed Win98 candidate's real window."""
from collections import Counter
import os
from pathlib import Path
import sys
import tempfile
import threading
import time
from unittest.mock import patch
from PIL import ImageChops
from page_packages import browser, nav, settled, image, until, send, ui
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'demo/folio'))
from prerender import Converter, Handler


def check(exe, h5=False):
    hits = Counter()
    responses = Counter()
    score = 0
    fail_asset = False
    get = Handler.do_GET
    def controlled(h):
        hits[h.path] += 1
        if h.path == '/sample/score.html' or (h5 and h.path == '/render'):
            h.server.score_start = time.monotonic()-6*score
        if fail_asset and h.path.startswith('/res/'):
            return h.send_error(503)
        get(h)
    def record(h, code='-', size='-'):
        responses[(h.path,int(code))] += 1
    with Converter(('127.0.0.1',0),'msyh.ttc',[]) as server, tempfile.TemporaryDirectory() as tmp:
        root = f'http://127.0.0.1:{server.server_port}'
        url = root + ('/sample/h5.html' if h5 else '/sample/score.html')
        if h5:
            server.enable_h5([url])
        server.origins.add(root)
        threading.Thread(target=server.serve_forever,daemon=True).start()
        try:
            with patch.object(Handler,'do_GET',controlled), patch.object(Handler,'log_request',record), patch.dict(os.environ,TIMEBRIDGE_RENDER_URL=root+'/render'), browser(exe,tmp) as (win,edit):
                nav(win,edit,url); settled(win,edit)
                if h5:
                    until(lambda:responses[('/render',304)]>=1)
                top = image(win)
                send(win,0x100,0x23,0); ui.UpdateWindow(win); foot=image(win)
                assert top.tobytes()!=foot.tobytes(), 'sample must scroll'
                assets = lambda: sum(n for path,n in hits.items() if path.startswith('/res/'))
                baseline = assets()
                until(lambda:responses[('/render',304)]>=1)
                assert assets()==baseline and image(win).tobytes()==foot.tobytes()
                fail_asset=True; score=1
                until(lambda:any(path.startswith('/res/') and code==503 for path,code in responses))
                assert image(win).tobytes()==foot.tobytes(), 'failed update replaced the current view'
                fail_asset=False
                def changed():
                    return ImageChops.difference(foot,image(win)).getbbox()
                box=until(changed,14)
                assert box[2]-box[0]<80 and box[3]-box[1]<50, box
                updated=image(win)
                assert assets()==baseline+2, 'expected one failed and one successful sprite request'
                send(win,0x100,0x74,0); settled(win,edit)
                assert image(win).tobytes()==updated.tobytes(), 'patched view differs from a full render'
                nav(win,edit,root+'/sample/article.html'); settled(win,edit)
                requests=hits['/render']; time.sleep(2.6)
                assert hits['/render']==requests, 'static page inherited live polling'
                print(f'PASS 304, failed asset, retry, preserved scroll, one changed sprite, pixel diff {box}, full render equality, stop on navigation')
        finally:
            server.shutdown()

if __name__=='__main__': check(Path(sys.argv[1]).resolve(), '--h5' in sys.argv[2:])
