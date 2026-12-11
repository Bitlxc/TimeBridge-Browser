"""A Win98 guest without an audio driver must keep its reading page usable."""
import argparse
import re
from pathlib import Path

from PIL import Image, ImageChops
from table_row_boundaries_autodebug import Origin, ROOT, execute


VIDEO = "/av.mp4"


class RangeOrigin(Origin):
    media = {VIDEO: (ROOT / "tests/fixtures/media-colorbars.mp4").read_bytes()}

    def send_range_body(self, data, first):
        self.wfile.write(data)

    def do_GET(self):
        data = self.media.get(self.path)
        if data is None:
            return super().do_GET()
        self.server.hits[self.path] += 1
        request = re.fullmatch(r"bytes=(\d+)-(\d+)", self.headers.get("Range", ""))
        if not request:
            self.send_error(400)
            return
        first, last = map(int, request.groups())
        last = min(last, len(data) - 1)
        if first > last:
            self.send_error(416)
            return
        self.send_response(206)
        self.send_header("Content-Type", "video/mp4")
        self.send_header("Content-Range", f"bytes {first}-{last}/{len(data)}")
        self.send_header("Content-Length", str(last - first + 1))
        self.send_header("ETag", '"video-fixture"')
        self.end_headers()
        try:
            self.send_range_body(data[first:last+1], first)
        except (BrokenPipeError, ConnectionResetError):
            # A cancellation can close the socket while the fixture is stalled.
            pass


PAGES = {
    '/reader': ('<h1>Reading document</h1>' +
                ''.join(f'<p>Reading paragraph {i:03} with a different line.</p>' for i in range(90)) +
                '<p>Keep this position</p><p><a href="/next">Continue reading</a></p>').encode('ascii'),
    '/next': b'<h1>Following document</h1>',
}

SCRIPT = '''TBDEBUG 1
OPEN {base}/reader
WAIT COMPLETE 18000
JUMP "Keep this position"
ASSERT_VISIBLE "Keep this position"
SHOT before-video
OPEN video:{base}/av.mp4
ASSERT_VISIBLE "Keep this position"
SHOT no-audio
CLICK_TEXT "Continue reading"
WAIT COMPLETE 10000
ASSERT_VISIBLE "Following document"
BACK
WAIT COMPLETE 10000
ASSERT_VISIBLE "Keep this position"
SHOT back
EXIT
'''


def assess(log, result):
    assert log.count('video-rejected no audio device; audio track present') == 1, log
    positions = [line.split('layout-probe ', 1)[1] for line in log.splitlines()
                 if 'layout-probe Keep this position' in line]
    assert len(positions) == 3 and len(set(positions)) == 1, positions
    frames = []
    for name in ('before-video', 'no-audio', 'back'):
        with Image.open(next(result.glob(f'*-{name}.bmp'))) as shot:
            frames.append(shot.convert('RGB'))
    for frame in frames[1:]:
        assert not ImageChops.difference(frames[0], frame).crop((24, 100, 1000, 718)).getbbox()
    assert ImageChops.difference(frames[0], frames[1]).crop((18, 739, 455, 768)).getbbox()
    print('PASS: metadata fetched and A/V rejected, localized status painted, reading position, link, and Back retained')


if __name__ == '__main__':
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('exe', type=Path)
    args = cli.parse_args()
    execute(args.exe, True, PAGES, SCRIPT, dict.fromkeys((*PAGES, VIDEO), 1), assess, 'video-no-audio', origin=RangeOrigin)
