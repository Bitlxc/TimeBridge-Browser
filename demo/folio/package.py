"""Bake a TimeBridge page and its shared, content-addressed sprite files."""
import argparse
import hashlib
import struct
from pathlib import Path
from PIL import Image, ImageChops
from bake import capture, ROLES
from mask_codec import mask_asset


def write_page(source, output, browser, remap):
    data, shot, advances, glyph_height = capture(browser, source)
    if shot.width != 1024 or not 648 <= shot.height <= 32767:
        raise ValueError('Unsupported document dimensions')
    sprites, words, links, files = [], [], [], {}
    rectangles = []
    covered = Image.new('L', shot.size, 255)
    row_count = 0
    raster_bytes = 0
    for slot in data['slots']:
        x,y,r,b = slot['bounds']
        role = ROLES.index(slot['role'])
        if not slot['words']:
            x,y,r,b = max(0,x-1),max(0,y-1),min(1024,r+1),min(shot.height,b+1)
        if not (0<=x<r<=1024 and 0<=y<b<=shot.height):
            raise ValueError(f'Slot outside page: {slot["id"]}')
        if any(x<r2 and x2<r and y<b2 and y2<b for x2,y2,r2,b2 in rectangles):
            raise ValueError(f'Overlapping slot: {slot["id"]}')
        rectangles.append((x,y,r,b))
        crop=shot.crop((x,y,r,b)); covered.paste(crop,(x,y))
        if slot['words']:
            for word in slot['words']:
                text=word['text'].encode('ascii'); wx,wy,wr,wb=word['bounds']
                if (not 0<len(text)<=255 or not (x<=wx<wr<=r and y<=wy<wb<=b)
                    or wb-wy!=glyph_height or sum(advances[c-32] for c in text)!=wr-wx):
                    raise ValueError('Unsupported native word')
                words.append((wy,wx,role,text))
        else:
            blob=mask_asset(ImageChops.invert(crop)); digest=hashlib.sha256(blob).digest()
            files[digest.hex()+'.b']=blob
            sprites.append(struct.pack('<4HB32s',x,y,r-x,b-y,role,digest))
            row_count+=b-y; raster_bytes+=len(blob)-8-2*(b-y)
        for link in slot['links']:
            url=remap.get(link['href'],link['href']).encode('ascii')
            if not 0<len(url)<=255 or b':' in url.split(b'/')[0] and not url.startswith((b'http://',b'https://')):
                raise ValueError(f'Unsupported link: {url!r}')
            links.append(struct.pack('<4HB',*link['bounds'],len(url))+url+b'\0')
    if ImageChops.difference(covered,shot).getbbox(): raise ValueError('Page paints outside declared slots')
    if len(sprites)>64 or len(words)>4096 or len(links)>64 or row_count>16384 or raster_bytes>262144:
        raise ValueError('Layout exceeds Win98 reader limits')
    header=struct.pack('<4s5H', b'TBP1',shot.width,shot.height,len(sprites),len(words),len(links))
    records=[struct.pack('<2HBB',x,y,role,len(text))+text+b'\0' for y,x,role,text in sorted(words)]
    layout=header+b''.join(sprites+records+links)
    if len(layout)>262144: raise ValueError('Layout exceeds HTTP body limit')
    assets=output.parent/'res'; assets.mkdir(parents=True,exist_ok=True)
    for name,blob in files.items(): (assets/name).write_bytes(blob)
    output.write_bytes(layout)
    print(f'{output}: {len(layout)} byte layout, {len(words)} words, {len(files)} assets, {len(links)} links')

if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('source',type=Path); parser.add_argument('output',type=Path)
    parser.add_argument('--browser'); parser.add_argument('--link',action='append',default=[],metavar='FROM=TO')
    args=parser.parse_args()
    write_page(args.source,args.output,args.browser,dict(pair.split('=',1) for pair in args.link))
