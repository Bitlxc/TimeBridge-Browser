"""Signed reader, real HTTP: external sheet order/dedup and scoped pixels."""
from collections import Counter
from contextlib import contextmanager
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from threading import Thread
import ctypes as ct
import sys
import tempfile
from PIL import ImageGrab
from page_packages import click
from search_home_window import signed_browser, children, nav, send, until, ui, root, sample


REPO_HTML = b"""<!doctype html><html><head><meta charset=utf-8><title>Alder archive</title>
<style>@layer base, module;</style>
<link rel=stylesheet href=/archive/layout.css media="(calc(64rem - .02px) &lt; width &lt; 72rem)">
<link rel=stylesheet href=/archive/compact.css media="(width &lt;= calc(64rem - .02px))">
<link rel=stylesheet href=/archive/noise-a.css><link rel=stylesheet href=/archive/noise-b.css>
<link rel=stylesheet href=/archive/over-page-budget.css>
<style>.ArchiveRepositorySidebarNoticeExpandedModule{display:block}</style>
<link rel=stylesheet href=/archive/layout.css media="(width >= 64rem)">
</head><body><header><h1>Alder archive</h1></header><div class=ArchiveRepositoryOwnerLayoutContentLongName>
<main><h2>Source tree</h2><div><a href=/archive/guide>Read the build guide</a></div></main>
<aside><h2>Project details</h2><div>BSD license</div>
<div class=ArchiveRepositorySidebarNoticeExpandedModule data-is-hidden=true>Dismissed notice</div>
<div class=ArchiveRepositorySidebarNoticeExpandedModule data-is-hidden=false>Visible notice</div></aside></div>
<footer>Archive footer</footer></body></html>"""
REPO_CSS = b"""@layer module{
:root{--actual-archive-gap:17px}
.ArchiveRepositoryOwnerLayoutContentLongName{width:501px;margin:auto;font-size:16px;line-height:25px}
.ArchiveRepositoryOwnerLayoutContentLongName h2{font-size:24px;line-height:32px;margin:0}
@media (width <= calc(64rem - .02px)){.ArchiveRepositoryOwnerLayoutContentLongName{display:block}}
@media (width >= 64em) and (width < calc(72rem + .02px)){.ArchiveRepositoryOwnerLayoutContentLongName{display:grid;grid-template-columns:minmax(0,1fr) 180px;gap:var(--archive-lane-gap)}}
.ArchiveRepositorySidebarNoticeExpandedModule:where([data-is-hidden=true]){display:none!important}
}
@layer base{#not-used{display:none}.ArchiveRepositoryOwnerLayoutContentLongName{display:block}}
"""


MARGIN_HTML = b"""<!doctype html><html><head><meta charset=utf-8>
<link rel=stylesheet href=/archive/margins.css></head><body>
<div class=plain>
<div>Previous block</div><div class=top><a href=/archive/guide>First linked block</a></div>
<div class=following>Following block</div><div>Ordinary block</div>
</div>
<div class=project><main><div class=lane-top>Delayed left lane</div><div class=lane-second>Second left lane</div></main>
<aside><div>Right lane starts</div><div>Second right lane</div></aside></div>
<div>After both lanes</div></body></html>"""
MARGIN_CSS = b"""body{font-size:16px;line-height:40px}
.top{margin-block:15px 24px}.following{margin-top:34px}
.project{display:grid;width:501px;margin:auto;grid-template-columns:minmax(0,1fr) 180px;gap:17px}
.lane-top{margin-block:18px 21px}.lane-second{margin-block:31px 27px}
"""


CSP_CASES = {
    '/csp-style': (["default-src 'none'; style-src 'self'"], True),
    '/csp-default': (["script-src 'none'; DEFAULT-SRC\t'SELF'"], True),
    '/csp-element': (["style-src 'none'; style-src-elem 'self'"], True),
    '/csp-duplicate': (["style-src 'self'; style-src 'none'"], True),
    '/csp-element-deny': (["style-src 'self'; style-src-elem 'none'"], False),
    '/csp-repeat': (["style-src 'self'", "default-src 'none'"], False),
    '/csp-list': (["style-src 'self', default-src 'none'"], False),
    '/csp-ancestors-only': (["frame-ancestors 'none'; script-src 'none'"], True),
    '/csp-passive-directives': (["OBJECT-SRC 'none'; Base-Uri 'none'; script-src 'none'"], True),
    '/csp-passive-and-deny': (["object-src 'none'; base-uri 'none'", "style-src-elem 'none'"], False),
    '/csp-passive-and-unknown': (["object-src 'none'; base-uri 'none'; require-sri-for style"], False),
    '/csp-ancestors-and-allow': (["frame-ancestors 'self'", "style-src 'self'"], True),
    '/csp-ancestors-and-deny': (["frame-ancestors 'self'", "default-src 'none'"], False),
    '/csp-unknown-style-requirement': (["frame-ancestors 'self'; require-sri-for style"], False),
    '/csp-upgrade-http': (["upgrade-insecure-requests; style-src 'self'"], False),
    '/csp-sandbox': (["sandbox; style-src 'self'"], False),
    '/csp-other-origin': (["style-src https://assets.example.test"], False),
}


class Origin(BaseHTTPRequestHandler):
    def log_message(self,*args): pass
    def do_GET(self):
        self.server.hits[self.path]+=1
        kind='text/html; charset=utf-8'; code=200; headers={}; csp=[]
        if self.path=='/nested/test':
            data=(sample/'external-css.html').read_bytes().replace(b'"external-scope.css"',b'"../external-scope.css"').replace(b'"./external-scope.css#again"',b'"/unused/../external-scope.css#again"')
        elif self.path=='/fresh':
            data=b'<head><link rel="stylesheet" href="/external-scope.css" media="print, screen and (min-width:1024px)"><link rel="stylesheet" href="/must-not-fetch" media="(max-width:1023px)"><style>@media screen and (width:1024px){.old-layout{display:none}}</style></head><body><p class="revision">Old revision</p><p class="old-layout">Wrong viewport</p>Fresh navigation</body>'
        elif self.path=='/total-budget':
            data=b'<head><link rel=stylesheet href=/large-a.css><link rel=stylesheet href=/large-b.css><link rel=stylesheet href=/large-c.css></head><body><div class=budget><main>Budget main</main><aside>Budget sidebar</aside></div><footer>Budget fallback</footer></body>'
        elif self.path in ('/large-a.css','/large-b.css','/large-c.css'):
            kind='text/css'
            tail=(b'.budget{display:flex;width:501px;margin:auto;gap:0}.budget main{flex:1;min-width:0}.budget aside{width:180px;margin-left:17px}' if self.path=='/large-a.css' else b'.budget{color:green}')
            size=700*1024
            data=b'/*'+b'x'*(size-len(tail)-4)+b'*/'+tail
        elif self.path=='/archive/':
            data=REPO_HTML
        elif self.path=='/archive/layout.css':
            kind='text/css'
            data=b'\xef\xbb\xbf/*'+b'x'*(333776-len(REPO_CSS)-7)+b'*/'+REPO_CSS
        elif self.path in ('/archive/noise-a.css','/archive/noise-b.css'):
            kind='text/css'
            tokens = (b':root{'+b''.join(f'--unused-theme-{i}:#555;'.encode() for i in range(1800))
                      +b'--archive-lane-gap:var(--actual-archive-gap, 35px)}') if self.path.endswith('a.css') else b''
            data=b'/*'+b'n'*(768*1024-4-len(tokens))+b'*/'+tokens
        elif self.path=='/archive/over-page-budget.css':
            kind='text/css'; data=b'.ArchiveRepositorySidebarNoticeExpandedModule{display:none!important}'+b' '*(200*1024)
        elif self.path=='/archive/margins':
            data=MARGIN_HTML
        elif self.path=='/archive/margins.css':
            kind='text/css'; data=MARGIN_CSS
            if self.server.hits[self.path]==2:
                data+=b'.following{margin-top:44px}'
        elif self.path=='/archive/guide':
            data=b'<article><h1>Alder build guide</h1><p>Run the release tests.</p></article>'
        elif self.path=='/external-scope.css':
            kind='text/css'; data=(sample/'external-scope.css').read_bytes()
            if self.server.hits[self.path]==2:data+=b'.revision{display:none}'
            assert self.headers['Accept']=='text/css'
        elif self.path in ['/policy','/late-base','/decline']:
            late='<base href="/other/">' if self.path=='/late-base' else ''
            if self.path=='/policy':headers['Content-Security-Policy']="default-src 'none'"
            paths=[self.server.foreign+'/cross.css','/redirect','/wrong','/oversize','/wrong#again'] if self.path=='/decline' else ['/must-not-fetch']
            links=''.join('<link rel="stylesheet" href="'+path+'">' for path in paths)
            data=('<head>'+links+late+'</head><body><p class="visible">Fallback '+self.path+'</p></body>').encode()
        elif self.path=='/redirect':code=302;headers['Location']=self.server.foreign+'/redirected';data=b''
        elif self.path=='/oversize':kind='text/css';data=b'.visible{display:none}'+b' '*(768*1024)
        elif self.path=='/attributes':
            data=b'<head><link rel="stylesheet" href="/attributes.css"></head><body><section data-pane="repo"><p class="lead" data-state="LIVE">Padded lead</p><p data-omit>Hidden lead</p></section><p class="lead" data-state="LIVE">Plain lead</p></body>'
        elif self.path=='/attributes.css':
            kind='text/css'
            data=b'[data-pane=repo]>.lead[data-state=live i]{margin-left:48px}[data-pane]>[data-omit]{display:none}'
        elif self.path in CSP_CASES:
            csp, _ = CSP_CASES[self.path]
            data=(f'<head><link rel="stylesheet" href="{self.path}.css">'
                  f'<link rel="stylesheet" href="{self.server.foreign}/blocked.css"></head>'
                  f'<body><p>Policy fixture {self.path}.</p><p class="extra">Conditional line</p></body>').encode()
        elif self.path.endswith('.css') and self.path[:-4] in CSP_CASES:
            kind='text/css'; data=b'.extra{display:none}'
        elif self.path=='/menu':
            data=b'<head><link rel="stylesheet" crossorigin="" href="/menu.css"></head><body><main style="opacity:0"><div class="popup"><img style="opacity:1" src="/hidden.png" alt="Hidden code"></div><p class="popup" style="opacity:.5">Still visible</p><img src="/visible.png" alt="Visible picture"></main></body>'
        elif self.path=='/menu.css':kind='text/css';data=b'/*'+b'x'*81000+b'*/.popup{position:absolute;opacity:0%}.popup:hover{opacity:1}'
        else:kind='text/plain';data=b'.visible{display:none}'
        self.send_response(code);self.send_header('Content-Type',kind);self.send_header('Content-Length',str(len(data)))
        for k,v in headers.items():self.send_header(k,v)
        for policy in csp:self.send_header('Content-Security-Policy',policy)
        self.end_headers()
        try:
            self.wfile.write(data)
        except (BrokenPipeError,ConnectionResetError):
            if self.path not in ('/oversize','/archive/over-page-budget.css'):
                raise


@contextmanager
def origin():
    with ThreadingHTTPServer(('127.0.0.1',0),Origin) as site:
        site.hits=Counter()
        worker=Thread(target=site.serve_forever,daemon=True)
        worker.start()
        try:
            yield site
        finally:
            site.shutdown()
            worker.join()


def check(name):
    with tempfile.TemporaryDirectory() as tmp,origin() as site,origin() as other,signed_browser(name,tmp) as (win,addr):
        site.foreign=f'http://127.0.0.1:{other.server_port}';base=f'http://127.0.0.1:{site.server_port}'
        def content(marker):
            for h,c in children(win):
                if c==b'edit' and h!=addr and ui.IsWindowVisible(h):
                    b=ct.create_unicode_buffer(8192);ui.SendMessageW(h,13,len(b),ct.cast(b,ct.c_void_p))
                    if marker in b.value:return h,b.value
        nav(win,addr,base+'/nested/test');edit,text=until(lambda:content('末尾内嵌胜出'));assert '1024 px 下不应显示此句' not in text,text
        def painted():
            pic=ImageGrab.grab(window=edit).convert('RGB')
            for word,color in [('区域内链接',(21,86,157)),('区域外链接',(117,84,33)),('重复外链胜出',(24,112,66)),('末尾内嵌胜出',(148,48,73))]:
                i=text.index(word);pos=send(edit,0xd6,i,0);end=send(edit,0xd6,i+len(word)-1,0);x=pos&65535;y=pos>>16&65535
                if sum(px==color for px in pic.crop((x,y,end&65535,y+27)).getdata())<3:return False
            return True
        until(painted,5)
        if 'PinkGreen' in name:ImageGrab.grab(window=win).save(root/'output/external-css-desktop.png')
        for page in ('/policy','/late-base','/decline'):
            nav(win,addr,base+page);until(lambda:content('Fallback '+page))
        nav(win,addr,base+'/fresh');_,fresh=until(lambda:content('Fresh navigation'));assert 'Old revision' not in fresh and 'Wrong viewport' not in fresh,fresh
        nav(win,addr,base+'/attributes');edit,attr_text=until(lambda:content('Plain lead'))
        assert 'Hidden lead' not in attr_text,attr_text
        padded=send(edit,0xd6,attr_text.index('Padded lead'),0)
        plain=send(edit,0xd6,attr_text.index('Plain lead'),0)
        assert padded!=-1 and plain!=-1 and (padded&65535)-(plain&65535)==48,(padded,plain,attr_text)
        assert site.hits['/attributes.css']==1,site.hits
        nav(win,addr,base+'/menu');_,menu=until(lambda:content('Still visible'))
        assert 'Hidden code' not in menu and 'Visible picture' in menu,menu
        expected=Counter(['/nested/test','/fresh','/external-scope.css','/external-scope.css','/policy','/late-base','/decline','/redirect','/wrong','/oversize','/attributes','/attributes.css','/menu','/menu.css','/visible.png'])
        for path, (_, allowed) in CSP_CASES.items():
            nav(win,addr,base+path)
            _, policy_text=until(lambda:content(f'Policy fixture {path}.'))
            assert ('Conditional line' not in policy_text)==allowed,(path,policy_text)
            expected[path]+=1
            if allowed:expected[path+'.css']+=1
        nav(win,addr,base+'/total-budget')
        edit,budget=until(lambda:content('Budget fallback'))
        main_pos=send(edit,0xd6,budget.index('Budget main'),0)
        side_pos=send(edit,0xd6,budget.index('Budget sidebar'),0)
        assert main_pos!=-1 and side_pos!=-1 and (side_pos&65535)-(main_pos&65535)==321,(main_pos,side_pos,budget)
        assert site.hits['/large-a.css']==1 and site.hits['/large-b.css']==1 and site.hits['/large-c.css']==1,site.hits
        nav(win,addr,base+'/archive/')
        edit,archive=until(lambda:content('Archive footer'))

        def position(marker):
            xy=send(edit,0xd6,archive.index(marker),0)
            assert xy!=-1,marker
            return xy&65535,ct.c_short(xy>>16).value

        assert 'Dismissed notice' not in archive and 'Visible notice' in archive,archive
        first=position('Source tree')
        assert position('Project details')==(first[0]+321,first[1]),first
        link=position('Read the build guide')
        assert position('BSD license')==(link[0]+321,link[1]),link
        # The reader clamps line height to the selected GDI font metrics.
        assert 32<=link[1]-first[1]<=40,(first,link)
        if 'PinkGreen' in name:
            ui.RedrawWindow(edit,None,None,0x101)
            ImageGrab.grab(window=win).save(root/'output/repository-responsive-desktop.png')
        point=(link[0]+4)|((link[1]+8)<<16)
        send(edit,0x201,1,point)
        send(edit,0x202,0,point)
        until(lambda:content('Alder build guide'))
        click(win,193,23)
        edit,archive=until(lambda:content('Archive footer'))
        assert position('Read the build guide')==link
        # Back restores the in-memory document snapshot, not a transport cache.
        assert site.hits['/archive/']==site.hits['/archive/layout.css']==1,site.hits
        for adjoining_margin in (34,44):
            nav(win,addr,base+'/archive/margins')
            edit,archive=until(lambda:content('After both lanes'))
            lead=position('Previous block')
            first=position('First linked block')
            following=position('Following block')
            assert first==(lead[0],lead[1]+55),(first,lead)
            assert following==(first[0],first[1]+40+adjoining_margin),(first,following)
            assert position('Ordinary block')==(following[0],following[1]+40)
            right=position('Right lane starts')
            left=position('Delayed left lane')
            assert right==(left[0]+321,left[1]-18),(left,right)
            second=position('Second left lane')
            assert second==(left[0],left[1]+71),(left,second)
            assert position('Second right lane')==(right[0],right[1]+40)
            assert position('After both lanes')[1]==second[1]+67
            point=(first[0]+4)|((first[1]+44)<<16)
            send(edit,0x201,1,point)
            send(edit,0x202,0,point)
            assert site.hits['/archive/guide']==1
            if adjoining_margin==44 and 'PinkGreen' in name:
                ui.RedrawWindow(edit,None,None,0x101)
                ImageGrab.grab(window=win).save(root/'output/repository-margins-desktop.png')
        expected.update({'/archive/margins':2,'/archive/margins.css':2})
        expected.update({'/total-budget':1,'/large-a.css':1,'/large-b.css':1,'/large-c.css':1,
                         '/archive/':1,'/archive/layout.css':1,'/archive/noise-a.css':1,'/archive/noise-b.css':1,'/archive/over-page-budget.css':1,'/archive/guide':1})
        assert site.hits==expected,site.hits
        assert not other.hits,other.hits
        print('PASS',name,'scoped RGB and attribute geometry, source order, normalized GETs, CSP precedence/intersection, origin/MIME/size/base fallback, large stylesheet, 2 MiB shared source budget, responsive grid under theme-variable pressure, pixel margins, revision invalidation, link and Back')

if __name__=='__main__':
    for exe in sys.argv[1:]:check(exe)
