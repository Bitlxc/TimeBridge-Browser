"""Shared row and TBM1 sprite encoders for static and online pages."""
import struct
from itertools import groupby


def pack_row(row):
    # Two opcode bits and a 1..63 pixel length. Zero ends the row, so trailing
    # transparent pixels occupy no bytes. Literal packets keep glyph edges dense.
    out, literals = bytearray(), bytearray()
    def flush():
        for start in range(0, len(literals), 63):
            chunk = literals[start:start+63]
            out.append(128 + len(chunk)); out.extend(chunk)
        literals.clear()
    for value, values in groupby(row.rstrip(b'\0')):
        n = sum(1 for _ in values)
        if n < 4:
            literals.extend(bytes([value]) * n)
            continue
        flush()
        while n:
            size = min(63, n)
            out.append((64 if value else 0) + size)
            if value: out.append(value)
            n -= size
    flush()
    out.append(0)
    return bytes(out)


def mask_asset(mask):
    stream = bytearray()
    offsets, seen = [], {}
    pixels = mask.tobytes()
    for y in range(mask.height):
        row = pixels[y*mask.width:(y+1)*mask.width]
        if row not in seen:
            seen[row] = len(stream)
            stream.extend(pack_row(row))
        offsets.append(seen[row])
    if 8 + 2*len(offsets) + len(stream) > 65535:
        raise ValueError('Split this raster slot into smaller sprites')
    return struct.pack('<4sHH', b'TBM1', *mask.size) + struct.pack(f'<{len(offsets)}H', *offsets) + stream


