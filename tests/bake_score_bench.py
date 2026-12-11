"""Bake the two scoreboard DOM states into the standalone Win98 pixel benchmark."""
from pathlib import Path
import struct
import sys

from PIL import ImageFont

FOLIO = Path(__file__).resolve().parents[1] / 'demo/folio'
sys.path.insert(0, str(FOLIO))
from article import encode_article


def bake():
    html = (FOLIO / 'sample/h5.html').read_text(encoding='utf-8-sig')
    placeholder = '正在连接比分台'
    assert html.count(placeholder) == 1
    fonts = [ImageFont.truetype('msyh.ttc', n) for n in (20, 32)]
    image = (FOLIO / 'sample/teams.png').read_bytes()
    rows, raster, offsets = [], bytearray(), {}
    states, hashes, heights = [], [], []
    for away in (0, 1):
        layout, assets, _ = encode_article(html.replace(placeholder, f'北岸　1 : {away}　南山'),
                                          'http://localhost/sample/h5.html', fonts, lambda url: image)
        height, count = struct.unpack_from('<HH', layout, 6)
        heights.append(height)
        sprites, digests = [], []
        for i in range(count):
            x, y, w, h, role, digest = struct.unpack_from('<4HB32s', layout, 14 + i*41)
            if digest not in offsets:
                blob = assets[digest.hex()]
                offsets[digest] = len(rows)
                rows.extend(len(raster) + value for value in struct.unpack_from(f'<{h}H', blob, 8))
                raster.extend(blob[8+2*h:])
            sprites.append((x, y, w, h, offsets[digest], role))
            digests.append(digest)
        states.append(sprites)
        hashes.append(digests)
    changed, = [i for i, pair in enumerate(zip(*hashes, strict=True)) if pair[0] != pair[1]]
    assert heights[0] == heights[1] and heights[0] > 648
    assert states[0][changed][:4] == states[1][changed][:4]
    out = ['/* Generated from sample/h5.html by tests/bake_score_bench.py */']
    for name, ctype, data in [('rows','uint32_t', rows), ('raster','uint8_t', raster)]:
        out.append(f'static const {ctype} score_{name}[] = {{')
        out.extend(','.join(map(str, data[i:i+32])) + ',' for i in range(0,len(data),32))
        out.append('};')
    scenes = []
    for state, sprites in enumerate(states):
        out.append(f'static const FolioSprite score_{state}[] = {{')
        out.extend('{' + ','.join(map(str, sprite)) + '},' for sprite in sprites)
        out.append('};')
        left = min(s[0] for s in sprites)
        right = max(s[0]+s[2] for s in sprites)
        scenes.append(f'{{{heights[state]},{left},{right},{len(sprites)},0,score_{state},NULL,score_rows,score_raster}},')
    out.extend(['static const TbFolioScene scoreboard[] = {', *scenes, '};', f'#define SCORE_SLOT {changed}'])
    return '\n'.join(out) + '\n'


if __name__ == '__main__':
    Path(sys.argv[1]).write_text(bake(), encoding='ascii')
