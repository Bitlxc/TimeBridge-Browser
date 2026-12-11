"""Signed independent reader: compare inherited/cascaded ink in precise EDIT ranges."""
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
from functools import partial
from threading import Thread
import ctypes as ct
import sys
import tempfile
from PIL import ImageGrab
from search_home_window import signed_browser, children, nav, send, until, ui, root, sample


def check(name):
    with tempfile.TemporaryDirectory() as tmp, ThreadingHTTPServer(('127.0.0.1',0),partial(SimpleHTTPRequestHandler,directory=str(sample))) as site, signed_browser(name,tmp) as (win,addr):
        Thread(target=site.serve_forever,daemon=True).start()
        nav(win,addr,f'http://127.0.0.1:{site.server_port}/author-css.html')
        def content():
            for h,c in children(win):
                if c==b'edit' and h!=addr and ui.IsWindowVisible(h):
                    buf=ct.create_unicode_buffer(8192)
                    ui.SendMessageW(h,13,len(buf),ct.cast(buf,ct.c_void_p))
                    if '下一页' in buf.value:return h,buf.value
        edit,text=until(content)
        assert '不应该' not in text and 'A   B\r\n    第二行' in text and '\r\n这句另起一行' in text,text
        def pos(i):
            v=send(edit,0xd6,i,0);assert v!=-1
            return v&65535,v>>16&65535
        def painted():
            image=ImageGrab.grab(window=edit).convert('RGB')
            for word,color in [('绿色父段',(24,112,66)),('子项也绿',(24,112,66)),('这段蓝色',(21,86,157)),('这段暗红',(148,48,73))]:
                i=text.index(word);x,y=pos(i);end,_=pos(i+len(word)-1)
                if sum(p==color for p in image.crop((x,y,end,y+27)).getdata())<3:return False
            return True
        until(painted,5)
        if 'PinkGreen' in name:ImageGrab.grab(window=win).save(root/'output/author-css-desktop.png')
        site.shutdown()
        print('PASS',name,'visible author CSS colors, inheritance, specificity, important, whitespace and hidden content')

if __name__=='__main__':
    for name in sys.argv[1:]:check(name)
