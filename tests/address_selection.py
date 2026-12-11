"""Check native address selection intervals and the pixels drawn for each theme."""
import sys
import ctypes as ct
import tempfile
from pathlib import Path
from PIL import ImageGrab
from page_packages import browser, click, until, ui, send


def check(exe):
    pink = 'PinkGreen' in exe.name
    fill = (234,207,207) if pink else (201,215,227)
    with tempfile.TemporaryDirectory() as temp, browser(exe,temp) as (win,edit):
        click(win,510,23)
        until(lambda:ui.IsWindowVisible(edit))
        value = ct.create_string_buffer(b'http://192.168.64.1:8080/specimen.tbp')
        send(edit,0xc,0,ct.addressof(value)); send(edit,0xb1,0,-1)
        def count():
            ui.UpdateWindow(edit)
            im = ImageGrab.grab(window=edit).convert('RGB')
            colors = {color:n for n,color in im.getcolors(im.width*im.height)}
            return colors.get(fill,0)
        all_pixels = count()
        assert all_pixels>200, all_pixels
        # Compare glyph coverage, independent of the background. Sample the
        # URL prefix inside the selection and away from either caret position.
        def coverage(background):
            ink = (61,57,53) if pink else (58,65,73)
            region = ImageGrab.grab(window=edit).convert('RGB').crop((8,2,110,13))
            return [round(255*(background[0]-r)/(background[0]-ink[0]))
                    for r,_,_ in region.getdata()]
        selected = coverage(fill)
        levels = {v for v in selected if 8<v<247}
        assert len(levels)>=8, f'only {len(levels)} intermediate glyph coverage levels'
        send(edit,0xb1,len(value.value),len(value.value)); ui.UpdateWindow(edit)
        plain = coverage((253,252,251) if pink else (250,251,252))
        assert max(abs(a-b) for a,b in zip(selected,plain))<=3, 'selection changed glyph shape'
        send(edit,0xb1,0,-1)
        print(f'{len(levels)} intermediate coverage levels in selected URL prefix')
        if len(sys.argv)>2:
            ui.UpdateWindow(win)
            ImageGrab.grab(window=win).crop((306,0,950,47)).save(sys.argv[2])
        send(edit,0xb1,7,19)
        assert 0<count()<all_pixels
        send(edit,0xb1,4,4)
        assert count()==0
        send(edit,0x201,1,10|(8<<16)); send(edit,0x200,1,70|(8<<16)); send(edit,0x202,0,70|(8<<16))
        assert 0<count()<all_pixels
        send(edit,0xb1,7,7)
        ui.keybd_event(0x10,0,0,0)
        try: send(edit,0x100,0x27,0)
        finally: ui.keybd_event(0x10,0,2,0)
        assert count()>0
        send(edit,0x102,ord('X'),0)
        buf=ct.create_string_buffer(256); send(edit,0xd,256,ct.addressof(buf))
        assert b'X' in buf.value and count()==0
    print('PASS address selection pixels: all, partial, collapsed, drag, Shift+Right, replace')

if __name__=='__main__': check(Path(sys.argv[1]).resolve())

