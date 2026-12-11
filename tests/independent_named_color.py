"""Live HTML origin: compare class and inline color with unstyled source text."""
import ctypes as ct
import tempfile

from PIL import ImageGrab
from search_home_window import children, nav, send, signed_browser, ui, until

URL = 'https://www.w3.org/Style/CSS/Test/CSS1/current/test531.htm'
SENTENCE = 'This sentence should be green.'
GREEN = (0, 128, 0)


def check(theme):
    exe = f'TimeBridge-Interactive-{theme}-Win98-MMX.exe'
    with tempfile.TemporaryDirectory() as tmp, signed_browser(exe, tmp) as (win, addr):
        nav(win, addr, URL)
        def ready():
            for h, cls in children(win):
                if cls == b'edit' and h != addr and ui.IsWindowVisible(h):
                    buf = ct.create_unicode_buffer(8192)
                    ui.SendMessageW(h, 13, len(buf), ct.cast(buf, ct.c_void_p))
                    if buf.value.count(SENTENCE) >= 2 and 'TABLE Testing Section' in buf.value:
                        return h, buf.value

        edit, text = until(ready, 50)
        first = text.index(SENTENCE)
        indices = [text.index('.one {color: green;}'), first, text.index(SENTENCE, first+1)]
        assert indices[2] < text.index('TABLE Testing Section')
        regions = []
        for idx in indices:
            assert text[:idx].isascii()
            pos = send(edit, 0xd6, idx, 0)
            assert pos != -1
            x, y = (ct.c_short(v).value for v in (pos & 65535, pos >> 16))
            regions.append((x, y, x+36, y+20))
        assert regions[0][3] <= regions[1][1] and regions[1][3] <= regions[2][1]

        def painted():
            frame = ImageGrab.grab(window=edit).convert('RGB')
            counts = []
            for x, y, r, b in regions:
                assert 0 <= x < r <= frame.width and 0 <= y < b <= frame.height
                colors = dict((rgb, n) for n, rgb in frame.crop((x,y,r,b)).getcolors(720))
                if len(colors) < 2:
                    return False
                counts.append(colors.get(GREEN, 0))
            return counts if counts[0] == 0 and min(counts[1:]) >= 5 else False

        print(theme, 'green pixels (source / class / inline):', until(painted, 5), flush=True)


if __name__ == '__main__':
    for theme in ('Elegant', 'PinkGreen'):
        check(theme)
