"""Direct origin metric, not a claim to render every border on this page."""
import ctypes as ct
import sys
import tempfile
from search_home_window import signed_browser, children, ui, nav, send, until

URL = 'https://www.w3.org/Style/CSS/Test/CSS1/current/test5521.htm'

def check(theme):
    name = f'TimeBridge-Interactive-{theme}-Win98-MMX.exe'
    with tempfile.TemporaryDirectory() as tmp, signed_browser(name,tmp) as (win,addr):
        nav(win,addr,URL)
        def ready():
            for h,cls in children(win):
                if h!=addr and cls==b'edit' and ui.IsWindowVisible(h):
                    b=ct.create_unicode_buffer(32000)
                    ui.SendMessageW(h,13,len(b),ct.cast(b,ct.c_void_p))
                    if 'Note that all table cells' in b.value:return h,b.value
        edit,text=until(ready,60)
        def x(marker):
            prefix=text[:text.index(marker)]
            index=len(prefix.encode('utf-16-le'))//2 if ui.IsWindowUnicode(edit) else len(prefix.encode('mbcs'))
            pos=send(edit,0xd6,index,0);assert pos!=-1
            return ct.c_short(pos&65535).value
        measured=[x(s) for s in ('The style declarations','P {margin-left:', 'Note that all table cells')]
        print(theme,'paragraph, pre, paragraph x:',measured,flush=True)
        assert measured[0]-measured[1]==measured[2]-measured[1]==20,measured

if __name__=='__main__':
    for theme in sys.argv[1:]:check(theme)
