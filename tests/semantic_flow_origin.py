"""Optional independent origin probe selected after the Nov 29 flow build was frozen."""
from search_home_window import signed_browser,children,ui,nav,send,until,root
import ctypes as ct, tempfile,sys
from PIL import ImageGrab
url='https://www.w3.org/History/19921103-hypertext/hypertext/WWW/TheProject.html'
with tempfile.TemporaryDirectory() as t,signed_browser(sys.argv[1],t) as (win,addr):
    nav(win,addr,url)
    def contents():
        for h,c in children(win):
            if h!=addr and c==b'edit' and ui.IsWindowVisible(h):
                b=ct.create_string_buffer(28000);send(h,13,len(b),ct.addressof(b));return h,b.value
        return 0,b''
    def ready():
        h,b=contents();return (h,b) if b and not b.startswith(b'Connecting') else None
    r,b=until(ready,65);print('Body prefix:',repr(b[:140]),'definitions indented:',b'    ' in b);assert b.startswith(b'World Wide Web\r\n') and b'    ' in b and b'hypermedia information retrieval' in b,b[:140]
    pos=send(r,0xd6,b.index(b'hypermedia')+2,0);m=((pos&65535)+2)|(((pos>>16)+5)<<16);ImageGrab.grab(window=win).save(root/'output/semantic-flow-w3-desktop.png');send(r,0x201,1,m);send(r,0x202,0,m)
    until(lambda:b'not constrained to be linear' in contents()[1].lower(),60)
    print('PASS official W3 archive, independent client: heading, inline text, definitions and following hypermedia link')
