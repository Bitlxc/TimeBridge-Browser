#include "media_session.h"
#include <string.h>

#define TYPE(a, b, c, d) TB_BMFF_TYPE(a, b, c, d)

static TbMediaSessionResult map_result(TbMediaQueueResult r) {
  if (r == TB_MEDIA_QUEUE_OK)
    return TB_MEDIA_SESSION_OK;
  if (r == TB_MEDIA_QUEUE_FULL)
    return TB_MEDIA_SESSION_FULL;
  if (r == TB_MEDIA_QUEUE_DISCONTINUITY)
    return TB_MEDIA_SESSION_DISCONTINUITY;
  if (r == TB_MEDIA_QUEUE_LIMIT)
    return TB_MEDIA_SESSION_LIMIT;
  return TB_MEDIA_SESSION_INVALID;
}

static int init_tracks(TbMediaSession *s, const TbMediaSessionConfig *config,
                       uint32_t track_count) {
  TbMediaQueueConfig queues[2];
  uint32_t i, video = 2, audio = 2;
  uint64_t total;
  if (!s)
    return 0;
  memset(s, 0, sizeof(*s));
  if (!config || !config->pool || (track_count != 1 && track_count != 2) ||
      (config->pool_bytes != TB_MEDIA_SESSION_POOL_MIN &&
       config->pool_bytes != TB_MEDIA_SESSION_POOL_MAX))
    return 0;
  total = (uint64_t)config->track_bytes[0] + config->track_bytes[1];
  if (total != config->pool_bytes)
    return 0;
  for (i = 0; i < track_count; ++i) {
    const TbFmp4Track *t = &config->tracks[i];
    if (!t->track_id || !t->timescale || !config->track_bytes[i] ||
        !config->track_max_bytes[i] ||
        config->track_max_bytes[i] > config->track_bytes[i] ||
        !config->track_max_duration_us[i] || !config->items[i] ||
        !config->item_capacity[i] ||
        config->item_capacity[i] > TB_FMP4_SAMPLE_LIMIT)
      return 0;
    if (t->handler == TYPE('v', 'i', 'd', 'e') &&
        t->codec == TYPE('a', 'v', 'c', '1') && video == 2)
      video = i;
    else if (t->handler == TYPE('s', 'o', 'u', 'n') &&
             t->codec == TYPE('m', 'p', '4', 'a') &&
             t->audio_object_type == 2 && audio == 2)
      audio = i;
    else
      return 0;
    queues[i].track_id = t->track_id;
    queues[i].timescale = t->timescale;
    queues[i].storage_bytes = config->track_bytes[i];
    queues[i].item_capacity = config->item_capacity[i];
    queues[i].max_bytes = config->track_max_bytes[i];
    queues[i].max_duration_us = config->track_max_duration_us[i];
    queues[i].items = config->items[i];
  }
  if (video >= track_count) return 0;
  if (track_count == 2) {
    if (audio >= track_count ||
        !tb_media_queue_init_pair(s->queues, config->pool, config->pool_bytes, queues))
      return 0;
  } else {
    const TbMediaQueueConfig *q = &queues[0];
    /* Keep the existing video byte and descriptor budgets. The spare audio
     * partition is not queued, and no additional working storage is needed. */
    if (!tb_media_queue_init(&s->queues[0], q->track_id, q->timescale, config->pool,
                             q->storage_bytes, q->items, q->item_capacity,
                             q->max_bytes, q->max_duration_us)) return 0;
  }
  for (i = 0; i < track_count; ++i)
    s->high_bytes[i] = (queues[i].max_bytes * TB_MEDIA_SESSION_HIGH_BYTES_PERCENT +
                        99u) / 100u;
  s->refilling = 1;
  s->video_track_id = config->tracks[video].track_id;
  if (track_count == 2) s->audio_track_id = config->tracks[audio].track_id;
  return 1;
}

int tb_media_session_init(TbMediaSession *s, const TbMediaSessionConfig *config) {
  return init_tracks(s, config, 2);
}

int tb_media_session_init_tracks(TbMediaSession *s, const TbMediaSessionConfig *storage,
                                 const TbFmp4Track *tracks, uint32_t track_count) {
  TbMediaSessionConfig config;
  if (!storage || !tracks || (track_count != 1 && track_count != 2)) return 0;
  config = *storage;
  memcpy(config.tracks, tracks, track_count * sizeof(*tracks));
  return init_tracks(s, &config, track_count);
}

TbMediaSessionResult tb_media_session_enqueue_fragment(
    TbMediaSession *s, const uint8_t *source, uint32_t source_size,
    const TbFmp4Sample *samples, uint32_t count) {
  if (!s || !s->video_track_id || s->eof)
    return TB_MEDIA_SESSION_INVALID;
  if (!s->audio_track_id)
    return map_result(tb_media_queue_enqueue(&s->queues[0], source, source_size, samples, count));
  return map_result(tb_media_queue_enqueue_pair(s->queues, source, source_size,
                                                samples, count));
}

int tb_media_session_ready(const TbMediaSession *s) {
  uint32_t i, track_count;
  if (!s || !s->video_track_id) return 0;
  track_count = s->audio_track_id ? 2u : 1u;
  for (i = 0; i < track_count; ++i)
    if (!s->queues[i].item_count || (!s->eof &&
        tb_media_queue_duration_us(&s->queues[i]) < TB_MEDIA_SESSION_START_US)) return 0;
  return 1;
}

TbMediaSessionInput tb_media_session_input(TbMediaSession *s, int playing) {
  int low = 0, high = 0, startup_ready = 1;
  uint32_t i, track_count;
  if (!s || !s->video_track_id || s->eof)
    return TB_MEDIA_INPUT_STOP;
  track_count = s->audio_track_id ? 2u : 1u;
  for (i = 0; i < track_count; ++i) {
    const TbMediaQueue *q = &s->queues[i];
    uint64_t duration = tb_media_queue_duration_us(q);
    low |= duration < TB_MEDIA_SESSION_LOW_US;
    startup_ready &= duration >= TB_MEDIA_SESSION_START_US;
    high |= duration >= TB_MEDIA_SESSION_HIGH_US ||
            duration >= q->max_duration_us ||
            q->bytes_used >= s->high_bytes[i] ||
            q->item_count == q->item_capacity;
  }
  if (high) {
    s->refilling = 0;
    if (!playing && !startup_ready)
      return TB_MEDIA_INPUT_START_BLOCKED;
    return TB_MEDIA_INPUT_WAIT;
  }
  if (!playing)
    return TB_MEDIA_INPUT_READ;
  if (low)
    s->refilling = 1;
  return s->refilling ? TB_MEDIA_INPUT_READ : TB_MEDIA_INPUT_WAIT;
}

void tb_media_session_mark_eof(TbMediaSession *s) {
  if (s)
    s->eof = 1;
}

void tb_media_session_reset(TbMediaSession *s) {
  if (!s)
    return;
  tb_media_queue_reset(&s->queues[0]);
  tb_media_queue_reset(&s->queues[1]);
  s->eof = 0;
  s->refilling = 1;
}
