"""Exercise the signed Win98 local-video developer build through its real picker."""
import ctypes as ct
from ctypes import wintypes as wt
from pathlib import Path
import sys
import tempfile
import time

from PIL import Image, ImageChops, ImageGrab

from page_packages import click, image, nav, proc_pid
from article_origin_window import signed_browser
from web_navigation import handles, send, ui, until

ROOT = Path(__file__).resolve().parents[1]
FIXTURES = ROOT / 'tests' / 'fixtures'
PLAYER = b'timebridgelocalvideo'
CLOSE = 0x10
KEYDOWN = 0x100


def check(exe):
    assert ct.windll.winmm.waveOutGetNumDevs(), 'A real waveOut endpoint is required for this regression'
    sample = FIXTURES / 'media-colorbars.mp4'
    reference = Image.frombytes('RGBA', (160, 120),
                                (FIXTURES / 'media-colorbars-bt601.bgra').read_bytes(),
                                'raw', 'BGRA').convert('RGB')
    gdi = ct.windll.gdi32
    gdi.GetPixel.argtypes = [wt.HDC, ct.c_int, ct.c_int]
    gdi.GetPixel.restype = wt.DWORD
    ui.GetDC.argtypes = [wt.HWND]
    ui.GetDC.restype = wt.HDC
    ui.ReleaseDC.argtypes = [wt.HWND, wt.HDC]
    kernel = ct.windll.kernel32
    kernel.OpenProcess.argtypes = [wt.DWORD, wt.BOOL, wt.DWORD]
    kernel.OpenProcess.restype = wt.HANDLE
    kernel.GetProcessHandleCount.argtypes = [wt.HANDLE, ct.POINTER(wt.DWORD)]
    kernel.CloseHandle.argtypes = [wt.HANDLE]
    ui.GetGuiResources.argtypes = [wt.HANDLE, wt.DWORD]
    ui.GetGuiResources.restype = wt.DWORD

    with tempfile.TemporaryDirectory() as tmp, signed_browser(exe, tmp) as (window, address):
        bad_file = Path(tmp) / 'not-a-video.mp4'
        bad_file.write_bytes(b'not a box')
        pid = proc_pid(window)
        process = kernel.OpenProcess(0x0400, False, pid)
        assert process

        def top(kind):
            return next((h for h, c in handles(None, pid) if c == kind and ui.IsWindowVisible(h)), 0)

        def open_local(path):
            ui.PostMessageA(window, 0x111, 0x7B01, 0)  # the same Open File command as Ctrl+O
            picker = until(lambda: top(b'#32770'), 5)
            fields = [h for h, cls in handles(picker, pid) if cls == b'edit' and ui.IsWindowVisible(h)]
            assert len(fields) == 1, fields
            buf = ct.create_unicode_buffer(str(path))
            ui.SendMessageW(fields[0], 0xC, 0, ct.cast(buf, ct.c_void_p))
            ui.PostMessageA(picker, 0x111, 1, 0)
            popup = until(lambda: top(PLAYER), 4)
            assert not ui.IsWindowEnabled(window)
            return popup

        def capture(hwnd):
            ui.UpdateWindow(hwnd)
            shot = ImageGrab.grab(window=hwnd).convert('RGB')
            assert shot.size == (640, 398), shot.size
            return shot

        def has_title(hwnd, status):
            text = ct.create_unicode_buffer(112)
            ui.GetWindowTextW(hwnd, text, len(text))
            return text.value == 'TimeBridge - ' + status

        def visible_pixels(h):
            frame = capture(h)
            sample_frame = frame.crop((240, 120, 400, 240))
            # Center points away from chroma boundaries; screenshot capture
            # observes the actual window's presented DIB, not decoder memory.
            points = [(x, y) for x in (20, 42, 66, 88, 109, 132) for y in (10, 50)]
            return frame if all(max(abs(a-b) for a, b in zip(sample_frame.getpixel(q),
                                                             reference.getpixel(q))) <= 3
                                for q in points) else None

        def check_cue_picture(h):
            levels = (255, 179, 109)
            observed = []
            start = time.perf_counter()
            # Sample one presented client pixel, not the player's decoder/DIB
            # buffers. Record transitions, not repeat readings of one flash.
            dc = ui.GetDC(h)
            assert dc
            recent = None
            try:
                while not has_title(h, 'Playback finished'):
                    stamp = time.perf_counter() - start
                    assert stamp < 5, observed
                    rgb = gdi.GetPixel(dc, 320, 180)
                    assert rgb != 0xffffffff
                    rgb = (rgb & 255, (rgb >> 8) & 255, (rgb >> 16) & 255)
                    hit = next((n for n in (*levels, 0) if max(abs(c-n) for c in rgb) <= 3), None)
                    assert hit is not None, rgb
                    if hit and hit != recent:
                        observed.append((hit, stamp))
                    recent = hit
                    time.sleep(.005)
            finally:
                ui.ReleaseDC(h, dc)
            assert tuple(n for n, _ in observed) == levels, observed
            assert all(.58 <= b[1] - a[1] <= .92 for a, b in zip(observed, observed[1:])), observed
            print('PASS: browser client presents all three flash levels in order, elapsed ms:',
                  [round(t * 1000) for _, t in observed])

        def resources():
            handles_count = wt.DWORD()
            assert kernel.GetProcessHandleCount(process, ct.byref(handles_count))
            return handles_count.value, ui.GetGuiResources(process, 0), ui.GetGuiResources(process, 1)

        def dismissed():
            until(lambda: not top(PLAYER) and ui.IsWindowEnabled(window), 3)
            ui.UpdateWindow(window)

        try:
            nav(window, address, 'about:folio')
            ui.UpdateWindow(window)
            first = image(window)
            send(window, KEYDOWN, 0x23, 0)  # End
            ui.UpdateWindow(window)
            original = image(window)
            assert ImageChops.difference(first, original).getbbox()

            h = open_local(sample)
            playing = until(lambda: visible_pixels(h), 5)
            playing.save(ROOT / 'output' / 'local-video-playing-dev.png')
            click(h, 518, 375)
            until(lambda: has_title(h, 'Paused'), 2)
            paused = until(lambda: visible_pixels(h), 2)
            paused.save(ROOT / 'output' / 'local-video-paused-dev.png')
            time.sleep(2.7)  # longer than the entire clip: it must not finish while paused
            assert has_title(h, 'Paused') and capture(h).tobytes() == paused.tobytes()
            click(h, 518, 375)
            until(lambda: has_title(h, 'Playing local video'), 2)
            until(lambda: has_title(h, 'Playback finished'), 5)
            assert visible_pixels(h), 'Final presented frame should be retained'
            send(h, 0x104, 0x25, 1 << 29)  # Alt+Left returns to reading instead of navigating away
            dismissed()
            assert image(window).tobytes() == original.tobytes()

            h = open_local(FIXTURES / 'media-sync-cues.mp4')
            check_cue_picture(h)
            ui.PostMessageA(h, CLOSE, 0, 0)
            dismissed()
            assert image(window).tobytes() == original.tobytes()

            h = open_local(bad_file)
            until(lambda: has_title(h, 'Unsupported or unreadable media file.'), 3)
            assert capture(h).crop((0, 0, 640, 360)).getbbox() is None
            click(h, 605, 375)
            dismissed()
            baseline = resources()
            for _ in range(20):
                h = open_local(sample)
                until(lambda: visible_pixels(h), 4)
                ui.PostMessageA(h, CLOSE, 0, 0)
                dismissed()
            time.sleep(2.0)
            after = resources()
            assert after[1] <= baseline[1] and after[2] <= baseline[2] and after[0] <= baseline[0]+2, (baseline, after)
            assert image(window).tobytes() == original.tobytes()
            h = open_local(sample)
            until(lambda: visible_pixels(h), 4)
            ui.PostMessageA(window, CLOSE, 0, 0)  # parent closes only after worker exits
            until(lambda: not ui.IsWindow(window) and not ui.IsWindow(h), 5)
            print('PASS: real picker and device; signed Win98 build on modern Windows; '
                  f'frame pixels, pause/resume/end, invalid file, reading position and 20 releases {baseline} -> {after}')
        finally:
            kernel.CloseHandle(process)


if __name__ == '__main__':
    check(sys.argv[1])
