"""Win98 browser playback of a single AVC track across a slow HTTP Range."""
import argparse
from hashlib import sha256
from pathlib import Path
import re
import struct
import subprocess
import tempfile
import time

from PIL import Image, ImageChops
from table_row_boundaries_autodebug import ROOT, execute
from video_no_audio_autodebug import PAGES, RangeOrigin
from tls_fixture import certs


def fixture():
    data = (ROOT / 'tests/fixtures/media-buffer-colors.mp4').read_bytes()
    starts = []
    offset = 0
    while offset < len(data):
        size, kind = struct.unpack_from('>I4s', data, offset)
        assert 8 <= size <= len(data) - offset
        if kind == b'moof':
            starts.append(offset)
        offset += size
    assert len(starts) == 5
    # Each traf uses default-base-is-moof. Preserve its relative offsets and
    # put the blue fragments past the first 32 KiB HTTP cache window.
    gap = 40 * 1024
    split = starts[3]
    return data[:split] + struct.pack('>I4s', gap, b'free') + bytes(gap-8) + data[split:]


class BufferOrigin(RangeOrigin):
    media = dict.fromkeys(('/slow.mp4', '/cancel.mp4', '/recover.mp4'), fixture())

    def send_range_body(self, data, first):
        if first:
            assert first >= 32768 and self.headers['If-Match'] == '"video-fixture"'
            if self.path != '/recover.mp4' or self.server.hits[self.path] == 2:
                time.sleep(2.55)
                if self.path == '/recover.mp4':
                    # Close with an incomplete range after playback has entered buffering.
                    self.wfile.write(data[:len(data)//2])
                    self.close_connection = True
                    return
        super().send_range_body(data, first)


SCRIPT = '''TBDEBUG 1
ON_FAILURE_SHOT failure
OPEN {base}/reader
WAIT COMPLETE 18000
JUMP "Keep this position"
ASSERT_VISIBLE "Keep this position"
SHOT before
OPEN video:{base}/slow.mp4
WAIT VIDEO_PLAYING 10000
VIDEO PAUSE
WAIT VIDEO_PAUSED 5000
SHOT_VIDEO paused
VIDEO RESUME
WAIT VIDEO_PLAYING 5000
WAIT VIDEO_BUFFERING 7000
SHOT_VIDEO buffering
WAIT VIDEO_PLAYING 7000
WAIT VIDEO_FINISHED 7000
SHOT_VIDEO finished
VIDEO CLOSE
WAIT VIDEO_CLOSED 5000
ASSERT_VISIBLE "Keep this position"
SHOT returned
OPEN video:{base}/cancel.mp4
WAIT VIDEO_BUFFERING 10000
VIDEO CLOSE
WAIT VIDEO_CLOSED 5000
ASSERT_VISIBLE "Keep this position"
CLICK_TEXT "Continue reading"
WAIT COMPLETE 10000
ASSERT_VISIBLE "Following document"
BACK
WAIT COMPLETE 10000
ASSERT_VISIBLE "Keep this position"
SHOT back
EXIT
'''


def assess(log, result, artifact):
    states = [(int(ms), name) for ms, name in re.findall(r'^(\d+) ms step \d+ video-state (\w+)$', log, re.M)]
    assert [name for _, name in states] == [
        'VIDEO_PLAYING', 'VIDEO_PAUSED', 'VIDEO_PLAYING', 'VIDEO_BUFFERING',
        'VIDEO_PLAYING', 'VIDEO_FINISHED', 'VIDEO_CLOSED', 'VIDEO_BUFFERING', 'VIDEO_CLOSED'
    ], states
    assert states[8][0] - states[7][0] < 1300, states
    positions = [line.split('layout-probe ', 1)[1] for line in log.splitlines()
                 if 'layout-probe Keep this position' in line]
    assert len(positions) == 4 and len(set(positions)) == 1, positions

    def screenshot(name):
        with Image.open(next(result.glob(f'*-{name}.bmp'))) as shot:
            return shot.convert('RGB')

    before = screenshot('before')
    for name in ('returned', 'back'):
        diff = ImageChops.difference(before, screenshot(name))
        assert not diff.crop((24, 100, 1000, 718)).getbbox(), name
    for name, channel in (('paused', 0), ('buffering', 0), ('finished', 2)):
        shot = screenshot(name)
        assert shot.size == (640, 398), shot.size
        for point in ((260, 140), (320, 180), (380, 220)):
            color = shot.getpixel(point)
            assert color[channel] >= 245 and sum(color) - color[channel] <= 10, (name, color)
        shot.save(ROOT / 'output' / f'network-video-{artifact}-{name}.png')
    print(f'PASS: pause, red frame held during underrun, resumed to blue EOF, '
          f'cancellation in {states[8][0]-states[7][0]} ms and original reading position restored')


# Navigation should only publish a video fallback and its optional control.
# Even explicit preload and autoplay hints must leave the media unfetched.
def check_html_baseline(exe, guest):
    markup = b'<video controls autoplay preload="auto" src="/slow.mp4"><p>Video fallback description</p></video>'
    pages = {**PAGES, '/reader': PAGES['/reader'].replace(b'<p>Keep this position</p>',
                                                          b'<p>Keep this position</p>'+markup)}
    commands = '''TBDEBUG 1
ON_FAILURE_SHOT failure
OPEN {base}/reader
WAIT COMPLETE 18000
JUMP "Keep this position"
ASSERT_VISIBLE "Video fallback description"
SHOT before
CLICK_TEXT "Continue reading"
WAIT COMPLETE 10000
ASSERT_VISIBLE "Following document"
BACK
WAIT COMPLETE 10000
ASSERT_VISIBLE "Video fallback description"
SHOT returned
EXIT
'''

    def verify(log, result):
        with Image.open(next(result.glob('*-before.bmp'))) as before, \
                Image.open(next(result.glob('*-returned.bmp'))) as after:
            diff = ImageChops.difference(before.convert('RGB'), after.convert('RGB'))
            assert not diff.crop((24, 100, 1000, 718)).getbbox()
        print('BASELINE: video fallback is visible, no media GET, and exact Back pixels')

    execute(exe, guest, pages, commands, dict.fromkeys(pages, 1), verify,
            'video-html-baseline', origin=BufferOrigin)



class HtmlVideoOrigin(BufferOrigin):
    def end_headers(self):
        policy = {
            '/reader': "default-src 'none'; media-src 'self'",
            '/next': "default-src 'none'",
            '/downgrade': 'media-src http://127.0.0.1:9',
        }.get(self.path)
        if policy:
            self.send_header('Content-Security-Policy', policy)
        super().end_headers()


def check_html(exe, guest, tls=None):
    markup = (b'<template><video controls src="/template.mp4">Template clip</video></template>'
              b'<div style="display:none"><video controls src="/hidden.mp4">Hidden clip</video></div>'
              b'<video aria-controls="example" src="/no-controls.mp4"></video>'
              b'<video controls autoplay src="./slow.mp4" preload="none">'
              b'<p>Video fallback description</p></video>'
              b'<p><a href="video:/forged.mp4">Forged video scheme</a></p>')
    pages = {
        '/reader': PAGES['/reader'].replace(b'<p>Keep this position</p>',
                                           b'<p>Keep this position</p>'+markup),
        '/next': PAGES['/next'] + b'<video controls src="/blocked.mp4">Blocked clip</video>',
        '/base': b'<base href="/unused/"><h1>Reader with base URL</h1>'
                 b'<video controls src="base.mp4">Base clip</video>',
        '/meta': b'<meta http-equiv="Content-Security-Policy" content="media-src &apos;none&apos;">'
                 b'<h1>Reader with meta policy</h1><video controls src="/meta.mp4">Meta clip</video>',
    }
    commands = '''TBDEBUG 1
ON_FAILURE_SHOT failure
OPEN {base}/base
WAIT COMPLETE 18000
CLICK_TEXT "[Video]"
ASSERT_VISIBLE "Base clip"
OPEN {base}/meta
WAIT COMPLETE 18000
CLICK_TEXT "[Video]"
ASSERT_VISIBLE "Meta clip"
OPEN {base}/reader
WAIT COMPLETE 18000
ASSERT_ABSENT "Template clip"
ASSERT_ABSENT "Hidden clip"
JUMP "Keep this position"
ASSERT_VISIBLE "Keep this position"
ASSERT_VISIBLE "Video fallback description"
CLICK_TEXT "Forged video scheme"
ASSERT_VISIBLE "Keep this position"
SHOT before
CLICK_TEXT "Continue reading"
WAIT COMPLETE 10000
ASSERT_VISIBLE "Following document"
CLICK_TEXT "[Video]"
ASSERT_VISIBLE "Blocked clip"
BACK
WAIT COMPLETE 10000
ASSERT_VISIBLE "Keep this position"
SHOT back
CLICK_TEXT "[Video]"
WAIT VIDEO_PLAYING 10000
WAIT VIDEO_BUFFERING 7000
WAIT VIDEO_FINISHED 9000
SHOT_VIDEO finished
VIDEO CLOSE
WAIT VIDEO_CLOSED 5000
ASSERT_VISIBLE "Keep this position"
SHOT returned
EXIT
'''

    if tls:
        pages['/downgrade'] = (b'<h1>Secure reader</h1>'
                               b'<video controls src="http://127.0.0.1:9/clip.mp4">Downgrade clip</video>')
        commands = commands.replace('OPEN {base}/base', '''OPEN {base}/downgrade
WAIT COMPLETE 18000
CLICK_TEXT "[Video]"
ASSERT_VISIBLE "Downgrade clip"
OPEN {base}/base''')
    platform = 'win98' if guest else 'desktop'
    protocol = 'https' if tls else 'http'

    def verify(log, result):
        for name in ('back', 'returned'):
            with Image.open(next(result.glob('*-before.bmp'))) as before, \
                    Image.open(next(result.glob(f'*-{name}.bmp'))) as after:
                diff = ImageChops.difference(before.convert('RGB'), after.convert('RGB'))
                assert not diff.crop((24, 100, 1000, 718)).getbbox(), name
        positions = re.findall(r'layout-probe (Keep this position [^\r\n]+)', log)
        assert len(positions) == 4 and len(set(positions)) == 1, positions
        with Image.open(next(result.glob('*-finished.bmp'))) as shot:
            image = shot.convert('RGB')
            r, g, b = image.getpixel((320, 180))
            assert b >= 245 and r + g <= 10, (r, g, b)
            image.save(ROOT / 'output' / f'network-video-html-{platform}-{protocol}.png')
        with Image.open(next(result.glob('*-before.bmp'))) as shot:
            shot.save(ROOT / 'output' / f'network-video-html-reader-{platform}-{protocol}.png')
        print('PASS: authorized reader click after Back opens native video; '
              'CSP, base and meta restrictions preserve fallback and exact return pixels')

    execute(exe, guest, pages, commands, {**dict.fromkeys(pages, 1), '/slow.mp4': 2}, verify,
            'video-html', origin=HtmlVideoOrigin, tls=tls)


class SourceListOrigin(HtmlVideoOrigin):
    clip = (ROOT / 'tests/fixtures/media-buffer-colors.mp4').read_bytes()
    media = {'/selected.mp4': clip, '/direct.mp4': clip}

    def send_range_body(self, data, first):
        RangeOrigin.send_range_body(self, data, first)


def check_html_sources(exe, guest):
    sources = (
        b'<video controls autoplay preload="auto">'
        b'<!-- choose from direct sources -->'
        b'<source src="/skip.webm" type="video/webm">'
        b'<source src="/skip-hevc.mp4" type="video/mp4; codecs=&quot;hvc1.1.6.L93.B0&quot;">'
        b'<source src="/skip-wide.mp4" media="(min-width: 2000px)" type="video/mp4">'
        b'<source src="#fragment" type="video/mp4">'
        b'<source src="http://127.0.0.1:9/denied.mp4" type="video/mp4">'
        b'<source src="./selected.mp4" type="VIDEO/MP4; codecs=&quot;mp4a.40.2, avc1.42E01E&quot;">'
        b'<source src="/later.mp4" type="video/mp4">'
        b'<p>Source list fallback</p></video>')
    pages = {
        **PAGES,
        '/reader': PAGES['/reader'].replace(b'<p>Keep this position</p>', b'<p>Keep this position</p>' + sources),
        '/direct': b'<h1>Direct source wins</h1><video controls src="/direct.mp4">'
                   b'<source src="/must-not-play.mp4" type="video/mp4">Direct fallback</video>',
        '/unsupported': b'<h1>Fallback cases</h1>'
                        b'<video controls src=""><source src="/empty.mp4">Empty src</video>'
                        b'<video controls><p><source src="/nested.mp4">Nested source</p></video>'
                        b'<video><source src="/bare.mp4">No controls</video>'
                        b'<template><video controls><source src="/inert.mp4"></video></template>'
                        b'<div hidden><video controls><source src="/hidden.mp4"></video></div>'
                        b'<video controls>' + b'<source src="/skip.n" type="video/webm">' * 8 +
                        b'<source src="/overflow.mp4">Past source limit</video>',
    }
    commands = """TBDEBUG 1
ON_FAILURE_SHOT failure
OPEN {base}/unsupported
WAIT COMPLETE 18000
ASSERT_VISIBLE "Empty src"
ASSERT_VISIBLE "Nested source"
ASSERT_VISIBLE "No controls"
ASSERT_VISIBLE "Past source limit"
ASSERT_ABSENT "[Video]"
OPEN {base}/reader
WAIT COMPLETE 18000
JUMP "Keep this position"
ASSERT_VISIBLE "Keep this position"
ASSERT_VISIBLE "Source list fallback"
SHOT before
CLICK_TEXT "Continue reading"
WAIT COMPLETE 10000
ASSERT_VISIBLE "Following document"
BACK
WAIT COMPLETE 10000
ASSERT_VISIBLE "Keep this position"
CLICK_TEXT "[Video]"
WAIT VIDEO_FINISHED 12000
SHOT_VIDEO list-finished
VIDEO CLOSE
WAIT VIDEO_CLOSED 5000
ASSERT_VISIBLE "Keep this position"
SHOT returned
OPEN {base}/direct
WAIT COMPLETE 10000
ASSERT_VISIBLE "Direct fallback"
CLICK_TEXT "[Video]"
WAIT VIDEO_FINISHED 12000
SHOT_VIDEO direct-finished
VIDEO CLOSE
WAIT VIDEO_CLOSED 5000
EXIT
"""
    platform = 'win98' if guest else 'desktop'

    def verify(log, result):
        with Image.open(next(result.glob('*-before.bmp'))) as before, \
                Image.open(next(result.glob('*-returned.bmp'))) as after:
            assert not ImageChops.difference(before, after).crop((24, 100, 1000, 718)).getbbox()
        positions = re.findall(r'layout-probe (Keep this position [^\r\n]+)', log)
        assert len(positions) == 3 and len(set(positions)) == 1, positions
        for name in ('list-finished', 'direct-finished'):
            with Image.open(next(result.glob(f'*-{name}.bmp'))) as shot:
                image = shot.convert('RGB')
                red, green, blue = image.getpixel((320, 180))
                assert blue >= 245 and red + green <= 10, (name, red, green, blue)
                if name == 'list-finished':
                    image.save(ROOT / 'output' / f'network-video-source-list-{platform}.png')
        print('PASS: direct child source order, codec and media hints, policy skip, no prefetch, '
              'src precedence, blue EOF and exact reader return')

    execute(exe, guest, pages, commands, {**dict.fromkeys(pages, 1), '/selected.mp4': 1, '/direct.mp4': 1},
            verify, 'video-html-sources', origin=SourceListOrigin)


def check_public(exe, guest, longer=False, replay=None, sequential=None):
    payload = replay.read_bytes() if replay else b''
    replay_30 = False
    if replay:
        digest = sha256(payload).hexdigest()
        replay_30 = digest == '320f3a4a6eeeaae06fca16fa13f2caee77f3c90c3e40423370d2dc4174e8e7cb'
        assert replay_30 or digest == '3870bbf58da900f6f127434e49f8cd11ea131ac2705206dceb27f2fa8d5575c5'
    if sequential == 30 or replay_30:
        source = 'https://wpt.live/media-source/mp4/test-v-256k-320x240-30fps-10kfr.mp4'
        size, requests, submitted, channel, color = 55293, 2, 60, None, 'pattern'
    elif sequential == 24:
        source = 'https://wpt.live/media-source/mp4/test-v-128k-320x240-24fps-8kfr.mp4'
        size, requests, submitted, channel, color = 38738, 2, 48, 0, 'red'
    elif longer:
        source = ('https://raw.githubusercontent.com/web-platform-tests/wpt/master/media-source/mp4/'
                  'test-v-128k-320x240-24fps-8kfr.mp4')
        size, requests, submitted, channel, color = 38738, 2, 48, 0, 'red'
    else:
        source = 'https://wpt.live/media-source/mp4/test-v-1s-blue.mp4'
        size, requests, submitted, channel, color = 2796, 1, 30, 2, 'blue'
    commands = '''TBDEBUG 1
ON_FAILURE_SHOT failure
OPEN {base}/reader
WAIT COMPLETE 18000
JUMP "Keep this position"
ASSERT_VISIBLE "Keep this position"
SHOT before
OPEN video:@SOURCE@
WAIT VIDEO_FINISHED 12000
SHOT_VIDEO finished
VIDEO CLOSE
WAIT VIDEO_CLOSED 5000
LOG media
ASSERT_VISIBLE "Keep this position"
SHOT returned
EXIT
'''

    origin = RangeOrigin
    expected = {'/reader': 1}
    mode = 'public-sequential' if sequential else 'public'
    if replay:
        class ReplayOrigin(RangeOrigin):
            media = {'/long.mp4': payload}

        origin = ReplayOrigin
        source = '{base}/long.mp4'
        expected['/long.mp4'] = requests
        mode = 'replay'
    commands = commands.replace('@SOURCE@', source)

    def verify(log, result):
        http = re.findall(rf'VIDEO HTTP result=0 gets={requests} connects=(\d+) total={size} cached=(\d+)', log)
        assert len(http) == 1, log
        connects, cached = map(int, http[0])
        assert 1 <= connects <= requests and 0 <= cached <= min(size, 32768), http
        if not sequential:
            assert cached > 0, http
        frames = re.findall(rf'VIDEO playback result=2 submitted={submitted} shown=(\d+) dropped=(\d+)', log)
        assert len(frames) == 1, frames
        shown, dropped = map(int, frames[0])
        assert shown and shown + dropped == submitted, frames
        positions = re.findall(r'layout-probe (Keep this position [^\r\n]+)', log)
        assert len(positions) == 2 and positions[0] == positions[1], positions
        with Image.open(next(result.glob('*-before.bmp'))) as before, \
                Image.open(next(result.glob('*-returned.bmp'))) as after:
            diff = ImageChops.difference(before.convert('RGB'), after.convert('RGB'))
            assert not diff.crop((24, 100, 1000, 718)).getbbox()
        with Image.open(next(result.glob('*-finished.bmp'))) as shot:
            image = shot.convert('RGB')
            if channel is None:
                # Independent decode of the last 320x240 frame, centered in the DIB.
                points = {(195, 105): (253, 0, 252), (260, 130): (0, 0, 2),
                          (320, 170): (91, 0, 76), (380, 210): (95, 0, 98)}
                for point, expected_rgb in points.items():
                    rgb = image.getpixel(point)
                    assert max(abs(a-b) for a, b in zip(rgb, expected_rgb)) <= 24, (point, rgb, expected_rgb)
            else:
                for point in ((260, 140), (320, 180), (380, 220)):
                    rgb = image.getpixel(point)
                    assert rgb[channel] >= 225 and sum(rgb) - rgb[channel] <= 55, (point, rgb)
            platform = 'win98' if guest else 'desktop'
            image.save(ROOT / 'output' / f'network-video-{mode}-{color}-{platform}.png')
        print(f'PASS: {mode} WPT clip reached {color} EOF across {requests} Range request(s) '
              'and exact reader pixels were restored')

    pages = {'/reader': PAGES['/reader']}
    execute(exe, guest, pages, commands, expected, verify, f'video-{mode}', origin=origin)

def check(exe, guest, tls=None, reconnect=False):
    protocol = 'https' if tls else 'http'
    artifact = f'{"win98" if guest else "desktop"}-{protocol}'
    media = '/recover.mp4' if reconnect else '/slow.mp4'
    script = SCRIPT.replace('/slow.mp4', media)
    if reconnect:
        artifact += '-reconnect'
    execute(exe, guest, PAGES, script,
            {**dict.fromkeys(PAGES, 1), media: 3 if reconnect else 2, '/cancel.mp4': 2},
            lambda log, result: assess(log, result, artifact),
            f'video-buffer-{artifact}', origin=BufferOrigin, tls=tls)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('exe', type=Path, nargs='?')
    parser.add_argument('--desktop', action='store_true')
    parser.add_argument('--openssl')
    parser.add_argument('--faad')
    sample = parser.add_mutually_exclusive_group()
    sample.add_argument('--reconnect', action='store_true')
    sample.add_argument('--html-baseline', action='store_true')
    sample.add_argument('--html', action='store_true')
    sample.add_argument('--html-sources', action='store_true')
    sample.add_argument('--public', action='store_true')
    sample.add_argument('--public-long', action='store_true')
    sample.add_argument('--public-sequential', nargs='?', type=int, const=24, choices=(24, 30), metavar='FPS')
    sample.add_argument('--public-long-replay', type=Path, metavar='WPT_MP4')
    args = parser.parse_args()
    if args.public or args.public_long or args.public_long_replay or args.public_sequential:
        if not args.exe or args.openssl or args.faad:
            parser.error('Public samples need a signed browser EXE with the normal certificate pool')
        check_public(args.exe, not args.desktop, longer=not args.public, replay=args.public_long_replay,
                     sequential=args.public_sequential)
    elif args.html_sources:
        if not args.exe or args.openssl or args.faad:
            parser.error('--html-sources needs a signed browser EXE')
        check_html_sources(args.exe, not args.desktop)
    elif args.html and not args.openssl:
        if not args.exe or args.openssl or args.faad:
            parser.error('--html needs a signed browser EXE')
        check_html(args.exe, not args.desktop)
    elif args.html_baseline:
        if not args.exe or args.openssl or args.faad:
            parser.error('--html-baseline needs a signed browser EXE')
        check_html_baseline(args.exe, not args.desktop)
    elif args.openssl:
        if args.exe or args.desktop or not args.faad:
            parser.error('Use --openssl and --faad together for the Win98 TLS fixture')
        with tempfile.TemporaryDirectory(prefix='tb-video-tls-') as folder:
            tls, = certs(Path(folder), args.openssl, '192.168.64.1')
            subprocess.run(['pwsh', '-NoProfile', '-File', 'win32/build.ps1', '-Mode', 'Win98',
                            '-Theme', 'PinkGreen', '-Variant', 'NetworkVideoFixture', '-AutoDebug',
                            '-WssFixtureCa', str(Path(folder)/'root.pem'), '-FaadSource', args.faad],
                           cwd=ROOT, check=True)
            signed = ROOT / 'build/TimeBridge-Interactive-PinkGreen-Win98-MMX-NetworkVideoFixture-AutoDebug.exe'
            if args.html:
                check_html(signed, True, tls)
            else:
                check(signed, True, tls, args.reconnect)
    elif args.exe and not args.faad:
        check(args.exe, not args.desktop, reconnect=args.reconnect)
    else:
        parser.error('Supply a signed NetworkVideoDev-AutoDebug EXE for HTTP')
