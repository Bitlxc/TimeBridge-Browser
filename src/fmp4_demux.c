#include "fmp4_demux.h"
#include <limits.h>
#include <string.h>
#define BOX(a, b, c, d) TB_BMFF_TYPE(a, b, c, d)
typedef struct TbRange {
  uint32_t start, end;
} TbRange;
static uint32_t u32(const uint8_t *p) {
  return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
         ((uint32_t)p[2] << 8) | p[3];
}
static uint64_t u64(const uint8_t *p) {
  return ((uint64_t)u32(p) << 32) | u32(p + 4);
}
static int payload(const uint8_t *d, uint32_t n, const TbBmffBox *b,
                   const uint8_t **p, uint32_t *z) {
  if (b->payload_offset > n || b->payload_size > n - b->payload_offset)
    return 0;
  *p = d + b->payload_offset;
  *z = b->payload_size;
  return 1;
}
static int children(const uint8_t *d, const TbBmffBox *b, TbBmffCursor *c) {
  return tb_bmff_cursor_init(c, d + b->payload_offset, b->payload_size);
}
static int find_child(const uint8_t *d, const TbBmffBox *par, uint32_t type,
                      TbBmffBox *out) {
  TbBmffCursor c;
  TbBmffBox b;
  int r;
  if (!children(d, par, &c))
    return -1;
  while ((r = tb_bmff_next(&c, &b)) == TB_BMFF_BOX)
    if (b.type == type) {
      *out = b;
      out->offset += par->payload_offset;
      out->payload_offset += par->payload_offset;
      out->end_offset += par->payload_offset;
      return 1;
    }
  return r == TB_BMFF_END ? 0 : -1;
}
/* The open-ended edit used by fragmented streams can preserve timestamps
 * exactly. Everything that actually shifts, trims or rescales stays flagged. */
static int identity_edit(const uint8_t *d, uint32_t n, const TbBmffBox *edts) {
  TbBmffBox elst;
  const uint8_t *p;
  uint32_t size;
  if (find_child(d, edts, BOX('e', 'l', 's', 't'), &elst) != 1 ||
      elst.offset != edts->payload_offset || elst.end_offset - elst.offset != edts->payload_size ||
      !payload(d, n, &elst, &p, &size) || size < 8 || u32(p + 4) != 1)
    return 0;
  if (size == 20 && u32(p) == 0)
    return !u32(p + 8) && !u32(p + 12) && u32(p + 16) == 0x00010000u;
  if (size == 28 && u32(p) == 0x01000000u)
    return !u64(p + 8) && !u64(p + 16) && u32(p + 24) == 0x00010000u;
  return 0;
}

static int track_has_edits(const uint8_t *d, uint32_t n, const TbBmffBox *trak) {
  TbBmffBox b;
  TbBmffCursor c;
  int r, seen = 0, edited = 0;
  if (!children(d, trak, &c)) return -1;
  while ((r = tb_bmff_next(&c, &b)) == TB_BMFF_BOX) {
    if (b.type != BOX('e', 'd', 't', 's')) continue;
    if (seen++) return 1;
    b.payload_offset += trak->payload_offset;
    edited = !identity_edit(d, n, &b);
  }
  return r == TB_BMFF_END ? edited : -1;
}

static uint16_t u16(const uint8_t *p) {
  return (uint16_t)(((uint16_t)p[0] << 8) | p[1]);
}
int tb_fmp4_avcc_tail_supported(const uint8_t *data, uint32_t size, uint32_t offset) {
  if (offset == size)
    return 1;
  if (offset > size || offset < 7 || size - offset != 4 || data[1] != 100)
    return 0;
  const uint8_t *tail = data + offset;
  return (tail[0] == 0xfcu || tail[0] == 0xfdu) && tail[1] == 0xf8u && tail[2] == 0xf8u && !tail[3];
}
static int parse_avcc(const uint8_t *p, uint32_t n, uint8_t *length_size) {
  uint32_t pos = 6, i, count;
  uint8_t size;
  if (n < 7 || n > 65536u || p[0] != 1 || (p[4] & 0xfcu) != 0xfcu ||
      (p[5] & 0xe0u) != 0xe0u)
    return 0;
  size = (uint8_t)((p[4] & 3u) + 1u);
  if (size == 3)
    return 0;
  count = p[5] & 0x1fu;
  if (!count)
    return 0;
  for (i = 0; i < count; ++i) {
    uint32_t nal_size;
    if (n - pos < 2)
      return 0;
    nal_size = u16(p + pos);
    pos += 2;
    if (!nal_size || nal_size > n - pos || (p[pos] & 0x1fu) != 7u)
      return 0;
    pos += nal_size;
  }
  if (pos >= n)
    return 0;
  count = p[pos++];
  if (!count)
    return 0;
  for (i = 0; i < count; ++i) {
    uint32_t nal_size;
    if (n - pos < 2)
      return 0;
    nal_size = u16(p + pos);
    pos += 2;
    if (!nal_size || nal_size > n - pos || (p[pos] & 0x1fu) != 8u)
      return 0;
    pos += nal_size;
  }
  if (!tb_fmp4_avcc_tail_supported(p, n, pos))
    return 0;
  *length_size = size;
  return 1;
}
static int parse_avc1_entry(const uint8_t *d, uint32_t n,
                            const TbBmffBox *entry, TbFmp4Track *track) {
  TbBmffCursor c;
  TbBmffBox box;
  const uint8_t *p;
  uint32_t size;
  int found = 0, r;
  if (!payload(d, n, entry, &p, &size) || size < 78)
    return 0;
  track->width = u16(p + 24);
  track->height = u16(p + 26);
  if (!track->width || !track->height ||
      !tb_bmff_cursor_init(&c, p + 78, size - 78))
    return 0;
  while ((r = tb_bmff_next(&c, &box)) == TB_BMFF_BOX) {
    if (box.type == BOX('a', 'v', 'c', 'C')) {
      if (found ||
          !parse_avcc(d + entry->payload_offset + 78 + box.payload_offset,
                      box.payload_size, &track->nal_length_size))
        return 0;
      track->config_offset = entry->payload_offset + 78 + box.payload_offset;
      track->config_size = box.payload_size;
      found = 1;
    }
  }
  return r == TB_BMFF_END && found;
}
static int descriptor(const uint8_t *p, uint32_t n, uint32_t *pos, uint8_t *tag,
                      const uint8_t **body, uint32_t *body_size) {
  uint32_t length = 0, i;
  uint8_t b;
  if (*pos >= n)
    return 0;
  *tag = p[(*pos)++];
  for (i = 0; i < 4; ++i) {
    if (*pos >= n)
      return 0;
    b = p[(*pos)++];
    if (length > (UINT32_MAX >> 7))
      return 0;
    length = (length << 7) | (b & 0x7fu);
    if (!(b & 0x80u))
      break;
  }
  if (i == 4 || length > n - *pos)
    return 0;
  *body = p + *pos;
  *body_size = length;
  *pos += length;
  return 1;
}
static int read_bits(const uint8_t *p, uint32_t n, uint32_t *bit,
                     uint32_t count, uint32_t *value) {
  uint32_t v = 0, i;
  if (count > 24 || *bit > n * 8u || count > n * 8u - *bit)
    return 0;
  for (i = 0; i < count; ++i) {
    uint32_t at = *bit + i;
    v = (v << 1) | ((p[at >> 3] >> (7u - (at & 7u))) & 1u);
  }
  *bit += count;
  *value = v;
  return 1;
}
static int parse_aac_config(const uint8_t *p, uint32_t n, TbFmp4Track *t) {
  static const uint32_t rates[13] = {96000, 88200, 64000, 48000, 44100,
                                     32000, 24000, 22050, 16000, 12000,
                                     11025, 8000,  7350};
  uint32_t bit = 0, object_type, frequency_index, channels, rate;
  if (n < 2 || n > 64 || !read_bits(p, n, &bit, 5, &object_type))
    return 0;
  if (object_type == 31) {
    uint32_t escape;
    if (!read_bits(p, n, &bit, 6, &escape))
      return 0;
    object_type = 32 + escape;
  }
  if (object_type != 2 || !read_bits(p, n, &bit, 4, &frequency_index))
    return 0;
  if (frequency_index == 15) {
    if (!read_bits(p, n, &bit, 24, &rate) || rate < 8000 || rate > 96000)
      return 0;
  } else {
    if (frequency_index >= sizeof(rates) / sizeof(rates[0]))
      return 0;
    rate = rates[frequency_index];
  }
  if (!read_bits(p, n, &bit, 4, &channels) || (channels != 1 && channels != 2))
    return 0;
  t->audio_object_type = (uint8_t)object_type;
  t->sample_rate = rate;
  t->channels = (uint16_t)channels;
  t->config_size = n;
  return 1;
}
static int parse_esds(const uint8_t *d, uint32_t n, const TbBmffBox *esds,
                      TbFmp4Track *t) {
  const uint8_t *p, *es_body, *config_body, *asc;
  uint32_t size, pos = 4, es_size, config_size, asc_size, child_pos;
  uint32_t flags, optional;
  uint8_t tag;
  if (!payload(d, n, esds, &p, &size) || size < 4 || p[0] || p[1] || p[2] ||
      p[3])
    return 0;
  if (!descriptor(p, size, &pos, &tag, &es_body, &es_size) || tag != 3 ||
      pos != size || es_size < 3)
    return 0;
  flags = es_body[2];
  if (flags & 0x1fu)
    return 0;
  child_pos = 3;
  if (flags & 0x80u)
    child_pos += 2;
  if (flags & 0x40u) {
    if (child_pos >= es_size)
      return 0;
    optional = es_body[child_pos++];
    child_pos += optional;
  }
  if (flags & 0x20u)
    child_pos += 2;
  if (child_pos > es_size)
    return 0;
  while (child_pos < es_size) {
    uint32_t i;
    if (!descriptor(es_body, es_size, &child_pos, &tag, &config_body,
                    &config_size))
      return 0;
    if (tag != 4)
      continue;
    if (config_size < 13 || config_body[0] != 0x40 ||
        ((config_body[1] >> 2) & 0x3fu) != 5 || !(config_body[1] & 1u))
      return 0;
    i = 13;
    while (i < config_size) {
      uint32_t desc_pos = i;
      if (!descriptor(config_body, config_size, &desc_pos, &tag, &asc,
                      &asc_size))
        return 0;
      if (tag == 5) {
        if (!parse_aac_config(asc, asc_size, t))
          return 0;
        t->config_offset = (uint32_t)(asc - d);
        return 1;
      }
      i = desc_pos;
    }
  }
  return 0;
}
static int parse_mp4a_entry(const uint8_t *d, uint32_t n,
                            const TbBmffBox *entry, TbFmp4Track *t) {
  TbBmffCursor c;
  TbBmffBox box, esds = {0};
  const uint8_t *p;
  uint32_t size;
  int found = 0, r;
  if (!payload(d, n, entry, &p, &size) || size < 28 || u16(p + 8) != 0)
    return 0;
  t->channels = u16(p + 16);
  t->sample_rate = u32(p + 24) >> 16;
  if (!t->channels || t->channels > 2 || !t->sample_rate ||
      !tb_bmff_cursor_init(&c, p + 28, size - 28))
    return 0;
  while ((r = tb_bmff_next(&c, &box)) == TB_BMFF_BOX) {
    if (box.type != BOX('e', 's', 'd', 's'))
      continue;
    if (found)
      return 0;
    esds = box;
    esds.payload_offset += entry->payload_offset + 28;
    found = 1;
  }
  if (r != TB_BMFF_END || !found || !parse_esds(d, n, &esds, t) ||
      t->sample_rate != (u32(p + 24) >> 16) || t->channels != u16(p + 16))
    return 0;
  return 1;
}
static int parse_track(const uint8_t *d, uint32_t n, const TbBmffBox *trak,
                       TbFmp4Track *t) {
  TbBmffBox tkhd, mdia, hdlr, mdhd, minf, stbl, stsd, entry;
  TbBmffCursor c;
  const uint8_t *p;
  uint32_t z;
  int r;
  if (find_child(d, trak, BOX('t', 'k', 'h', 'd'), &tkhd) != 1 ||
      !payload(d, n, &tkhd, &p, &z) || z < 16)
    return 0;
  if (p[0] == 0)
    t->track_id = u32(p + 12);
  else if (p[0] == 1 && z >= 24)
    t->track_id = u32(p + 20);
  else
    return 0;
  r = track_has_edits(d, n, trak);
  if (r < 0) return 0;
  t->has_edits = (uint8_t)r;
  if (!t->track_id || find_child(d, trak, BOX('m', 'd', 'i', 'a'), &mdia) != 1)
    return 0;
  if (find_child(d, &mdia, BOX('h', 'd', 'l', 'r'), &hdlr) != 1 ||
      !payload(d, n, &hdlr, &p, &z) || z < 12)
    return 0;
  t->handler = u32(p + 8);
  if (find_child(d, &mdia, BOX('m', 'd', 'h', 'd'), &mdhd) != 1 ||
      !payload(d, n, &mdhd, &p, &z) || z < 20)
    return 0;
  if (p[0] == 0)
    t->timescale = u32(p + 12);
  else if (p[0] == 1 && z >= 32)
    t->timescale = u32(p + 20);
  else
    return 0;
  if (!t->timescale ||
      find_child(d, &mdia, BOX('m', 'i', 'n', 'f'), &minf) != 1 ||
      find_child(d, &minf, BOX('s', 't', 'b', 'l'), &stbl) != 1 ||
      find_child(d, &stbl, BOX('s', 't', 's', 'd'), &stsd) != 1 ||
      !payload(d, n, &stsd, &p, &z) || z < 8 || u32(p + 4) == 0 ||
      !tb_bmff_cursor_init(&c, p + 8, z - 8) ||
      tb_bmff_next(&c, &entry) != TB_BMFF_BOX)
    return 0;
  entry.offset += stsd.payload_offset + 8;
  entry.payload_offset += stsd.payload_offset + 8;
  entry.end_offset += stsd.payload_offset + 8;
  t->codec = entry.type;
  if (t->handler == BOX('v', 'i', 'd', 'e') &&
      (t->codec == BOX('a', 'v', 'c', '1') ||
       t->codec == BOX('a', 'v', 'c', '3')) &&
      !parse_avc1_entry(d, n, &entry, t))
    return 0;
  if (t->handler == BOX('s', 'o', 'u', 'n') &&
      t->codec == BOX('m', 'p', '4', 'a') && !parse_mp4a_entry(d, n, &entry, t))
    return 0;
  return 1;
}
static int apply_trex(const uint8_t *d, uint32_t n, const TbBmffBox *mvex,
                      TbFmp4Track *t, uint32_t count) {
  TbBmffCursor c;
  TbBmffBox b;
  int r;
  if (!children(d, mvex, &c))
    return 0;
  while ((r = tb_bmff_next(&c, &b)) == TB_BMFF_BOX) {
    const uint8_t *p;
    uint32_t z, id, i;
    if (b.type != BOX('t', 'r', 'e', 'x'))
      continue;
    b.payload_offset += mvex->payload_offset;
    if (!payload(d, n, &b, &p, &z) || z != 24 || p[0] != 0)
      return 0;
    id = u32(p + 4);
    for (i = 0; i < count && t[i].track_id != id; ++i) {
    }
    if (i == count)
      return 0;
    t[i].default_duration = u32(p + 12);
    t[i].default_size = u32(p + 16);
    t[i].default_flags = u32(p + 20);
  }
  return r == TB_BMFF_END;
}
int tb_fmp4_parse_init(const uint8_t *d, uint32_t n, TbFmp4Track *t,
                       uint32_t cap, uint32_t *out) {
  TbBmffCursor top, c;
  TbBmffBox b, moov = {0}, ch, mvex = {0};
  uint32_t count = 0, i;
  int r, have = 0, have_mvex = 0;
  if (out)
    *out = 0;
  if (!d || !t || !out || !cap || cap > TB_FMP4_TRACK_LIMIT ||
      !tb_bmff_cursor_init(&top, d, n))
    return 0;
  memset(t, 0, cap * sizeof(*t));
  while ((r = tb_bmff_next(&top, &b)) == TB_BMFF_BOX)
    if (b.type == BOX('m', 'o', 'o', 'v')) {
      moov = b;
      have = 1;
      break;
    }
  if (!have || !children(d, &moov, &c))
    return 0;
  while ((r = tb_bmff_next(&c, &ch)) == TB_BMFF_BOX) {
    if (ch.type == BOX('t', 'r', 'a', 'k')) {
      ch.payload_offset += moov.payload_offset;
      if (count == cap || !parse_track(d, n, &ch, &t[count]))
        return 0;
      for (i = 0; i < count; ++i)
        if (t[i].track_id == t[count].track_id)
          return 0;
      ++count;
    } else if (ch.type == BOX('m', 'v', 'e', 'x')) {
      mvex = ch;
      mvex.payload_offset += moov.payload_offset;
      have_mvex = 1;
    }
  }
  if (r != TB_BMFF_END || !count || !have_mvex ||
      !apply_trex(d, n, &mvex, t, count))
    return 0;
  *out = count;
  return 1;
}
static int parse_tfhd(const uint8_t *d, uint32_t n, const TbBmffBox *b,
                      uint64_t moof, const TbFmp4Track *tracks, uint32_t count,
                      uint32_t *id, uint64_t *base, uint32_t *dur,
                      uint32_t *size, uint32_t *sf, uint32_t *flags_out,
                      const TbFmp4Track **track) {
  const uint8_t *p;
  uint32_t z, pos = 8, flags, i;
  if (!payload(d, n, b, &p, &z) || z < 8 || p[0] != 0)
    return 0;
  flags = ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
  if (flags & ~(1u | 2u | 8u | 0x10u | 0x20u | 0x020000u))
    return 0;
  if ((flags & 1u) && (flags & 0x020000u))
    return 0;
  *flags_out = flags;
  *id = u32(p + 4);
  *dur = *size = *sf = 0;
  if (flags & 1u) {
    if (z - pos < 8)
      return 0;
    *base = u64(p + pos);
    pos += 8;
  } else if (flags & 0x020000u)
    *base = moof;
  else
    return 0;
  if (flags & 2u) {
    if (z - pos < 4 || u32(p + pos) != 1)
      return 0;
    pos += 4;
  }
  if (flags & 8u) {
    if (z - pos < 4)
      return 0;
    *dur = u32(p + pos);
    pos += 4;
  }
  if (flags & 0x10u) {
    if (z - pos < 4)
      return 0;
    *size = u32(p + pos);
    pos += 4;
  }
  if (flags & 0x20u) {
    if (z - pos < 4)
      return 0;
    *sf = u32(p + pos);
    pos += 4;
  }
  if (pos != z)
    return 0;
  for (i = 0; i < count && tracks[i].track_id != *id; ++i) {
  }
  if (i == count || !tracks[i].timescale)
    return 0;
  *track = &tracks[i];
  return 1;
}
static int in_mdat(uint32_t off, uint32_t size, const TbRange *r,
                   uint32_t count) {
  uint32_t i;
  if (!size || off > UINT32_MAX - size)
    return 0;
  for (i = 0; i < count; ++i)
    if (off >= r[i].start && off + size <= r[i].end)
      return 1;
  return 0;
}
static int parse_traf(const uint8_t *d, uint32_t n, const TbBmffBox *moof,
                      const TbBmffBox *traf, const TbFmp4Track *tracks,
                      uint32_t nt, uint64_t origin, const TbRange *mdats, uint32_t nm,
                      TbFmp4Sample *samples, uint32_t cap, uint32_t *written) {
  TbBmffCursor c;
  TbBmffBox b, tfhd = {0}, tfdt = {0};
  const uint8_t *p;
  const TbFmp4Track *track = NULL;
  uint32_t id, dd, ds, df, hflags, z, data_pos = 0;
  uint64_t base, dts;
  int got_h = 0, got_t = 0, got_run = 0, r;
  if (!children(d, traf, &c))
    return 0;
  while ((r = tb_bmff_next(&c, &b)) == TB_BMFF_BOX) {
    if (b.type == BOX('t', 'f', 'h', 'd')) {
      tfhd = b;
      tfhd.payload_offset += traf->payload_offset;
      got_h = 1;
    }
    if (b.type == BOX('t', 'f', 'd', 't')) {
      tfdt = b;
      tfdt.payload_offset += traf->payload_offset;
      got_t = 1;
    }
  }
  if (r != TB_BMFF_END || !got_h || !got_t ||
      !parse_tfhd(d, n, &tfhd, origin + moof->offset, tracks, nt, &id, &base, &dd, &ds,
                  &df, &hflags, &track) ||
      !payload(d, n, &tfdt, &p, &z))
    return 0;
  if (z < 8 || p[1] || p[2] || p[3])
    return 0;
  if (p[0] == 0 && z == 8)
    dts = u32(p + 4);
  else if (p[0] == 1 && z == 12)
    dts = u64(p + 4);
  else
    return 0;
  if (!children(d, traf, &c))
    return 0;
  while ((r = tb_bmff_next(&c, &b)) == TB_BMFF_BOX) {
    uint32_t flags, count, pos, j, off = data_pos, first_flags = 0;
    int has_offset = 0;
    if (b.type != BOX('t', 'r', 'u', 'n'))
      continue;
    b.payload_offset += traf->payload_offset;
    if (!payload(d, n, &b, &p, &z) || z < 8 || p[0] > 1)
      return 0;
    flags = ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
    if (flags & ~(1u | 4u | 0x100u | 0x200u | 0x400u | 0x800u))
      return 0;
    if ((flags & 4u) && (flags & 0x400u))
      return 0;
    count = u32(p + 4);
    pos = 8;
    if (count > cap - *written)
      return 0;
    if (flags & 1u) {
      int32_t rel;
      if (z - pos < 4)
        return 0;
      rel = (int32_t)u32(p + pos);
      pos += 4;
      uint64_t absolute;
      if ((rel < 0 && (uint64_t)(-(int64_t)rel) > base) ||
          (rel > 0 && base > UINT64_MAX - (uint32_t)rel))
        return 0;
      absolute = rel < 0 ? base - (uint64_t)(-(int64_t)rel)
                         : base + (uint32_t)rel;
      if (absolute < origin || absolute - origin > n)
        return 0;
      off = (uint32_t)(absolute - origin);
      has_offset = 1;
    }
    if (!got_run && !has_offset)
      return 0;
    if (flags & 4u) {
      if (z - pos < 4)
        return 0;
      first_flags = u32(p + pos);
      pos += 4;
    }
    for (j = 0; j < count; ++j) {
      uint32_t dur = (hflags & 8u) ? dd : track->default_duration,
               bytes = (hflags & 0x10u) ? ds : track->default_size,
               sf = (hflags & 0x20u) ? df : track->default_flags;
      int64_t cto = 0;
      TbFmp4Sample *s;
      if (flags & 0x100u) {
        if (z - pos < 4)
          return 0;
        dur = u32(p + pos);
        pos += 4;
      }
      if (flags & 0x200u) {
        if (z - pos < 4)
          return 0;
        bytes = u32(p + pos);
        pos += 4;
      }
      if (flags & 0x400u) {
        if (z - pos < 4)
          return 0;
        sf = u32(p + pos);
        pos += 4;
      } else if (j == 0 && (flags & 4u))
        sf = first_flags;
      if (flags & 0x800u) {
        uint32_t raw;
        if (z - pos < 4)
          return 0;
        raw = u32(p + pos);
        pos += 4;
        cto = p[0] == 1 ? (int32_t)raw : (int64_t)raw;
      }
      if (!dur || !bytes || dts > INT64_MAX ||
          !in_mdat(off, bytes, mdats, nm) ||
          (cto < 0 && (uint64_t)(-cto) > dts) ||
          (cto > 0 && dts > (uint64_t)INT64_MAX - (uint64_t)cto) ||
          dts > UINT64_MAX - dur)
        return 0;
      s = &samples[(*written)++];
      s->track_id = id;
      s->offset = off;
      s->size = bytes;
      s->duration = dur;
      s->flags = sf;
      s->timescale = track->timescale;
      s->dts = dts;
      s->pts = (int64_t)dts + cto;
      off += bytes;
      dts += dur;
    }
    if (pos != z)
      return 0;
    data_pos = off;
    got_run = 1;
  }
  return r == TB_BMFF_END && got_run;
}
static int sample_before(const TbFmp4Sample *a, const TbFmp4Sample *b) {
  uint64_t aq = a->dts / a->timescale, bq = b->dts / b->timescale;
  uint64_t ar, br, left, right;
  if (aq != bq)
    return aq < bq;
  ar = a->dts % a->timescale;
  br = b->dts % b->timescale;
  left = ar * b->timescale;
  right = br * a->timescale;
  if (left != right)
    return left < right;
  return a->track_id < b->track_id;
}
static void sift_samples(TbFmp4Sample *s, uint32_t root, uint32_t end) {
  for (;;) {
    uint32_t child = root * 2u + 1u;
    TbFmp4Sample temp;
    if (child >= end)
      return;
    if (child + 1u < end && sample_before(&s[child], &s[child + 1u]))
      ++child;
    if (!sample_before(&s[root], &s[child]))
      return;
    temp = s[root];
    s[root] = s[child];
    s[child] = temp;
    root = child;
  }
}
static void sort_samples(TbFmp4Sample *s, uint32_t count) {
  uint32_t i, end;
  TbFmp4Sample temp;
  for (i = count / 2u; i > 0; --i)
    sift_samples(s, i - 1u, count);
  for (end = count; end > 1u; --end) {
    temp = s[0];
    s[0] = s[end - 1u];
    s[end - 1u] = temp;
    sift_samples(s, 0, end - 1u);
  }
}
int tb_fmp4_parse_fragment_at(const uint8_t *d, uint32_t n, uint64_t origin,
                              const TbFmp4Track *tracks, uint32_t nt,
                           TbFmp4Sample *samples, uint32_t cap, uint32_t *out) {
  TbBmffCursor top, c;
  TbBmffBox b, moof = {0}, ch;
  TbRange ranges[TB_FMP4_MDAT_LIMIT];
  uint32_t nr = 0, written = 0;
  int have = 0, r;
  if (out)
    *out = 0;
  if (!d || !tracks || !nt || nt > TB_FMP4_TRACK_LIMIT || !samples || !cap ||
      cap > TB_FMP4_SAMPLE_LIMIT || !out || origin > UINT64_MAX - n ||
      !tb_bmff_cursor_init(&top, d, n))
    return 0;
  while ((r = tb_bmff_next(&top, &b)) == TB_BMFF_BOX) {
    if (b.type == BOX('m', 'o', 'o', 'f')) {
      if (have)
        return 0;
      moof = b;
      have = 1;
    } else if (b.type == BOX('m', 'd', 'a', 't')) {
      if (nr == TB_FMP4_MDAT_LIMIT)
        return 0;
      ranges[nr].start = b.payload_offset;
      ranges[nr++].end = b.end_offset;
    }
  }
  if (r != TB_BMFF_END || !have || !nr || !children(d, &moof, &c))
    return 0;
  while ((r = tb_bmff_next(&c, &ch)) == TB_BMFF_BOX)
    if (ch.type == BOX('t', 'r', 'a', 'f')) {
      ch.payload_offset += moof.payload_offset;
      if (!parse_traf(d, n, &moof, &ch, tracks, nt, origin, ranges, nr, samples, cap,
                      &written))
        return 0;
    }
  if (r != TB_BMFF_END || !written)
    return 0;
  sort_samples(samples, written);
  *out = written;
  return 1;
}

int tb_fmp4_parse_fragment(const uint8_t *d, uint32_t n,
                           const TbFmp4Track *tracks, uint32_t nt,
                           TbFmp4Sample *samples, uint32_t cap, uint32_t *out) {
  return tb_fmp4_parse_fragment_at(d, n, 0, tracks, nt, samples, cap, out);
}
