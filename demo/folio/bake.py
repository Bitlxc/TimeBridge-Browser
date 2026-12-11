"""Bake the fixed-width, monochrome offline folio. Run on a modern host."""
import argparse
import base64
import io
import json
import re
from mask_codec import pack_row
from pathlib import Path

from PIL import Image, ImageChops
from playwright.sync_api import sync_playwright

HERE = Path(__file__).resolve().parent
ROLES = ['ink', 'muted', 'accent']
TARGETS = {'about:reading': 'TB_PAGE_READING', 'about:help': 'TB_PAGE_HELP'}


def native_words(words):
    atlas = (HERE.parent / 'reading_font_data.inc').read_text()
    def table(name):
        body = atlas.split(name + '[] = {', 1)[1].split('};', 1)[0]
        return list(map(int, re.findall(r'\d+', body)))
    advances, offsets = table('tb_advances'), table('tb_offsets')
    pixels = bytes(table('tb_body_alpha'))
    height = int(re.search(r'TB_READING_GLYPH_H (\d+)', (HERE.parent / 'reading_font_data.h').read_text())[1])
    images = {}
    for word in sorted(set(words)):
        if not all(33 <= ord(c) <= 126 for c in word):
            raise ValueError('Native text requires the bundled ASCII glyph atlas')
        indices = [ord(c) - 32 for c in word]
        image = Image.new('L', (sum(advances[i] for i in indices), height), 255)
        x = 0
        for i in indices:
            glyph = Image.frombytes('L', (advances[i], height), pixels[offsets[i]:offsets[i+1]])
            image.paste(ImageChops.invert(glyph), (x, 0))
            x += advances[i]
        buf = io.BytesIO()
        image.save(buf, format='PNG')
        images[word] = 'data:image/png;base64,' + base64.b64encode(buf.getvalue()).decode()
    return images, advances, height


def capture(browser_path, source):
    with sync_playwright() as pw:
        browser = pw.chromium.launch(executable_path=browser_path)
        page = browser.new_page(viewport={'width': 1024, 'height': 648}, device_scale_factor=1)
        page.route(re.compile(r'^https?://'), lambda route: route.abort())
        page.goto(source.resolve().as_uri())
        page.evaluate('document.fonts.ready')
        paras = page.locator('[data-native]').all_text_contents()
        images, advances, glyph_height = native_words(' '.join(paras).split())
        page.evaluate('''([images,space]) => {
          for (const p of document.querySelectorAll('[data-native]')) {
            const words = p.textContent.trim().split(/\\s+/);
            p.style.fontSize='0px'; p.style.wordSpacing=space+'px';
            p.replaceChildren();
            for (const [i,word] of words.entries()) {
              if (i) p.append(' ');
              const img=document.createElement('img'); img.alt=word; img.src=images[word];
              img.style.cssText='display:inline;width:auto;height:auto;vertical-align:middle';
              p.append(img);
            }
          }
        }''', [images, advances[0]])
        page.evaluate('Promise.all(Array.from(document.images, i => i.decode()))')
        data = page.evaluate('''() => {
          const rect = r => [Math.floor(r.left), Math.floor(r.top), Math.ceil(r.right), Math.ceil(r.bottom)];
          const slots = Array.from(document.querySelectorAll('[data-role]'), e => ({
            id:e.id, role:e.dataset.role, bounds:rect(e.getBoundingClientRect()),
            words: Array.from(e.querySelectorAll('img[alt]'), i=>({text:i.alt, bounds:rect(i.getBoundingClientRect())})),
            links:e.matches('a') ? Array.from(e.getClientRects(), r=>({bounds:rect(r),href:e.getAttribute('href')})) : []
          }));
          return {version:1, width:1024, height:document.documentElement.scrollHeight, slots};
        }''')
        shot = Image.open(io.BytesIO(page.screenshot(full_page=True))).convert('L')
        browser.close()
    return data, shot, advances, glyph_height


def export(data, shot, advances, glyph_height, out_dir):
    stream, row_ids, seen = bytearray(), [], {}
    sprites, words, links = [], [], []
    bounds = [1024, 0]
    if shot.size != (1024, data['height']) or not 648 <= shot.height <= 32767:
        raise ValueError('Unsupported page dimensions')
    # V1 uses independent non-overlapping slots on a uniform background.
    covered = Image.new('L', shot.size, 255)
    previous = []
    for slot in data['slots']:
        x, y, right, bottom = slot['bounds']
        # Browser text ink may overhang its DOM box. Keep hit bounds unchanged.
        if not slot['words']:
            x, y = max(0, x-1), max(0, y-1)
            right, bottom = min(1024, right+1), min(shot.height, bottom+1)
        slot['paintBounds'] = [x, y, right, bottom]
        if not (0 <= x < right <= 1024 and 0 <= y < bottom <= shot.height):
            raise ValueError(slot)
        bounds = [min(x, bounds[0]), max(right, bounds[1])]
        for other in previous:
            l, t, r, b = other
            if x < r and l < right and y < b and t < bottom:
                raise ValueError(f"Overlapping slots at {slot['id']}")
        previous.append(slot['paintBounds'])
        covered.paste(shot.crop((x,y,right,bottom)), (x,y))
        role = ROLES.index(slot['role'])
        if slot['words']:
            for word in slot['words']:
                wx, wy, wr, wb = word['bounds']
                if not (x <= wx < wr <= right and y <= wy < wb <= bottom):
                    raise ValueError(word)
                width = sum(advances[ord(c)-32] for c in word['text'])
                if wr-wx != width or wb-wy != glyph_height:
                    raise ValueError(f"Native glyph geometry differs from DOM for {word['text']}")
                words.append((wx, wy, role, json.dumps(word['text'])))
        else:
            sprites.append((x, y, right-x, bottom-y, len(row_ids), role))
            mask = ImageChops.invert(shot.crop((x,y,right,bottom)))
            for line in range(mask.height):
                packet = pack_row(mask.crop((0,line,mask.width,line+1)).tobytes())
                if packet not in seen:
                    seen[packet] = len(stream); stream.extend(packet)
                row_ids.append(seen[packet])
        for link in slot['links']:
            links.append((*link['bounds'], TARGETS[link['href']]))
    if ImageChops.difference(covered, shot).getbbox():
        raise ValueError('Page paints outside its declared slots')
    if not links or not words or not sprites or len(row_ids)>65535:
        raise ValueError('Invalid fixture')
    lines = ['/* Generated by demo/folio/bake.py. Coordinates are document pixels. */',
             f'enum {{ FOLIO_HEIGHT={shot.height}, FOLIO_LEFT={bounds[0]}, FOLIO_RIGHT={bounds[1]} }};']
    def array(kind, name, rows):
        lines.append(f'static const {kind} {name}[] = {{')
        lines.extend('    '+r+',' for r in rows); lines.append('};')
    def numbers(values):
        return [','.join(map(str, values[i:i+24])) for i in range(0,len(values),24)]
    def structs(values):
        return ['{'+','.join(map(str,v))+'}' for v in values]
    array('uint8_t','raster_data',numbers(stream))
    array('uint32_t','raster_rows',numbers(row_ids))
    array('FolioSprite','sprites',structs(sprites))
    array('FolioWord','words',structs(sorted(words, key=lambda w: (w[1], w[0]))))
    array('FolioLink','links',structs(links))
    (out_dir/'specimen.inc').write_text('\n'.join(lines)+'\n',encoding='ascii')
    (out_dir/'layout.json').write_text(json.dumps(data, indent=2)+'\n',encoding='utf-8')
    print(f'{shot.size}, {len(stream)} raster bytes, {len(row_ids)} rows, {len(words)} words, {len(links)} link rectangles')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--source', type=Path, default=HERE/'specimen.html')
    parser.add_argument('--out-dir', type=Path, default=HERE)
    parser.add_argument('--browser', help='Path to Edge or Chromium executable')
    parser.add_argument('--reference', type=Path, help='Save the host grayscale render for pixel verification')
    args = parser.parse_args()
    data, shot, advances, height = capture(args.browser, args.source)
    args.out_dir.mkdir(parents=True, exist_ok=True)
    export(data, shot, advances, height, args.out_dir)
    if args.reference: shot.save(args.reference)
