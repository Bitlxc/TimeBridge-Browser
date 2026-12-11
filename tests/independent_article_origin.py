"""Frozen-build first visit: static reading, native scroll, navigation and Back."""
import ctypes as ct
import hashlib
import sys
import tempfile
from search_home_window import signed_browser, children, ui, nav, send, until, root, click

URL = 'https://www.w3.org/Provider/Style/URI'
HASH = {'PinkGreen':'91fc0d711ffc761d21ff5904093b5fcedd03e618ad8b5d0cafcbb34fb7e03449',
        'Elegant':'d49b44d87786f08b4516b8406dcb5bb36d8a109ccda639734044e102cc9abcf9'}

def check(theme):
    name = f'TimeBridge-Interactive-{theme}-Win98-MMX.exe'
    assert hashlib.sha256((root/'build'/name).read_bytes()).hexdigest() == HASH[theme]
    with tempfile.TemporaryDirectory() as tmp, signed_browser(name,tmp) as (win,addr):
        def reader():
            for h,cls in children(win):
                if h!=addr and cls==b'edit' and ui.IsWindowVisible(h):
                    b=ct.create_unicode_buffer(32000)
                    ui.SendMessageW(h,13,len(b),ct.cast(b,ct.c_void_p))
                    if b.value and not b.value.startswith('Connecting'):return h,b.value
        nav(win,addr,URL)
        edit,text=until(reader,90)
        print(theme,'first body:',repr(text[:160]),'characters:',len(text),flush=True)
        assert 'cool uris' in text.lower() and len(text)>2000
        send(edit,0xb6,0,6); top=send(edit,0xce,0,0); assert top>0
        # Navigate away to a known internal page so Back does not depend on a second origin.
        nav(win,addr,'about:reading');until(lambda:not reader(),15)
        click(win,193,23)
        def restored():
            result=reader()
            return result and result[1]==text and send(result[0],0xce,0,0)==top
        until(restored,90);print(theme,'PASS body and history; restored line',top,flush=True)
        edit,text=reader()
        idx=text.index('Structure of your work')
        # EDITA on DBCS uses byte offsets; EDITW uses UTF-16 units.
        prefix=text[:idx]
        idx=len(prefix.encode('utf-16-le'))//2 if ui.IsWindowUnicode(edit) else len(prefix.encode('mbcs'))
        line=send(edit,0xc9,idx,0);send(edit,0xb6,0,line-top-2)
        top=send(edit,0xce,0,0);pt=send(edit,0xd6,idx+1,0)
        x=ct.c_short(pt&65535).value;y=ct.c_short(pt>>16).value
        assert x>=0 and 0<=y<500,(x,y)
        target=(x+1)|((y+4)<<16)
        send(edit,0x201,1,target);send(edit,0x202,0,target)
        until(lambda:(r:=reader()) and 'Keep this structure.' in r[1],90)
        click(win,193,23);until(restored,90)
        print(theme,'PASS in-text link, destination body, Back to line',top,flush=True)

if __name__=='__main__':
    for theme in sys.argv[1:]:check(theme)
