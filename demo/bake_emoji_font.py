"""Bake the bounded, monochrome Win9x reader face from pinned OFL sources."""
import argparse
import hashlib
from math import cos, sin, tau
from pathlib import Path

from fontTools.pens.boundsPen import BoundsPen
from fontTools.pens.transformPen import TransformPen
from fontTools.pens.ttGlyphPen import TTGlyphPen
from fontTools.pens.recordingPen import DecomposingRecordingPen
from fontTools.ttLib import TTFont
from fontTools.ttLib.tables._c_m_a_p import CmapSubtable
from fontTools.varLib.instancer import instantiateVariableFont

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / 'win32/ui_font'
LOCAL_BUDGET = 96 * 1024
SINGLE_BASE = 0xe000
GLUE_BASE = 0xe700


def source(path, digest):
    assert hashlib.sha256(path.read_bytes()).hexdigest() == digest
    return TTFont(path, recalcTimestamp=False)


def assignments(values):
    return ''.join(','.join(hex(n) for n in values[i:i+12])+',\n' for i in range(0, len(values), 12))


def add_outline(font, order, name, pen, advance):
    assert name not in font['glyf']
    glyph = pen.glyph()
    glyph.recalcBounds(font['glyf'])
    font['glyf'][name] = glyph
    font['hmtx'][name] = (advance, getattr(glyph, 'xMin', 0))
    font['vmtx'][name] = (1000, 0)
    order.append(name)
    return name


def ring_letter(font, order, name, letter):
    # A simple legible letter in a ring, generated offline from the OFL base.
    pen = TTGlyphPen(None)
    for radius, direction in ((420, -1), (335, 1)):
        points = [(round(500+radius*cos(i*direction*tau/24)), round(335+radius*sin(i*direction*tau/24)))
                  for i in range(24)]
        pen.moveTo(points[0])
        for point in points[1:]:
            pen.lineTo(point)
        pen.closePath()
    glyphs = font.getGlyphSet()
    bounds = BoundsPen(glyphs)
    glyphs[letter].draw(bounds)
    l,b,r,t = bounds.bounds
    scale = min(480/(r-l), 506/(t-b))
    shape = DecomposingRecordingPen(glyphs)
    glyphs[letter].draw(shape)
    shape.replay(TransformPen(pen, (scale,0,0,scale,500-scale*(l+r)/2,335-scale*(b+t)/2)))
    return add_outline(font, order, name, pen, 1000)


def bake(base_path, emoji_path, out):
    base = source(base_path, 'ee6d84a3611493f2b39c514f772afbb7a635dbae3013e2ac5c50094d48e31eaa')
    emoji = source(emoji_path, 'de6c18832938afc99caf132b39d6a30a19bac7f2e812e28db2535b4608d27551')
    instantiateVariableFont(emoji, {'wght': 400}, inplace=True)
    glyphs = emoji.getGlyphSet()
    bm = base.getBestCmap().copy()
    mapping = emoji.getBestCmap()
    order = list(base.getGlyphOrder())
    full = dict(bm)
    outlines = {}
    circled = {cp: (ord('A') if cp<0x24d0 else ord('a')) + (cp-(0x24b6 if cp<0x24d0 else 0x24d0))
               for cp in range(0x24b6,0x24ea)}
    # Preserve the old single-scalar aliases, append new character mappings.
    codes = sorted(c for c in mapping if c not in bm and
                   (0x2000 <= c < 0x3300 or 0x1f000 <= c <= 0x1faff) and c != 0x200d)
    old = list(codes)
    shared_emoji = {c for c in mapping if c in bm and 0x2000<=c<0x3300 and c!=0x200d}
    additions = sorted(({0x2027,*circled}|shared_emoji)-set(codes))
    aliases = {cp:SINGLE_BASE+i for i,cp in enumerate(old+additions)}
    assert not any(SINGLE_BASE <= c <= GLUE_BASE+1 for c in bm)

    def emoji_glyph(original):
        if original not in outlines:
            name = f'tbE{len(outlines):04X}'
            width = max(emoji['hmtx'][original][0],emoji['head'].unitsPerEm)
            scale = base['head'].unitsPerEm / width
            pen = TTGlyphPen(None)
            shape = DecomposingRecordingPen(glyphs)
            glyphs[original].draw(shape)
            shape.replay(TransformPen(pen,(scale,0,0,scale,0,0)))
            outlines[original] = add_outline(base,order,name,pen,1000)
        return outlines[original]

    # Append outlines in stable order; the BMP aliases are independent of glyph IDs.
    for cp in old+additions:
        if cp in bm:
            name=bm[cp]
        elif cp in circled:
            name=ring_letter(base,order,f'tbCircle{cp:04X}',bm[circled[cp]])
        else:
            name=emoji_glyph(mapping[cp])
        bm[aliases[cp]] = name
        if cp <= 0xffff:
            bm[cp] = name
        full[cp] = name

    bm[GLUE_BASE] = bm[0x20]
    bm[GLUE_BASE+1] = add_outline(base,order,'tbNarrowGlue',TTGlyphPen(None),200)
    # The normal Unicode path retains its Unicode code points.
    bm[0xa0] = bm[GLUE_BASE]
    bm[0x202f] = bm[GLUE_BASE+1]
    ligatures = {}
    for lookup in emoji['GSUB'].table.LookupList.Lookup:
        for sub in lookup.SubTable:
            sub = getattr(sub,'ExtSubTable',sub)
            for initial, items in getattr(sub,'ligatures',{}).items():
                for item in items:
                    ligatures.setdefault((initial,*item.Component),item.LigGlyph)
    sequential = SINGLE_BASE + len(aliases)

    def slot(name):
        nonlocal sequential
        assert sequential < GLUE_BASE
        index=sequential
        bm[index]=emoji_glyph(name)
        sequential+=1
        return index

    keys = [slot(ligatures[(mapping[ord(c)],mapping[0x20e3])]) for c in '#*0123456789']
    ri = [mapping[i] for i in range(0x1f1e6,0x1f200)]
    flags = [slot(ligatures[(a,b)]) if (a,b) in ligatures else 0 for a in ri for b in ri]
    tags = [slot(ligatures[(mapping[0x1f3f4],*(mapping[0xe0000+ord(c)] for c in code),mapping[0xe007f])])
            for code in ('gbeng','gbsct','gbwls')]
    assert sum(bool(i) for i in flags)==258 and len(keys)==12 and len(tags)==3
    # Even a glyph already present in the base face can be lost in CP936.
    # Append these after the sequence slots so all older aliases stay stable.
    for cp in (0xa9, 0xae, 0xb6):
        assert sequential < GLUE_BASE
        bm[sequential] = bm[cp]
        aliases[cp] = sequential
        sequential += 1
    codes = sorted(aliases)
    full.update(bm)
    base.setGlyphOrder(order)
    for table in base['cmap'].tables:
        table.cmap = bm
    table = CmapSubtable.newSubtable(12)
    table.platformID, table.platEncID, table.language, table.cmap = 3, 10, 0, full
    base['cmap'].tables.append(table)
    for nid in (1, 2, 3, 4, 6, 16, 17):
        base['name'].removeNames(nameID=nid)
        value = 'Regular' if nid in (2, 17) else 'TimeBridgeReader-Regular' if nid in (3, 6) else 'TimeBridge Reader'
        base['name'].setName(value,nid,3,1,0x409)
    out.mkdir(parents=True,exist_ok=True)
    dest=out/'reader-font.ttf'
    base.save(dest)
    assert dest.stat().st_size <= 3255272 + LOCAL_BUDGET, dest.stat().st_size
    # Unicode scalars and aliases are in separate arrays, for a compact search.
    (out/'emoji_codes.inc').write_text('/* Generated by demo/bake_emoji_font.py. */\n'
        'static const uint32_t scalars[]={\n'+assignments(codes)+'};\n'
        'static const uint16_t aliases[]={\n'+assignments([aliases[c] for c in codes])+'};\n'
        'static const uint16_t keycaps[]={\n'+assignments(keys)+'};\n'
        'static const uint16_t regions[]={\n'+assignments(flags)+'};\n'
        'static const uint16_t tagged[]={\n'+assignments(tags)+'};\n',encoding='ascii')
    print(f'{len(codes)} scalar aliases, {sequential-SINGLE_BASE-len(codes)} sequence aliases, {dest.stat().st_size:,} font bytes')


if __name__ == '__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('base',type=Path)
    p.add_argument('emoji',type=Path)
    p.add_argument('--output',type=Path,default=OUT)
    a=p.parse_args()
    bake(a.base,a.emoji,a.output)
