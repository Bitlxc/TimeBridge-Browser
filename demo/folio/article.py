"""Build TBP1 reading layouts from ordinary static HTML on a modern host."""
import hashlib
import io
import re
import struct
from html.parser import HTMLParser
from urllib.parse import urljoin, urlsplit, urldefrag, quote
from PIL import Image, ImageDraw
from mask_codec import mask_asset


def target(base, ref):
    raw = urldefrag(urljoin(base, ref))[0]
    url = quote(raw, safe=":/?%=&+;,@!$'()*~-._")
    parsed = urlsplit(url)
    if (parsed.scheme in ('http','https') and parsed.hostname and parsed.username is None
            and re.fullmatch(r'[a-zA-Z0-9.-]+(?::[0-9]+)?',parsed.netloc) and len(url)<=255):
        return url
    return ''


class Article(HTMLParser):
    blocks = {'p', 'div', 'br', 'li', 'article', 'section', 'blockquote', 'figcaption', 'main'}
    hidden = {'head', 'script', 'style', 'noscript', 'template', 'svg', 'nav', 'footer'}

    def __init__(self, base):
        super().__init__()
        self.refresh_seconds = 0
        self.base = base
        self.parts = []
        self.buffer = []
        self.skipped = []
        self.heading = False
        self.href = ''

    def flush(self):
        text = ' '.join(''.join(self.buffer).split())
        self.buffer.clear()
        if text:
            self.parts.append(('title' if self.heading else 'text', text, self.href))
        if len(self.parts) > 512:
            raise ValueError('article exceeds block budget')

    def handle_starttag(self, tag, attrs):
        attrs = dict(attrs)
        if tag=='meta' and self.skipped in ([], ['head']) and (attrs.get('http-equiv') or '').lower()=='refresh':
            seconds = (attrs.get('content') or '').strip()
            if re.fullmatch(r'[0-9]{1,5}', seconds):
                self.refresh_seconds = max(2,min(300,int(seconds)))
        if tag == 'body' and self.skipped == ['head']:
            self.skipped.clear()
        if tag in self.hidden:
            self.skipped.append(tag)
        if self.skipped:
            return
        if tag in self.blocks or tag in ('h1','h2','h3','h4','a','img'):
            self.flush()
        if tag in ('h1','h2','h3','h4'):
            self.heading = True
        elif tag == 'a':
            ref = attrs.get('href') or ''
            self.href = target(self.base,ref) if ref and not ref.startswith('#') else ''
        elif tag == 'img':
            self.parts.append(('image', attrs.get('alt') or '', target(self.base, attrs.get('src') or '') if attrs.get('src') else ''))

    def handle_endtag(self, tag):
        if self.skipped:
            if tag == self.skipped[-1]:
                self.skipped.pop()
            return
        if tag in self.blocks or tag in ('h1','h2','h3','h4','a'):
            self.flush()
        if tag == 'a':
            self.href = ''
        if tag in ('h1','h2','h3','h4'):
            self.heading = False

    def handle_data(self, data):
        if not self.skipped:
            self.buffer.append(data)


def wrap(text, font, width):
    # Bound shaping work even for an article with no spaces or punctuation.
    while text:
        lo, hi = 1, min(160, len(text))
        while lo < hi:
            mid = (lo + hi + 1) // 2
            if font.getlength(text[:mid]) <= width:
                lo = mid
            else:
                hi = mid - 1
        if lo < len(text) and text[lo-1].isascii() and text[lo].isascii():
            space = text.rfind(' ',0,lo)
            if space > 0:
                lo = space
        yield text[:lo].rstrip()
        text = text[lo:].lstrip()


def encode_article(html, base, fonts, load_image, block_cache=None):
    article = Article(base)
    article.feed(html)
    article.close()
    article.flush()
    assets, sprites, links = {}, [], []
    y, raster_size, row_count, image_count = 48, 0, 0, 0
    left, width = 208, 608

    def sprite(mask, role):
        nonlocal y, raster_size, row_count
        step = min(64, 65527//(4*mask.width+2)) if role==3 else 64
        for offset in range(0, mask.height, step):
            tile = mask.crop((0,offset,mask.width,min(mask.height,offset+step)))
            if role==3:
                raw, stride = tile.tobytes(), 4*tile.width
                offsets, unique, data = [], {}, bytearray()
                for i in range(0,len(raw),stride):
                    row = raw[i:i+stride]
                    if row not in unique:
                        unique[row] = len(data)
                        data.extend(row)
                    offsets.append(unique[row])
                blob = struct.pack('<4sHH',b'TBC1',*tile.size) + struct.pack(f'<{tile.height}H',*offsets) + data
            else:
                blob = mask_asset(tile)
            digest = hashlib.sha256(blob).digest()
            assets[digest.hex()] = blob
            raster_size += len(blob)-8-2*tile.height
            row_count += tile.height
            if len(sprites)>=64 or row_count>16384 or raster_size>262144 or y+tile.height>32767:
                raise ValueError('page exceeds Win98 layout budget')
            sprites.append(struct.pack('<4HB32s',left,y,*tile.size,role,digest))
            y += tile.height

    def draw_block(kind, text, href):
        nonlocal image_count, y
        if kind == 'image':
            if href and image_count < 8:
                image_count += 1
                try:
                    with Image.open(io.BytesIO(load_image(href)), formats=('PNG','JPEG','GIF','WEBP')) as img:
                        if img.width * img.height > 4000000:
                            raise ValueError('image too large')
                        img.thumbnail((width,240))
                        rgba = img.convert('RGBA')
                        if rgba.width*rgba.height>49152:
                            scale = (49152/(rgba.width*rgba.height))**0.5
                            rgba.thumbnail((max(1,int(rgba.width*scale)),max(1,int(rgba.height*scale))))
                        sprite(rgba,3)
                    y += 16
                    return True
                except (OSError, Image.DecompressionBombError):
                    pass
            if not text:
                return
            href = ''
        if len(text)>16000:
            raise ValueError('text block too large')
        font = fonts[kind=='title']
        step = 48 if kind=='title' else 32
        for line in wrap(text,font,width):
            mask = Image.new('L',(width,step))
            ImageDraw.Draw(mask).text((0,1),line,255,font=font)
            bounds = mask.getbbox()
            if bounds:
                if href:
                    if len(links)>=64:
                        raise ValueError('too many links')
                    raw = href.encode('ascii')
                    links.append(struct.pack('<4HB',left,y,left+bounds[2],y+step,len(raw))+raw+b'\0')
                    ImageDraw.Draw(mask).line((0,step-2,bounds[2]-1,step-2),fill=255)
                sprite(mask.crop((0,0,bounds[2],step)),2 if href else 0)
        y += 16

    # Retain just the previous successful layout's blocks. Positions can move as
    # earlier blocks grow, so rebase sprite and link coordinates on a cache hit.
    next_blocks = {}
    for key in article.parts:
        if block_cache is None:
            draw_block(*key)
            continue
        old = block_cache.get(key) if key[0] != 'image' or image_count < 8 else None
        if old is None:
            start_y, si, li = y, len(sprites), len(links)
            size, rows, images = raster_size, row_count, image_count
            rendered_image = draw_block(*key)
            records = sprites[si:]
            refs = {r[9:].hex(): assets[r[9:].hex()] for r in records}
            old = (start_y, y-start_y, records, links[li:], refs,
                   raster_size-size, row_count-rows, image_count-images)
        else:
            rendered_image = key[0] == 'image'
            start_y, height, records, actions, refs, size, rows, images = old
            delta = y-start_y
            def shifted(record, offsets):
                if not delta:
                    return record
                value = bytearray(record)
                for pos in offsets:
                    coord = struct.unpack_from('<H', record, pos)[0] + delta
                    struct.pack_into('<H', value, pos, coord)
                return bytes(value)
            if (len(sprites)+len(records)>64 or len(links)+len(actions)>64 or
                    row_count+rows>16384 or raster_size+size>262144 or y+height>32767):
                raise ValueError('page exceeds Win98 layout budget')
            sprites.extend(shifted(r, (2,)) for r in records)
            links.extend(shifted(r, (2,6)) for r in actions)
            assets.update(refs)
            y += height
            raster_size += size
            row_count += rows
            image_count += images
        # Image fallback depends on its ordinal and availability. Only retain a
        # successfully drawn image while it still falls within the image budget.
        if key[0] != 'image' or rendered_image:
            next_blocks[key] = old
    if not sprites:
        raise ValueError('empty article')
    magic = b'TBP2' if any(r[8]==3 for r in sprites) else b'TBP1'
    layout = struct.pack('<4s5H', magic,1024,max(648,y+32),len(sprites),0,len(links))
    if block_cache is not None:
        block_cache.clear()
        block_cache.update(next_blocks)
    return layout+b''.join(sprites+links), assets, article.refresh_seconds
