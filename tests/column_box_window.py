"""Signed client: validate layout, screen ink, native selection and click geometry."""
from collections import Counter
import ctypes as ct
from ctypes import wintypes as wt
from http.server import BaseHTTPRequestHandler,ThreadingHTTPServer
from threading import Thread
import tempfile,sys
from io import BytesIO
from PIL import ImageGrab,Image
from search_home_window import signed_browser,children,nav,send,until,ui,root,sample


class Origin(BaseHTTPRequestHandler):
    def log_message(self,*args):pass
    def do_GET(self):
        mime="text/html; charset=utf-8"
        self.server.hits[self.path]+=1
        if self.path=='/plain':data=b'<body>Default reader</body>'
        elif self.path=='/children':data=(sample/'direct-child.html').read_bytes()
        elif self.path=='/column':data=(sample/'column-box.html').read_bytes()
        elif self.path=='/picture':data=b"<body><main style='width:175px;margin-left:44px'><p>Image check</p><img src='/blue.png'></main></body>"
        elif self.path=='/blue.png':
            b=BytesIO();Image.new('RGB',(700,80),(7,128,226)).save(b,'PNG');data=b.getvalue();mime='image/png'
        else:data=b'<body>Destination reached</body>' 
        self.send_response(200);self.send_header('Content-Type',mime);self.send_header('Content-Length',str(len(data)));self.end_headers();self.wfile.write(data)


def check(exe):
    with tempfile.TemporaryDirectory() as tmp,ThreadingHTTPServer(('127.0.0.1',0),Origin) as site,signed_browser(exe,tmp) as (win,addr):
        site.hits=Counter();Thread(target=site.serve_forever,daemon=True).start();base=f'http://127.0.0.1:{site.server_port}'
        def read(marker):
            for h,c in children(win):
                if c==b'edit' and h!=addr and ui.IsWindowVisible(h):
                    b=ct.create_unicode_buffer(8000);ui.SendMessageW(h,13,len(b),ct.cast(b,ct.c_void_p))
                    if marker in b.value:return h,b.value
        def rect(h):
            r=wt.RECT();send(h,0xb2,0,ct.addressof(r));return r.left,r.right
        nav(win,addr,base+'/plain');plain,_=until(lambda:read('Default reader'));l,r=rect(plain)
        nav(win,addr,base+'/children');edit,text=until(lambda:read('Outside paragraph'))
        positions=[send(edit,0xd6,text.index(marker),0) for marker in ('Direct paragraph','Nested paragraph','Outside paragraph','Both classes','Single class')]
        assert -1 not in positions
        xs=[v&65535 for v in positions];assert xs==[l+32,l,l,l+48,l],(xs,l)
        print('PASS',exe,'direct / nested / outside / both classes / one class x:',xs)
        inset=[send(edit,0xd6,text.index(marker),0) for marker in ('Inset paragraph','Restored paragraph')]
        assert -1 not in inset and [v&65535 for v in inset]==[l+60,l],(inset,l)
        print('PASS',exe,'percentage inset / restored x:',[v&65535 for v in inset])
        sizing=[send(edit,0xd6,text.index(marker),0) for marker in ('Border sizing','Content sizing')]
        assert -1 not in sizing and [v&65535 for v in sizing]==[l+120,l+100],(sizing,l)
        print('PASS',exe,'border-box / content-box x:',[v&65535 for v in sizing])
        nav(win,addr,base+'/column');edit,text=until(lambda:read('窄栏阅读'));left,right=rect(edit)
        expected=l+12+(r-l-24-280-8-32)//2+32
        assert (left,right)==(expected,expected+280),((l,r),(left,right),(expected,expected+280))
        starts=[send(edit,0xbb,i,0) for i in range(send(edit,0xba,0,0))]
        bad=[(i,text[max(0,i-3):i+4]) for i in starts if i<len(text) and text[i] in '。，、；：！？）》】」』']
        assert not bad,('Chinese punctuation at soft line start',bad)
        for sentence in ('这一段用来检查真正的自动换行。文字应该在窄栏的右边提前折回，下一行仍然从同一个左边缘开始。','试一试：先拖选链接，再取消选择；单击它左边的空白不应跳转。'):
            assert sentence in text,('Source text was modified',text)
        print('Soft-line starts:',[text[i:i+3].strip() for i in starts if i<len(text)])
        def pos(i):
            v=send(edit,0xd6,i,0);assert v!=-1;return v&65535,(v>>16)&65535
        def packed(x,y):return x|y<<16
        def click_at(x,y):
            v=packed(x,y);send(edit,0x201,1,v);send(edit,0x202,0,v)
        a=text.index('这是一条');end=text.index('。',a);x,y=pos(a);b=next(i for i in range(a+1,end) if pos(i)[1]>y);xx,yy=pos(b)
        assert x==xx==left and '\n' not in text[a:end] and right-left==280
        def painted():
            pic=ImageGrab.grab(window=edit).convert('RGB');ink=(21,86,157)
            return ink in pic.crop((left,yy,right,yy+25)).getdata() and ink not in pic.crop((0,yy,left,yy+25)).getdata()
        until(painted,5)
        if 'PinkGreen' in exe:ImageGrab.grab(window=win).save(root/'output/column-kinsoku-desktop.png')
        hit=packed(xx+2,yy+5);send(edit,0x201,1,packed(x+2,y+5));send(edit,0x200,1,hit);send(edit,0x202,0,hit)
        selection=send(edit,0xb0,0,0);assert selection&65535==a and selection>>16>=b,selection
        click_at(left-6,yy+5);click_at(right+6,yy+5);assert site.hits['/local-article-next.html']==0 and read('窄栏阅读')
        click_at(xx+3,yy+5);until(lambda:read('Destination reached'));assert site.hits['/local-article-next.html']==1
        assert rect(until(lambda:read('Destination reached'))[0])==(l,r)
        nav(win,addr,base+'/picture');edit,_=until(lambda:read('Image check'));left,right=rect(edit)
        assert (left,right)==(l+44,l+44+175)
        def image_bounds():
            img=ImageGrab.grab(window=edit).convert('RGB');blue=(7,128,226);bg=img.getpixel((0,0))
            y=next((y for y in range(img.height) if img.getpixel((left,y))==blue),-1)
            return y>=0 and img.getpixel((left-1,y))==bg and img.getpixel((right-1,y))==blue and img.getpixel((right,y))==bg and img.getpixel((left,y+19))==blue and img.getpixel((left,y+20))==bg
        until(image_bounds,5);assert site.hits['/blue.png']==1
        print('PASS',exe,'default', (l,r),'column',(expected,expected+280),'soft wrap, colored pixels, cross-row selection, margin miss, second-row click, next page reset, 700x80 image -> 175x20');site.shutdown()

if __name__=='__main__':
    for exe in sys.argv[1:]:check(exe)
