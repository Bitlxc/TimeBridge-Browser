"""Optional public-origin smoke: actual signed Win98 binary, no replay/proxy/converter."""
import ctypes as ct
from pathlib import Path
import os, sys, subprocess, tempfile
from contextlib import contextmanager
from page_packages import handles, nav, proc_pid, send, until, ui
root=Path(__file__).resolve().parents[1]
@contextmanager
def signed_browser(name,temp,converter=""):
    assert not (root/'build/timebridge.ini').exists(), 'Remove converter configuration for this local-mode test'
    before=set()
    from ctypes import wintypes as wt
    @ct.WINFUNCTYPE(wt.BOOL,wt.HWND,wt.LPARAM)
    def enum(h,_):
        c=ct.create_string_buffer(80);ui.GetClassNameA(h,c,80)
        if c.value.lower()==b'timebridgeminimal98': before.add(h)
        return True
    ui.EnumWindows(enum,0)
    run=subprocess.Popen(['pwsh','-NoProfile','-File',str(root/'win32/run.ps1'),'-Name',name,'-WorkingDirectory',temp],env={**os.environ,'TIMEBRIDGE_RENDER_URL':converter,'TMP':temp,'TEMP':temp})
    win=0
    try:
        def find():
            h=0
            while True:
                h=ui.FindWindowExA(0,h,b'TimeBridgeMinimal98',None)
                if not h or h not in before:return h
        win=until(find);edit=until(lambda:next((h for h,c in handles(win,proc_pid(win)) if c==b'edit'),0));yield win,edit
    finally:
        if win:ui.PostMessageA(win,0x10,0,0)
        run.wait(timeout=90)

def main():
    ok=True
    cases=[('https://developer.mozilla.org/zh-CN/docs/Web/API/WebSocket',b'binaryType'),('https://developer.mozilla.org/zh-CN/docs/Web/API/EventSource',b'readyState'),('https://zh.wikipedia.org/wiki/Windows_98',b'Intel 80486')]
    if len(sys.argv)>2:
        cases=[case for case in cases if sys.argv[2] in case[0]]
        if not cases: raise SystemExit('No matching origin test')
    with tempfile.TemporaryDirectory() as t,signed_browser(sys.argv[1],t) as (win,addr):
        for url,token in cases:
            nav(win,addr,url)
            last=b''
            def body():
                nonlocal last
                for h,c in handles(win,proc_pid(win)):
                    if h!=addr and c==b'edit' and ui.IsWindowVisible(h):
                        b=ct.create_string_buffer(60001);send(h,13,len(b),ct.addressof(b));last=b.value
                        if token in last and url.rsplit('/',1)[-1].replace('_',' ').encode() in last:return last
            try: text=until(body,70)
            except AssertionError:text=last or b'timeout'
            passed=token in text and url.rsplit('/',1)[-1].replace('_',' ').encode() in text
            print('PASS' if passed else 'NOT VERIFIED',url,'bytes',len(text),'', '' if passed else repr(text[:120]),flush=True);ok &=passed
    sys.exit(not ok)
if __name__=='__main__':main()

