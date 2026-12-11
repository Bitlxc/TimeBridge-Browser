"""GIF first-frame, token limits, and RGB parity against Pillow / the PNG path."""
import argparse
from pathlib import Path
import random
import struct
import subprocess
import tempfile

from PIL import Image, ImageChops

ROOT = Path(__file__).resolve().parents[1]
COLORS = [(34, 48, 88), (221, 71, 51), (41, 185, 107), (133, 17, 201)]
BG = (253, 252, 251)


def blocks(raw):
    # Force codes to straddle sub-block boundaries.
    return b''.join(bytes((len(raw[i:i + 29]),)) + raw[i:i + 29] for i in range(0, len(raw), 29)) + b'\0'


def codes(tokens, minimum=2):
    width, first = minimum + 1, (1 << minimum) + 2
    next_code, predecessor = first, False
    raw, word, bits = bytearray(), 0, 0
    for code in tokens:
        assert code < (1 << width), (width, code)
        word |= code << bits
        bits += width
        while bits >= 8:
            raw.append(word & 255)
            bits -= 8
            word >>= 8
        if code == first - 2:
            width, next_code, predecessor = minimum + 1, first, False
        elif code != first - 1:
            if predecessor and next_code < 4096:
                next_code += 1
                if next_code == (1 << width) and width < 12:
                    width += 1
            predecessor = True
    if bits:
        raw.append(word)
    return blocks(raw)


def gif(w, h, tokens, *, x=0, y=0, canvas=None, interlace=False, local=False, transparent=None, ext=b'', trailer=b';'):
    dims = canvas or (w, h)
    palette = bytes(c for triplet in COLORS for c in triplet)
    header = b'GIF89a' + struct.pack('<HHBBB', *dims, 0x81, 0, 0) + palette
    gce = b'' if transparent is None else b'!\xf9\x04\x01\0\0' + bytes((transparent, 0))
    frame = b',' + struct.pack('<HHHHB', x, y, w, h, (0x81 if local else 0) | (0x40 if interlace else 0))
    return header + ext + gce + frame + (palette if local else b'') + b'\x02' + codes(tokens) + trailer


def literals(pix):
    return [4, *pix, 5]


def verify(exe, originals):
    with tempfile.TemporaryDirectory(prefix='tb-gif-ref-', dir=ROOT/'build') as tmp:
        d = Path(tmp)
        out, source, png = (d / s for s in ('out.ppm', 'input.gif', 'input.png'))
        args = [str(exe), None, str(out)]

        def run(src, *flags):
            args[1] = str(src)
            result=subprocess.run(args + list(flags), capture_output=True)
            assert result.returncode==0, (src.name, src.stat().st_size, flags, result.stdout, result.stderr)
            if '--reject' not in flags and '--cancel' not in flags:
                with Image.open(out) as im:
                    return im.copy()

        def save(data):
            source.write_bytes(data)
            return source

        def pixels(src):
            with Image.open(src) as im:
                ref = Image.new('RGBA', im.size, BG + (255,))
                ref.alpha_composite(im.convert('RGBA'))
                return ref.convert('RGB')

        # Locally generated 87a/89a, Pillow LZW, animation, and a hand-made
        # interlaced sub-frame (four passes, local palette, offset, transparent).
        rng = random.Random(8812)
        for w,h in ((1,1),(2,11),(17,9),(75,47),(257,199),(608,231)):
            im = Image.new('P', (w,h))
            im.putpalette([rng.randrange(256) for _ in range(768)])
            im.putdata([rng.randrange(256) for _ in range(w*h)])
            im.save(source, 'GIF', transparency=4, interlace=False, optimize=False)
            ref = pixels(source)
            got = run(source, '--gif')
            assert not ImageChops.difference(got, ref).getbbox(), (w,h)
            ref.save(png)
            for fit in ((max(1,(w+1)//2),max(1,(h+1)//2)),(8,5),(1,1),(500,240)):
                arg = f'{fit[0]}x{fit[1]}'
                got, want = run(source, '--gif', arg), run(png, '--png', arg)
                assert got.size == want.size and not ImageChops.difference(got,want).getbbox(), (w,h,fit)
        w,h=7,11
        normal=[(x+2*y+y//2)%4 for y in range(h) for x in range(w)]
        interlaced=[normal[y*w+x] for first,step in [(0,8),(4,8),(2,4),(1,2)]
                    for y in range(first,h,step) for x in range(w)]
        save(gif(w,h,literals(interlaced),x=1,y=3,canvas=(10,16),interlace=True,local=True,transparent=2))
        ref=Image.new('RGB',(10,16),BG)
        for y in range(h):
            for x in range(w):
                index=normal[y*w+x]
                if index!=2:
                    ref.putpixel((x+1,y+3),COLORS[index])
        assert not ImageChops.difference(ref,run(source,'--gif')).getbbox()
        run(source,'--gif','--cancel')
        save(gif(15,15,literals([2]*225)).replace(b'GIF89a', b'GIF87a', 1))
        assert run(source,'--gif').getpixel((14,14))==COLORS[2]

        # Dictionary full without a clear; high literal count spans the
        # variable-width transition and keeps reading at 12 bits while full.
        deferred=gif(64,80,literals([1]*5120))
        assert run(save(deferred),'--gif').getpixel((63,79))==COLORS[1]
        kw=gif(6,1,[4,1,6,7,5])
        assert list(run(save(kw),'--gif').getdata())==[COLORS[1]]*6

        frames=[Image.new('RGB',(29,23),c) for c in COLORS[:2]]
        frames[0].save(source,'GIF',save_all=True,append_images=frames[1:],loop=0,duration=20)
        assert run(source,'--gif').tobytes()==frames[0].tobytes()
        good=gif(2,1,literals([1,2]))
        bad=[good[:i] for i in range(len(good))]
        bad += [good.ljust(256*1024+1,b'\0'), gif(2,1,[4,7,5]), gif(2,1,literals([1])),
                gif(2,1,literals([1,2,3])), gif(2,1,literals([1,2]),x=1,canvas=(2,1)),
                gif(2,1,literals([1,2]),canvas=(8192,8192)), gif(2,1,literals([1,2]),transparent=8),
                gif(257,256,literals([1]),interlace=True), gif(2,1,literals([1,2]),ext=b'!\x01\0'),
                gif(2,1,literals([1,2]),trailer=b'?')]
        for data in bad:
            run(save(data),'--gif','--reject')
        for sample in originals:
            got=run(sample,'--gif')
            assert not ImageChops.difference(got,pixels(sample)).getbbox(), sample
            print('Exact native first-frame pixels:', sample.name, got.size)
        print('PASS GIF/PNG parity (native, half, other scales), interlace and offset, animation, dictionary, cancellation and rejection')


if __name__ == '__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('originals',type=Path,nargs='*')
    p.add_argument('--exe',type=Path,default=ROOT/'build/test_image.exe')
    a=p.parse_args()
    verify(a.exe.resolve(),a.originals)
