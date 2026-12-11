"""Color package round trip, alpha compositing, legacy switch and cached restart."""
import io
import sys
import tempfile
import threading
from http.server import ThreadingHTTPServer
from pathlib import Path
from PIL import Image
from page_packages import Site, files, requests, image, nav, until, settled
from article_origin_window import signed_browser

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'demo/folio'))
from article import encode_article

def main(theme):
    im=Image.new('RGBA',(80,24))
    im.paste((218,41,62,255),(0,0,20,24)); im.paste((34,97,219,255),(20,0,40,24))
    im.paste((220,80,20,128),(40,0,60,24))
    buf=io.BytesIO(); im.save(buf,format='PNG')
    layout,assets,_=encode_article('<img src="a.png">','http://sample.test/',(),lambda _:buf.getvalue())
    assert layout.startswith(b'TBP2') and len(assets)==1
    files['/color.tbp']=layout
    key,blob=next(iter(assets.items())); path='/res/'+key+'.b'; files[path]=blob
    requests.clear()
    with tempfile.TemporaryDirectory(dir=Path(__file__).resolve().parents[1]/'build') as tmp,ThreadingHTTPServer(('127.0.0.1',0),Site) as server:
        threading.Thread(target=server.serve_forever,daemon=True).start()
        url=f'http://127.0.0.1:{server.server_port}'
        for turn in range(2):
            with signed_browser(f'TimeBridge-Interactive-{theme}-Win98-MMX.exe',tmp) as (win,addr):
                if not turn:
                    nav(win,addr,'about:folio'); settled(win,addr); legacy=image(win).tobytes()
                nav(win,addr,url+'/color.tbp')
                def painted():
                    pic=image(win); y=52
                    return pic if pic.getpixel((210,y))==(218,41,62) else None
                pic=until(painted); bg=pic.getpixel((200,52))
                assert pic.getpixel((230,52))==(34,97,219) and pic.getpixel((270,52))==bg
                assert pic.getpixel((250,52))==tuple((a*128+b*127+127)//255 for a,b in zip((220,80,20),bg))
                if not turn:
                    nav(win,addr,url+'/specimen.tbp')
                    until(lambda:requests['/specimen.tbp'] and image(win).tobytes()==legacy)
            files.pop(path,None)
        server.shutdown()
    assert requests[path]==1 and requests['/color.tbp']==2
    print(theme,'PASS original RGB, partial/zero alpha, disk asset reuse on restart')

if __name__=='__main__':
    for theme in sys.argv[1:]:main(theme)
