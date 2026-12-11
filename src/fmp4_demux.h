#ifndef TB_FMP4_DEMUX_H
#define TB_FMP4_DEMUX_H
#include "isobmff.h"
#include <stdint.h>
#define TB_FMP4_TRACK_LIMIT 8u
#define TB_FMP4_MDAT_LIMIT 16u
#define TB_FMP4_SAMPLE_LIMIT 1024u

/* Parses one init segment and one fragment in a contiguous <=4 GiB buffer.
 * AVC and AAC configuration is referenced by offset into the init buffer;
 * callers retain that buffer while the decoder uses it. Returned samples are
 * sorted by exact decode time; dts/pts/duration remain in each sample's
 * timescale. Fragment data offsets must be explicit. No allocation.
 */
typedef struct TbFmp4Track {
  uint32_t track_id, handler, codec, timescale;
  uint32_t default_duration, default_size, default_flags;
  uint32_t config_offset, config_size;
  uint32_t sample_rate;
  uint16_t width, height;
  uint16_t channels;
  uint8_t nal_length_size;
  uint8_t audio_object_type;
  uint8_t has_edits; /* requires a timeline transform or has unsupported syntax */
} TbFmp4Track;
typedef struct TbFmp4Sample {
  uint32_t track_id, offset, size, duration, flags, timescale;
  uint64_t dts;
  int64_t pts;
} TbFmp4Sample;
/* Check bytes following the PPS list. 8-bit High profile can carry
 * a redundant chroma hint and no sequence parameter set extensions. */
int tb_fmp4_avcc_tail_supported(const uint8_t *data, uint32_t size, uint32_t offset);
int tb_fmp4_parse_init(const uint8_t *, uint32_t, TbFmp4Track *, uint32_t,
                       uint32_t *);
/* origin is the absolute file offset of buffer byte 0. Samples retain
 * buffer-relative offsets. Use origin 0 for standalone media segments. */
int tb_fmp4_parse_fragment_at(const uint8_t *, uint32_t, uint64_t,
                              const TbFmp4Track *, uint32_t, TbFmp4Sample *,
                              uint32_t, uint32_t *);
int tb_fmp4_parse_fragment(const uint8_t *, uint32_t, const TbFmp4Track *,
                           uint32_t, TbFmp4Sample *, uint32_t, uint32_t *);
#endif
