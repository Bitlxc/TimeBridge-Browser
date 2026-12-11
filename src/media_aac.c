#include "media_aac.h"
#include <faad3.h>
#include <string.h>

int tb_aac_open(TbAacDecoder *d, const TbFmp4Track *t, const uint8_t *asc, uint32_t n,
                uint8_t *wrap, uint32_t capacity) {
  faad_decoder *codec = NULL;
  faad_library_info lib = {0};
  faad_stream_info info = {0};
  faad_config cfg;
  if (!d || d->codec || !t || !asc || n < 2 || n > 64 || !wrap || !capacity ||
      capacity > TB_AAC_PACKET_MAX || t->codec != TB_BMFF_TYPE('m','p','4','a') ||
      t->audio_object_type != 2 || !t->track_id || t->timescale != t->sample_rate ||
      t->sample_rate < 8000 || t->sample_rate > 96000 || !t->channels || t->channels > 2)
    return 0;
  memset(d, 0, sizeof(*d));
  lib.struct_size = sizeof(lib);
  if (faad_get_library_info(&lib) != FAAD_OK || lib.flags || lib.max_channels != 2 ||
      faad_config_init(&cfg, sizeof(cfg)) != FAAD_OK) return 0;
  cfg.stream_format = FAAD_STREAM_RAW;
  cfg.output_format = FAAD_OUTPUT_16BIT;
  d->error = faad_decoder_open(&cfg, asc, n, &codec);
  if (d->error != FAAD_OK || !codec) return 0;
  info.struct_size = sizeof(info);
  if (faad_decoder_get_info(codec, &info) != FAAD_OK || info.object_type != FAAD_OBJ_LC ||
      info.decoder_delay || info.sample_rate != t->sample_rate || info.channels != t->channels ||
      info.frame_samples != TB_AAC_FRAMES || info.max_output_bytes != TB_AAC_FRAMES * 2u * t->channels) {
    (void)faad_decoder_close(&codec);
    return 0;
  }
  d->codec = codec; d->wrap = wrap; d->wrap_capacity = capacity;
  d->track_id = t->track_id; d->rate = t->sample_rate; d->channels = t->channels;
  return 1;
}

int tb_aac_decode(TbAacDecoder *d, const TbMediaQueueView *v, int16_t *pcm) {
  const uint8_t *compressed;
  uint32_t consumed, bytes, flags, cap;
  if (!d || !d->codec || !pcm || !v || v->track_id != d->track_id || v->timescale != d->rate ||
      !v->first || !v->first_size || v->first_size > v->size || v->size > TB_AAC_PACKET_MAX ||
      v->second_size != v->size - v->first_size || (v->second_size && (!v->second || v->size > d->wrap_capacity)))
    return 0;
  compressed = v->first;
  if (v->second_size) {
    memcpy(d->wrap, v->first, v->first_size);
    memcpy(d->wrap + v->first_size, v->second, v->second_size);
    compressed = d->wrap;
    if (v->size > d->peak_wrap) d->peak_wrap = v->size;
  }
  cap = TB_AAC_FRAMES * 2u * d->channels;
  d->error = faad_decode_frame(d->codec, compressed, v->size, &consumed, pcm, cap, &bytes, &flags);
  if (d->error != FAAD_OK || consumed != v->size || bytes != cap ||
      flags != (d->packets ? 0u : FAAD_FRAME_FORMAT_CHANGED)) return 0;
  ++d->packets;
  return 1;
}

int tb_aac_close(TbAacDecoder *d) {
  faad_decoder *codec;
  if (!d) return 0;
  codec = d->codec;
  if (codec && faad_decoder_close(&codec) != FAAD_OK) return 0;
  memset(d, 0, sizeof(*d));
  return 1;
}
