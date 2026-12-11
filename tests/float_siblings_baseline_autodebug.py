"""Expose adjacent floated block behavior without any site-specific styling."""
import argparse
from pathlib import Path
import re
from table_row_boundaries_autodebug import execute
from figure_intrinsic_autodebug import COLOR
from io import BytesIO
from PIL import Image, ImageChops

STYLE = '''<style>
body {font-size:16px} main {width:760px} p {margin:0}
.logo {float:left;width:160px;margin-right:16px}
.copy {float:left;width:360px;margin-left:16px}
.logo img {width:96px;height:64px}
</style>'''
def html(body): return ('<!doctype html><meta charset=utf-8>'+STYLE+'<main>'+body+'</main>').encode('ascii')
def pages():
    buf=BytesIO(); Image.new('RGB',(96,64),COLOR).save(buf,'PNG')
    return {'/siblings':html('<div class="logo"><p>Logo column marker</p><img src="/logo.png" alt="Brand logo"></div>'
        '<div class="copy"><h2>Peer heading marker</h2><p><a href="/target">Peer link marker</a> and enough prose to occupy the right lane.</p></div>'
        '<p>Following full-width marker after both floated siblings.</p><p>Tail marker after the pair.</p>'),
        '/logo.png':(buf.getvalue(),'image/png'),'/target':html('<h1>Sibling destination</h1>')}
SCRIPT='''TBDEBUG 1
ON_FAILURE_SHOT failure
OPEN {base}/siblings
WAIT COMPLETE 15000
ASSERT_VISIBLE "Peer heading marker"
ASSERT_VISIBLE "Peer link marker"
ASSERT_VISIBLE "Following full-width marker"
LOG sibling-pair
SHOT before
CLICK_TEXT "Peer link marker"
WAIT TEXT 10000 "Sibling destination"
BACK
WAIT COMPLETE 12000
ASSERT_VISIBLE "Peer link marker"
SHOT returned
EXIT
'''
def assess(log,result):
    def point(label):
        m=re.search(re.escape(label)+r' rows=\d+ .*? x=(\d+) y=(\d+) visible=1',log)
        assert m,label
        return tuple(map(int,m.groups()))
    head,link,after=map(point,['Peer heading marker','Peer link marker','Following full-width marker'])
    print(f'baseline geometry peer={head}, link={link}, after={after}')
    assert head[0]<182 and head[1]>88, 'fixture no longer reproduces the known stacked-float baseline'
    before=Image.open(next(result.glob('*-before.bmp'))).convert('RGB')
    returned=Image.open(next(result.glob('*-returned.bmp'))).convert('RGB')
    assert sum(1 for px in before.getdata() if px==(31,145,101))==96*64
    assert not ImageChops.difference(before.crop((24,100,998,696)),returned.crop((24,100,998,696))).getbbox()
    print('REPRODUCED: adjacent-float layout fails; image pixels, link navigation and Back pixels are verified')
if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('exe',type=Path);p.add_argument('--guest',action='store_true');a=p.parse_args()
    execute(a.exe,a.guest,pages(),SCRIPT,{'/siblings':1,'/logo.png':1,'/target':1},assess,'float-siblings')




