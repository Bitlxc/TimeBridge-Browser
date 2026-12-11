"""Exercise a 16-second single-track video through the normal reader control."""
import argparse
from hashlib import sha256
from pathlib import Path
import re
import subprocess
import tempfile

from PIL import Image, ImageChops
from table_row_boundaries_autodebug import execute
from video_no_audio_autodebug import PAGES, RangeOrigin


PATH = '/sustained.mp4'
FRAMES = 400
SCRIPT = """TBDEBUG 1
ON_FAILURE_SHOT failure
OPEN {base}/reader
WAIT COMPLETE 18000
JUMP "Keep this position"
ASSERT_VISIBLE "Keep this position"
ASSERT_VISIBLE "[Video]"
SHOT before
CLICK_TEXT "[Video]"
WAIT VIDEO_PLAYING 12000
WAIT VIDEO_FINISHED 35000
SHOT_VIDEO finished
VIDEO CLOSE
WAIT VIDEO_CLOSED 5000
LOG media
ASSERT_VISIBLE "Keep this position"
SHOT returned
EXIT
"""


def generate(path):
    subprocess.run([
        'ffmpeg', '-hide_banner', '-loglevel', 'error', '-y',
        '-f', 'lavfi', '-i', 'testsrc2=size=320x240:rate=25:duration=15',
        '-f', 'lavfi', '-i', 'color=red:size=320x240:rate=25:duration=1',
        '-filter_complex_threads', '1', '-filter_complex', '[0:v][1:v]concat=n=2:v=1:a=0[out]',
        '-map', '[out]', '-c:v', 'libx264', '-profile:v', 'high', '-threads', '1',
        '-pix_fmt', 'yuv420p', '-colorspace', 'bt470bg', '-color_range', 'tv',
        '-g', '25', '-bf', '2', '-movflags', '+empty_moov+default_base_moof',
        '-frag_duration', '500000', str(path),
    ], check=True)
    image_size = 320 * 240 * 3
    with subprocess.Popen([
        'ffmpeg', '-v', 'error', '-i', str(path), '-map', '0:v:0',
        '-fps_mode', 'passthrough', '-pix_fmt', 'rgb24', '-f', 'rawvideo', '-',
    ], stdout=subprocess.PIPE) as decoder:
        count = 0
        tail = b''
        while frame := decoder.stdout.read(image_size):
            assert len(frame) == image_size, len(frame)
            tail = frame
            count += 1
        assert decoder.wait() == 0 and count == FRAMES, count
    assert min(tail[0::3]) >= 245 and max(tail[1::3]) <= 10 and max(tail[2::3]) <= 10
    payload = path.read_bytes()
    assert len(payload) > 32768, len(payload)
    return payload


def verify(log, results, payload_size):
    transport, = re.findall(r'VIDEO HTTP result=0 gets=(\d+) connects=(\d+) total=(\d+)', log)
    assert tuple(map(int, transport)) == (2, 1, payload_size), transport
    frames, = re.findall(r'VIDEO playback result=2 submitted=(\d+) shown=(\d+) dropped=(\d+)', log)
    submitted, shown, dropped = map(int, frames)
    assert submitted == FRAMES and shown + dropped == submitted, (submitted, shown, dropped)
    playing, finished = (int(ms) for ms in re.findall(
        r'^(\d+) ms step \d+ video-state VIDEO_(?:PLAYING|FINISHED)$', log, re.M))
    elapsed = finished - playing
    assert 15000 <= elapsed < 35000, elapsed
    positions = [line.split('layout-probe ', 1)[1] for line in log.splitlines()
                 if 'layout-probe Keep this position' in line]
    assert len(positions) == 2 and positions[0] == positions[1], positions
    with Image.open(next(results.glob('*-before.bmp'))) as before, \
            Image.open(next(results.glob('*-returned.bmp'))) as after:
        assert ImageChops.difference(before, after).crop((24, 100, 1000, 718)).getbbox() is None
    with Image.open(next(results.glob('*-finished.bmp'))) as shot:
        assert shot.size == (640, 398), shot.size
        image = shot.convert('RGB')
        for point in ((195, 105), (260, 130), (320, 170), (380, 210)):
            r, g, b = image.getpixel(point)
            assert r >= 245 and g <= 10 and b <= 10, (point, (r, g, b))
    print(f'PASS: EOF after {elapsed} ms, {shown}/{submitted} shown, {dropped} late; '
          'matching red tail and reading position')


def check(exe, guest):
    with tempfile.TemporaryDirectory(prefix='tb-sustained-video-') as folder:
        payload = generate(Path(folder) / 'test.mp4')
    print(f'Generated 400 frames, {len(payload)} bytes, SHA-256 {sha256(payload).hexdigest()}', flush=True)

    class SequentialOrigin(RangeOrigin):
        protocol_version = 'HTTP/1.1'

        def do_GET(self):
            if self.path != PATH:
                return super().do_GET()
            self.server.hits[self.path] += 1
            request = self.headers.get('Range')
            if request not in ('bytes=0-32767', 'bytes=0-'):
                self.send_error(416)
                return
            body = payload if request == 'bytes=0-' else payload[:32768]
            self.send_response(206)
            self.send_header('Content-Type', 'video/mp4')
            self.send_header('Content-Range', f'bytes 0-{len(body)-1}/{len(payload)}')
            self.send_header('Content-Length', str(len(body)))
            self.end_headers()
            self.send_range_body(body, 0)

    markup = f'<video controls preload="auto" src="{PATH}"></video>'.encode('ascii')
    anchor = b'<p>Keep this position</p>'
    pages = {'/reader': PAGES['/reader'].replace(anchor, anchor + markup)}
    execute(exe, guest, pages, SCRIPT, {'/reader': 1, PATH: 2},
            lambda log, results: verify(log, results, len(payload)),
            'media-sustained-desktop', origin=SequentialOrigin)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('exe', type=Path)
    parser.add_argument('--desktop', action='store_true')
    args = parser.parse_args()
    check(args.exe, not args.desktop)
