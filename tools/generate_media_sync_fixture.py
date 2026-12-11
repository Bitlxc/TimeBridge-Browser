"""Generate or verify a repository-owned two-track flash/click fMP4 fixture."""
import argparse
from array import array
from hashlib import sha256
from pathlib import Path
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
FIXTURE = ROOT / 'tests/fixtures/media-sync-cues.mp4'
EXPECTED = "f6b7f2582d58e5b419228fb2de571faaf3cb9c10ff0590a6d921eb87b14a55fe"
FLASH = "if(between(N,6,7),235,if(between(N,15,16),170,if(between(N,24,25),110,16)))"
TONE = ("0.65*sin(2*PI*997*t)*"
        "(between(t,0.5,0.6)+between(t,1.25,1.35)+between(t,2,2.1))")


def generate():
    flash = FLASH.replace(",", r"\,")
    tone = TONE.replace(",", r"\,")
    subprocess.run([
        'ffmpeg', '-hide_banner', '-loglevel', 'error', '-y',
        '-f', 'lavfi', '-i', f'nullsrc=size=160x120:rate=12,geq=lum={flash}:cb=128:cr=128',
        '-f', 'lavfi', '-i', f'aevalsrc={tone}:s=44100',
        '-t', '2.5', '-map', '0:v:0', '-map', '1:a:0',
        '-c:v', 'libx264', '-profile:v', 'baseline', '-threads:v', '1', '-g', '6',
        '-pix_fmt', 'yuv420p', '-colorspace', 'bt470bg', '-color_range', 'tv',
        '-c:a', 'aac', '-profile:a', 'aac_low', '-ac', '2', '-b:a', '48k', '-map_metadata', '-1',
        '-movflags', '+empty_moov', '-frag_duration', '500000', str(FIXTURE),
    ], check=True)


def verify_reference():
    def decode(*out):
        return subprocess.check_output(['ffmpeg', '-v', 'error', '-i', str(FIXTURE), *out, '-'])

    size = 160 * 120 * 3 // 2
    frames = decode('-map', '0:v:0', '-fps_mode', 'passthrough', '-pix_fmt', 'yuv420p', '-f', 'rawvideo')
    assert len(frames) == 30 * size
    luma = [frames[i * size + 60 * 160 + 80] for i in range(30)]
    expected = [16] * 30
    for frame, level in ((6, 235), (15, 170), (24, 110)):
        expected[frame:frame + 2] = [level, level]
    assert luma == expected, luma

    pcm = array('h', decode('-map', '0:a:0', '-c:a', 'pcm_s16le', '-f', 's16le'))
    if sys.byteorder != 'little':
        pcm.byteswap()
    assert len(pcm) == 111616 * 2
    cues = []
    for i, (left, right) in enumerate(zip(pcm[::2], pcm[1::2])):
        if min(abs(left), abs(right)) < 6000:
            continue
        if not cues or i - cues[-1][1] > 2205:
            cues.append([i, i])
        cues[-1][1] = i
    assert cues == [[23078, 27484], [56149, 60557], [89227, 93634]], cues
    print('Reference: 30 luma levels, PCM cue spans', cues)


if __name__ == '__main__':
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('--generate', action='store_true', help='Replace the fixture using FFmpeg')
    cli.add_argument('--verify-reference', action='store_true', help='Decode and verify reference output with FFmpeg')
    opts = cli.parse_args()
    if opts.generate:
        generate()
    digest = sha256(FIXTURE.read_bytes()).hexdigest()
    print(digest, FIXTURE.name)
    if digest != EXPECTED:
        raise SystemExit("Fixture hash differs; verify the reference on the new encoder before updating it.")
    if opts.verify_reference:
        verify_reference()
