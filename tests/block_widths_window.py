"""Signed real window: mixed nested widths, paint, selection and link dispatch."""
from column_box_window import *

class Blocks(Origin):
    def do_GET(self):
        if self.path not in ('/mixed','/long','/overflow'):return super().do_GET()
        self.server.hits[self.path]+=1
        page=(sample/'block-widths.html').read_bytes()
        if self.path=='/long':page=page.replace(b'<footer>', b'<p>more text</p>'*36+b'<footer>')
        if self.path=='/overflow':page=page.replace(b'<footer>',b'<br>'*4200+b'<footer>')
        self.send_response(200);self.send_header('Content-Type','text/html; charset=utf-8');self.end_headers();self.wfile.write(page)

def check_blocks(exe):
    with tempfile.TemporaryDirectory() as tmp,ThreadingHTTPServer(('127.0.0.1',0),Blocks) as site,signed_browser(exe,tmp) as (win,addr):
        site.hits=Counter();Thread(target=site.serve_forever,daemon=True).start();base=f'http://127.0.0.1:{site.server_port}'
        def read(marker):
            for h,c in children(win):
                if c==b'edit' and h!=addr and ui.IsWindowVisible(h):
                    b=ct.create_unicode_buffer(20000);ui.SendMessageW(h,13,len(b),ct.cast(b,ct.c_void_p))
                    if marker in b.value:return h,b.value
        nav(win,addr,base+'/mixed');edit,text=until(lambda:read('页脚通栏'))
        def pos(i):
            v=send(edit,0xd6,i,0);return v&65535,(v>>16)&65535
        markers=['页首通栏','正文居中','引文链接','正文恢复','页脚通栏'];idx=[text.index(i) for i in markers];xy=[pos(i) for i in idx]
        r=wt.RECT();send(edit,0xb2,0,ct.addressof(r));w=min(440,(r.right-r.left)*76//100);main=r.left+(r.right-r.left-w)//2;note=main+(w-w*54//100)//2
        assert [x for x,y in xy]==[r.left,main,note,main,r.left],(r.left,r.right,xy,text)
        a=idx[2];b=next(i for i in range(a+1,idx[3]) if pos(i)[1]>xy[2][1]);x,y=pos(b);assert x==note and '。'!=text[b]
        assert '\n' not in text[a:b+1];pack=lambda x,y:x|(y<<16)
        def paint():
            pic=ImageGrab.grab(window=edit).convert('RGB');blue=(21,86,157)
            return blue in pic.crop((x,y,x+w*54//100,y+25)).getdata() and blue not in pic.crop((0,y,x,y+25)).getdata()
        until(paint,5)
        if 'PinkGreen' in exe:ImageGrab.grab(window=win).save(root/'output/block-widths-desktop.png')
        v=pack(x+1,y+4);send(edit,0x201,1,pack(xy[1][0],xy[1][1]+4));send(edit,0x200,1,v);send(edit,0x202,0,v)
        sel=send(edit,0xb0,0,0);assert (sel&65535,sel>>16)==(idx[1],b),sel
        color=(234,207,207) if 'PinkGreen' in exe else (201,215,227)
        until(lambda:color in ImageGrab.grab(window=edit).convert('RGB').crop((main,xy[1][1],main+w,xy[1][1]+25)).getdata(),5)
        left=pack(x-6,y+4);send(edit,0x201,1,left);send(edit,0x202,0,left);assert read('页脚通栏')
        send(edit,0x201,1,v);send(edit,0x202,0,v);until(lambda:read('Destination reached'));assert site.hits['/local-article-next.html']==1
        nav(win,addr,base+'/long');edit,text=until(lambda:read('more text'));send(edit,0xb6,0,8000);top=send(edit,0xce,0,0);assert top>30,top
        assert pos(text.index('页脚通栏'))[0]==r.left;send(edit,0xb6,0,-8000);assert send(edit,0xce,0,0)==0
        nav(win,addr,base+'/overflow');edit,text=until(lambda:read('页脚通栏'));assert pos(text.index('引文链接'))[0]==r.left
        assert send(edit,0xba,0,0)>4096 and '正文恢复' in text
        print('PASS',exe,'row origins',xy,'cross-block selection, margin, second-line link, scroll',top);site.shutdown()

if __name__=='__main__':
    for name in sys.argv[1:]:check_blocks(name)
