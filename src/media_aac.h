#ifndef TB_MEDIA_AAC_H
#define TB_MEDIA_AAC_H
#include "media_queue.h"
#define TB_AAC_FRAMES 1024u
#define TB_AAC_PACKET_MAX 8192u

typedef struct {
  void *codec;
  uint8_t *wrap;
  uint32_t wrap_capacity, track_id, rate, channels, packets, peak_wrap;
  int error;
} TbAacDecoder;

/* Backend for the optional pinned FAAD probe/build. Supply reusable scratch
 * for a wrapped packet; contiguous input is not copied by this adapter. */
int tb_aac_open(TbAacDecoder *, const TbFmp4Track *, const uint8_t *asc, uint32_t,
                uint8_t *wrap, uint32_t wrap_capacity);
int tb_aac_decode(TbAacDecoder *, const TbMediaQueueView *, int16_t *pcm);
int tb_aac_close(TbAacDecoder *);
#endif
