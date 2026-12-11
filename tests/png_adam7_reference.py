"""PNG Adam7 reference fixtures and pixel comparisons, entirely offline."""
import argparse
from pathlib import Path
import struct
import subprocess
import tempfile
import zlib
from io import BytesIO
from PIL import Image, ImageChops

ROOT = Path(__file__).resolve().parents[1]
PASSES = ((0,0,8,8),(4,0,8,8),(0,4,4,8),(2,0,4,4),(0,2,2,4),(1,0,2,2),(0,1,1,2))
BG = (253,252,251)


def chunk(kind, payload=b''):
    return struct.pack('>I',len(payload))+kind+payload+struct.pack('>I',zlib.crc32(kind+payload))


def pack(samples, depth):
    if depth == 8:
        return bytes(samples)
    if depth == 16:
        return struct.pack('>'+'H'*len(samples),*samples)
    out=bytearray((len(samples)*depth+7)//8)
    for i,v in enumerate(samples):
        out[i*depth//8] |= v << (8-depth-i*depth%8)
    return bytes(out)


def png(w,h,kind,depth,sample,interlace,extra=b''):
    raw=bytearray()
    for x0,y0,dx,dy in PASSES if interlace else ((0,0,1,1),):
        if x0>=w:
            continue
        for y in range(y0,h,dy):
            raw.append(0)
            raw.extend(pack([v for x in range(x0,w,dx) for v in sample(x,y)],depth))
    return (b'\x89PNG\r\n\x1a\n'+chunk(b'IHDR',struct.pack('>IIBBBBB',w,h,depth,kind,0,0,int(interlace)))+
            extra+chunk(b'IDAT',zlib.compress(raw,9))+chunk(b'IEND'))


def pattern(kind,depth):
    chans={0:1,2:3,3:1,4:2,6:4}[kind]
    extra=b''
    if kind==3:
        palette=bytes(c for i in range(1<<depth) for c in ((i*37+19)%256,(i*59+120)%256,(i*21+86)%256))
        extra=chunk(b'PLTE',palette)+chunk(b'tRNS',bytes((i*89)%256 for i in range(1<<depth)))
    def value(x,y):
        return tuple((x*31+y*47+i*81+x*y*3)%(1<<depth) for i in range(chans))
    return value,extra


def expected(data):
    with Image.open(BytesIO(data)) as im:
        base=Image.new('RGBA',im.size,BG+(255,))
        base.alpha_composite(im.convert('RGBA'))
        return base.convert('RGB')


def run(exe):
    with tempfile.TemporaryDirectory(dir=ROOT/'build',prefix='tb-adam7-') as tmp:
        d=Path(tmp); src=d/'input.png'; out=d/'actual.ppm'
        def decode(data,*opts):
            src.write_bytes(data)
            r=subprocess.run([str(exe),str(src),str(out),'--png','--bg=fdfcfb',*opts],capture_output=True)
            assert r.returncode==0,(opts,r.stdout,r.stderr)
            if not any(o in ('--reject','--cancel') for o in opts):
                with Image.open(out) as im:
                    return im.copy()
        count=0
        combos=[(0,d) for d in (1,2,4,8,16)]+[(3,d) for d in (1,2,4,8)]+[(c,d) for c in (2,4,6) for d in (8,16)]
        for kind,depth in combos:
            sample,extra=pattern(kind,depth)
            for w,h in ((1,1),(1,17),(17,1),(7,11),(33,19)):
                plain=png(w,h,kind,depth,sample,False,extra)
                inter=png(w,h,kind,depth,sample,True,extra)
                ref=decode(plain)
                got=decode(inter)
                assert got.tobytes()==ref.tobytes(),(kind,depth,w,h)
                if depth!=16:
                    assert not ImageChops.difference(got,expected(inter)).getbbox(),(kind,depth,w,h)
                count+=1
                if w==33 and h==19:
                    for fit in ('17x10','13x5','6x40','70x41','5x1'):
                        assert decode(inter,fit).tobytes()==decode(plain,fit).tobytes(),(kind,depth,fit)
                    decode(inter,'--cancel')
                    decode(inter[:len(inter)//2],'--reject')
        # tRNS for non-alpha color types, including packed grayscale.
        for kind,depth,key in ((0,2,(2,)),(2,8,(19,72,139)),(2,16,(19*257,72*257,139*257))):
            sample,_=pattern(kind,depth)
            mix=lambda x,y: key if x%3==0 else sample(x,y)
            transparency=chunk(b'tRNS',pack(key,16))
            plain=png(27,31,kind,depth,mix,False,transparency)
            inter=png(27,31,kind,depth,mix,True,transparency)
            actual=decode(inter)
            assert actual.tobytes()==decode(plain).tobytes() and actual.getpixel((0,0))==BG
            # Pillow expands packed grayscale to 8 bits but leaves the
            # tRNS key unscaled; use the original samples as the oracle.
            def rgb(x,y):
                value=mix(x,y)
                if value==key:
                    return BG
                c=tuple(v>>8 if depth==16 else v*255//((1<<depth)-1) for v in value)
                return c*3 if kind==0 else c
            assert list(actual.getdata())==[rgb(x,y) for y in range(31) for x in range(27)]
        # Exact existing surface capacity, overlapping shrink, mixed-axis
        # shrink, disjoint expansion, and refusal before a larger staging plane.
        sample,_=pattern(6,8)
        for w,h,fits in ((608,240,('608x240','607x239','304x120','99x240')),
                         (8192,1,('608x1','57x30')),(200,350,('100x240','500x100'))):
            plain=png(w,h,6,8,sample,False); inter=png(w,h,6,8,sample,True)
            for fit in fits:
                assert decode(inter,fit).tobytes()==decode(plain,fit).tobytes(),(w,h,fit)
        solid=lambda x,y:(37,145,209,255)
        decode(png(609,240,6,8,solid,True),'--reject')
        decode(png(500,200,6,8,solid,True),'608x240','--reject')
        assert decode(png(32,32,6,8,solid,True)).getpixel((31,31))==(37,145,209)
        print('PASS Adam7:',count,'native pairs; all depths/types, Pillow parity for <=8-bit, resized parity, capacity, cancel, truncation')


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--exe',type=Path,default=ROOT/'build/test_image.exe')
    run(p.parse_args().exe.resolve())
