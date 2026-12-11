"""Signed network-video browser regression, against a controlled Range origin."""
import ctypes as ct
from pathlib import Path
import sys
import tempfile
import time

from PIL import Image, ImageGrab
from article_origin_window import signed_browser
from media_http_transport import origin
from page_packages import click, image, nav, proc_pid
from web_navigation import handles, send, ui, until

ROOT = Path(__file__).resolve().parents[1]
FIXTURE = ROOT / 'tests/fixtures/media-colorbars-bt601.bgra'
PLAYER = b'timebridgelocalvideo'


def check(exe):
    assert ct.windll.winmm.waveOutGetNumDevs(), 'Real host waveOut is required'
    reference = Image.frombytes('RGBA', (160, 120), FIXTURE.read_bytes(), 'raw', 'BGRA').convert('RGB')
    silent = (ROOT / 'tests/fixtures/media-video-only.mp4').read_bytes()
    with origin('127.0.0.1', 0, media_bodies={'silent': silent}) as srv, tempfile.TemporaryDirectory() as tmp, \
            signed_browser(exe, tmp) as (win, address):
        base = f'http://127.0.0.1:{srv.server_port}/'
        pid = proc_pid(win)

        def popup():
            return next((h for h, c in handles(None, pid) if c == PLAYER and ui.IsWindowVisible(h)), 0)

        def open_video(route):
            nav(win, address, 'video:' + base + route)
            h = until(popup, 5)
            assert not ui.IsWindowEnabled(win), 'Popup must own the UI during its network lease'
            return h

        def title(h, label):
            text = ct.create_unicode_buffer(120)
            ui.GetWindowTextW(h, text, len(text))
            return text.value == 'TimeBridge - ' + label

        def frame(h):
            ui.UpdateWindow(h)
            shot = ImageGrab.grab(window=h).convert('RGB')
            assert shot.size == (640, 398), shot.size
            sample = shot.crop((240, 120, 400, 240))
            points = ((x, y) for x in (20, 42, 66, 88, 109, 132) for y in (10, 50))
            return shot if all(max(abs(a-b) for a, b in zip(sample.getpixel(q), reference.getpixel(q))) <= 3
                               for q in points) else None

        def close(h):
            send(h, 0x100, 27, 0)  # Escape exercises async teardown
            until(lambda: not popup() and ui.IsWindowEnabled(win), 1.8)
            ui.UpdateWindow(win)

        def read_page():
            for h, cls in handles(win, pid):
                if cls != b'edit' or h == address:
                    continue
                text = ct.create_string_buffer(512)
                send(h, 0xD, len(text), ct.addressof(text))
                if b'Reading after network video' in text.value:
                    return True
            return False

        nav(win, address, 'about:folio')
        send(win, 0x100, 0x23, 0)  # move to the end of the internal page
        ui.UpdateWindow(win)
        original = image(win)
        h = open_video('av')
        shot = until(lambda: frame(h), 6)
        shot.save(ROOT / 'output/network-video-playing-dev.png')
        click(h, 518, 375)
        until(lambda: title(h, 'Paused'), 2)
        paused = frame(h)
        time.sleep(.25)
        assert paused and frame(h).tobytes() == paused.tobytes()
        click(h, 518, 375)
        until(lambda: title(h, 'Playback finished'), 6)
        assert frame(h), 'Finished player must retain the last presented frame'
        close(h)
        assert image(win).tobytes() == original.tobytes(), 'Did not restore the exact reading position'

        h = open_video('silent')
        until(lambda: frame(h), 6).save(ROOT / 'output/network-video-only-dev.png')
        click(h, 518, 375)
        until(lambda: title(h, 'Paused'), 2)
        time.sleep(.25)
        assert frame(h)
        click(h, 518, 375)
        until(lambda: title(h, 'Playback finished'), 6)
        assert frame(h)
        close(h)
        assert image(win).tobytes() == original.tobytes()

        h = open_video('abort')
        assert srv.stalled.wait(6), 'Never reached the paused range response'
        start = time.monotonic()
        close(h)
        print(f'Stalled network close restored the browser in {time.monotonic()-start:.3f} s')
        assert image(win).tobytes() == original.tobytes()
        nav(win, address, base + 'page')
        until(read_page, 6)

        nav(win, address, base + 'busy')
        assert srv.busy.wait(4), 'The page did not acquire the network worker'
        nav(win, address, 'video:' + base + 'denied')
        assert not popup(), 'Video must not share mutable transport state with the active page worker'
        until(read_page, 6)
        with srv.trace_lock:
            assert {name: len(requests) for name, requests in srv.trace.items()} == {'av': 4, 'silent': 1, 'abort': 3}
        print('PASS: network pixels, pause, completion, stall cancellation, page ownership and navigation')


if __name__ == '__main__':
    check(sys.argv[1] if len(sys.argv) > 1 else 'TimeBridge-Interactive-PinkGreen-Win98-MMX-NetworkVideoDev.exe')
