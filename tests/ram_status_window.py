"""Compare the signed client's RAM track to the host load, without allocating pressure."""
import ctypes as ct
import tempfile
from PIL import ImageGrab
from search_home_window import signed_browser, nav, until, ui


class Memory(ct.Structure):
    _fields_ = [('length', ct.c_uint32), ('load', ct.c_uint32), ('sizes', ct.c_size_t * 6)]


def check(theme, fill, track):
    with tempfile.TemporaryDirectory() as tmp, signed_browser(f'TimeBridge-Interactive-{theme}-Win98-MMX.exe', tmp) as (win, addr):
        # Keep the status strip on screen even on a 720p development desktop.
        y=min(0,ui.GetSystemMetrics(1)-800)
        assert ui.SetWindowPos(win,0,0,y,0,0,0x15)
        def matches():
            m = Memory(); m.length = ct.sizeof(m)
            ct.windll.kernel32.GlobalMemoryStatus(ct.byref(m))
            img = ImageGrab.grab(window=win).convert('RGB')
            row = [img.getpixel((x,751)) for x in range(706,754)]
            ink = (231,76,60) if m.load > 80 else fill
            n = row.count(ink)
            if row == [ink]*n + [track]*(48-n) and abs(n-(48*m.load+50)//100)<=1:
                return m.load,n
        print(theme,'reading:',until(matches))
        nav(win,addr,'about:blank')
        print(theme,'blank:',until(matches))


if __name__=='__main__':
    check('Elegant',(144,168,164),(221,225,230))
    check('PinkGreen',(122,155,119),(232,229,227))
