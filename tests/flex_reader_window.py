"""Exercise visual fragments without changing original selection indices."""
from column_box_window import *
from page_packages import click

class FlexOrigin(Origin):
    def do_GET(self):
        if self.path not in ('/spread','/stack','/tall','/right','/too-small','/percent','/narrow-percent'):return super().do_GET()
        page=(sample/('flex-right.html' if self.path in ('/right','/too-small') else 'flex-reader.html')).read_bytes()
        if self.path=='/too-small':page=page.replace(b'width:148px',b'width:1600px')
        if self.path in ('/percent','/narrow-percent'):
            page=(sample/'flex-percent.html').read_bytes()
            if self.path=='/narrow-percent':page=page.replace(b'30%',b'7%').replace('索引完'.encode(),b'Narrow end')
        if self.path=='/stack':page=page.replace(b'display:flex',b'display:flex;flex-direction:column')
        if self.path=='/tall':page=page.replace(b'</nav>',b'<br>station'*40+b'</nav>')
        self.send_response(200);self.send_header('Content-Type','text/html; charset=utf-8');self.end_headers();self.wfile.write(page)

def check(exe):
    with tempfile.TemporaryDirectory() as tmp,ThreadingHTTPServer(('127.0.0.1',0),FlexOrigin) as site,signed_browser(exe,tmp) as (win,addr):
        site.hits=Counter();Thread(target=site.serve_forever,daemon=True).start();base=f'http://127.0.0.1:{site.server_port}'
        def read(marker):
            for h,c in children(win):
                if c==b'edit' and h!=addr and ui.IsWindowVisible(h):
                    b=ct.create_unicode_buffer(8000);ui.SendMessageW(h,13,len(b),ct.cast(b,ct.c_void_p))
                    if marker in b.value:return h,b.value
        def pos(i):
            v=send(edit,0xd6,i,0);return v&65535,ct.c_short(v>>16).value
        def go(path):
            nav(win,addr,base+path);return until(lambda:read('河岸编辑部'))
        edit,text=go('/spread');left=text.index('本期目录');right=text.index('清晨');ax,ay=pos(left);bx,by=pos(right)
        assert (bx-ax,by-ay)==(184,0),(ax,ay,bx,by,text)
        i=text.index('下一篇');j=next(k for k in range(i+1,text.index('回程')) if pos(k)[1]>pos(i)[1]);x,y=pos(j)
        assert x==bx and '。'!=text[j] and '\n' not in text[i:j]
        assert pos(text.index('本期完'))[1]>pos(text.index('回程'))[1]
        pack=lambda x,y:x|((y+3)<<16)
        target=pack(x+1,y);gap=pack(x-10,y)
        send(edit,0x201,1,gap);send(edit,0x202,0,gap)
        send(edit,0x201,1,pack(ax,ay));send(edit,0x200,1,target);send(edit,0x202,0,target)
        s=send(edit,0xb0,0,0);assert (s&65535,s>>16)==(left,j)
        assert read('本期完') and not site.hits['/local-article-next.html']
        # A hover without MK_LBUTTON is not a text drag. Genuine button-held
        # movement must still cancel a link even when released back at origin.
        send(edit,0x201,1,target);send(edit,0x200,1,gap);send(edit,0x202,0,target)
        assert read('本期完') and not site.hits['/local-article-next.html']
        send(edit,0x201,1,target);send(edit,0x200,0,gap);send(edit,0x202,0,target)
        try:until(lambda:read('Destination reached'))
        except AssertionError:raise AssertionError((site.hits,i,j,text[i:j+4],pos(i),(x,y),send(edit,0xd7,0,target))) from None
        click(win,193,23);edit,text=until(lambda:read('本期完'));assert pos(right)==(bx,by)
        edit,text=go('/tall');until(lambda:read('station'));edit,text=read('station');send(edit,0xb6,0,8000)
        assert send(edit,0xce,0,0)>0 and pos(text.index('本期完'))[1]>pos(text.rindex('station'))[1]
        nav(win,addr,base+'/stack');until(lambda:read('本期完') and 'station' not in read('本期完')[1]);edit,text=read('本期完')
        assert pos(right)[1]>pos(left)[1]
        nav(win,addr,base+'/right');edit,text=until(lambda:read('随刊目录'))
        r=wt.RECT();send(edit,0xb2,0,ct.addressof(r));left=text.index('潮水');right=text.index('随刊目录');lx,ly=pos(left);rx,ry=pos(right)
        assert (lx,ly,rx)==(r.left,ry,r.right-148),(lx,ly,rx,ry,r.right)
        i=text.index('下篇来信');j=next(k for k in range(i+1,text.index('来信完')) if pos(k)[1]>pos(i)[1]);x,y=pos(j)
        assert x==rx and '\n' not in text[i:j+1] and pos(text.index('来信完'))[0]==lx
        target=pack(x+1,y);gap=pack(x-14,y);send(edit,0x201,1,gap);send(edit,0x202,0,gap)
        send(edit,0x201,1,pack(lx,ly));send(edit,0x200,1,target);send(edit,0x202,0,target)
        s=send(edit,0xb0,0,0);assert (s&65535,s>>16)==(left,j) and site.hits['/local-article-next.html']==1
        send(edit,0x201,1,target);send(edit,0x202,0,target);until(lambda:read('Destination reached'))
        nav(win,addr,base+'/too-small');edit,text=until(lambda:read('随刊目录'));assert pos(right)[0]==lx and pos(right)[1]>pos(left)[1]
        nav(win,addr,base+'/percent');edit,text=until(lambda:read('索引完'))
        wx,wy=pos(text.index('西岸目录'));ex,ey=pos(text.index('东岸正文'))
        assert wx==ex==r.left+(r.right-r.left-401)//2
        assert pos(text.index('西岸正文'))==(wx+120+17,wy)
        assert pos(text.index('东岸目录'))==(ex+401-120,ey) and ey>wy
        nav(win,addr,base+'/narrow-percent');edit,text=until(lambda:read('Narrow end'))
        assert pos(text.index('西岸正文'))[1]>pos(text.index('西岸目录'))[1]
        assert pos(text.index('东岸目录'))[1]>pos(text.index('东岸正文'))[1]
        site.shutdown();print('PASS',exe,'fixed and percentage sidebars, nested 401px basis, links, selection, fallback')

if __name__=='__main__':
    for exe in sys.argv[1:]:check(exe)
