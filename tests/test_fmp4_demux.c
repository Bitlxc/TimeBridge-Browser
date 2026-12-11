#include "../src/fmp4_demux.h"
#include "../src/media_queue.h"
#include "../src/media_session.h"
#include <stdio.h>
#include <string.h>

#define CHECK(x)                                                               \
  do {                                                                         \
    if (!(x)) {                                                                \
      fprintf(stderr, "FAIL %u: %s\n", (unsigned)__LINE__, #x);                \
      return 1;                                                                \
    }                                                                          \
  } while (0)
#define TYPE(a, b, c, d) TB_BMFF_TYPE(a, b, c, d)

static uint8_t init_data[2048], frag_data[256];
static uint8_t session_pool[TB_MEDIA_SESSION_POOL_MIN];
static uint8_t session_fragment[256];
static TbMediaQueueItem session_items[2][128];
static TbFmp4Sample session_samples[96];
static uint32_t init_len, frag_len, offset_field, tfdt_flags_offset;
static uint32_t audio_entry_offset, audio_esds_offset, audio_asc_offset;
static uint32_t audio_offset_field;

static void put32(uint8_t *p, uint32_t v) {
  p[0] = (uint8_t)(v >> 24);
  p[1] = (uint8_t)(v >> 16);
  p[2] = (uint8_t)(v >> 8);
  p[3] = (uint8_t)v;
}
static void put16(uint8_t *p, uint16_t v) {
  p[0] = (uint8_t)(v >> 8);
  p[1] = (uint8_t)v;
}
static uint32_t box(uint8_t *p, uint32_t at, uint32_t type) {
  put32(p + at, 0);
  put32(p + at + 4, type);
  return at + 8;
}
static uint32_t end_box(uint8_t *p, uint32_t start, uint32_t end) {
  put32(p + start, end - start);
  return end;
}
static uint32_t leaf(uint8_t *p, uint32_t at, uint32_t type,
                     const uint8_t *data, uint32_t n) {
  uint32_t q = box(p, at, type);
  if (n)
    memcpy(p + q, data, n);
  return end_box(p, at, q + n);
}
static uint32_t append_audio_track(uint32_t pos) {
  uint32_t trak, mdia, minf, stbl, stsd, entry, esds;
  uint8_t d[32], sample[28];
  static const uint8_t descriptors[] = {
      0x00, 0x00, 0x00, 0x00, 0x03, 0x19, 0x00, 0x08, 0x00, 0x04, 0x11,
      0x40, 0x15, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
      0x00, 0x00, 0x05, 0x02, 0x12, 0x10, 0x06, 0x01, 0x02};
  trak = pos;
  pos = box(init_data, pos, TYPE('t', 'r', 'a', 'k'));
  memset(d, 0, sizeof(d));
  put32(d + 12, 8);
  pos = leaf(init_data, pos, TYPE('t', 'k', 'h', 'd'), d, 20);
  mdia = pos;
  pos = box(init_data, pos, TYPE('m', 'd', 'i', 'a'));
  memset(d, 0, sizeof(d));
  put32(d + 8, TYPE('s', 'o', 'u', 'n'));
  pos = leaf(init_data, pos, TYPE('h', 'd', 'l', 'r'), d, 12);
  memset(d, 0, sizeof(d));
  put32(d + 12, 44100);
  pos = leaf(init_data, pos, TYPE('m', 'd', 'h', 'd'), d, 20);
  minf = pos;
  pos = box(init_data, pos, TYPE('m', 'i', 'n', 'f'));
  stbl = pos;
  pos = box(init_data, pos, TYPE('s', 't', 'b', 'l'));
  stsd = pos;
  pos = box(init_data, pos, TYPE('s', 't', 's', 'd'));
  memset(d, 0, 8);
  put32(d + 4, 1);
  memcpy(init_data + pos, d, 8);
  pos += 8;
  entry = pos;
  audio_entry_offset = pos;
  pos = box(init_data, pos, TYPE('m', 'p', '4', 'a'));
  memset(sample, 0, sizeof(sample));
  put16(sample + 6, 1);
  put16(sample + 16, 2);
  put16(sample + 18, 16);
  put32(sample + 24, 44100u << 16);
  memcpy(init_data + pos, sample, sizeof(sample));
  pos += sizeof(sample);
  esds = pos;
  audio_esds_offset = pos;
  pos = leaf(init_data, pos, TYPE('e', 's', 'd', 's'), descriptors,
             sizeof(descriptors));
  audio_asc_offset = esds + 8 + 4 + 22;
  pos = end_box(init_data, entry, pos);
  pos = end_box(init_data, stsd, pos);
  pos = end_box(init_data, stbl, pos);
  pos = end_box(init_data, minf, pos);
  pos = end_box(init_data, mdia, pos);
  return end_box(init_data, trak, pos);
}
static void make_init(int edited) {
  uint32_t moov = 0, trak, mdia, minf, stbl, stsd, mvex, entry, pos = 8;
  uint8_t d[28];
  uint8_t visual[78], avcc[15] = {1,    66,   0, 30, 0xff, 0xe1, 0,   2,
                                  0x67, 0x42, 1, 0,  2,    0x68, 0xce};
  pos = box(init_data, 0, TYPE('m', 'o', 'o', 'v'));
  trak = pos;
  pos = box(init_data, pos, TYPE('t', 'r', 'a', 'k'));
  memset(d, 0, sizeof(d));
  put32(d + 12, 7);
  pos = leaf(init_data, pos, TYPE('t', 'k', 'h', 'd'), d, 20);
  if (edited) {
    uint32_t edts = pos;
    pos = box(init_data, pos, TYPE('e', 'd', 't', 's'));
    memset(d, 0, sizeof(d));
    if (edited == 1) {
      pos = leaf(init_data, pos, TYPE('e', 'l', 's', 't'), d, 8);
    } else if (edited == 3) {
      d[0] = 1;
      put32(d + 4, 1);
      put32(d + 24, 0x00010000u);
      pos = leaf(init_data, pos, TYPE('e', 'l', 's', 't'), d, 28);
    } else {
      put32(d + 4, 1);
      if (edited == 4) put32(d + 8, 1000);
      if (edited == 5) put32(d + 12, 1000);
      put32(d + 16, edited == 6 ? 0x00020000u : 0x00010000u);
      pos = leaf(init_data, pos, TYPE('e', 'l', 's', 't'), d, 20);
      if (edited == 7) pos = leaf(init_data, pos, TYPE('e', 'l', 's', 't'), d, 20);
    }
    pos = end_box(init_data, edts, pos);
  }
  mdia = pos;
  pos = box(init_data, pos, TYPE('m', 'd', 'i', 'a'));
  memset(d, 0, sizeof(d));
  put32(d + 8, TYPE('v', 'i', 'd', 'e'));
  pos = leaf(init_data, pos, TYPE('h', 'd', 'l', 'r'), d, 12);
  memset(d, 0, sizeof(d));
  put32(d + 12, 90000);
  pos = leaf(init_data, pos, TYPE('m', 'd', 'h', 'd'), d, 20);
  minf = pos;
  pos = box(init_data, pos, TYPE('m', 'i', 'n', 'f'));
  stbl = pos;
  pos = box(init_data, pos, TYPE('s', 't', 'b', 'l'));
  stsd = pos;
  pos = box(init_data, pos, TYPE('s', 't', 's', 'd'));
  memset(d, 0, 8);
  put32(d + 4, 1);
  memcpy(init_data + pos, d, 8);
  pos += 8;
  entry = pos;
  pos = box(init_data, pos, TYPE('a', 'v', 'c', '1'));
  memset(visual, 0, sizeof(visual));
  put16(visual + 24, 640);
  put16(visual + 26, 360);
  memcpy(init_data + pos, visual, sizeof(visual));
  pos += sizeof(visual);
  pos = leaf(init_data, pos, TYPE('a', 'v', 'c', 'C'), avcc, sizeof(avcc));
  pos = end_box(init_data, entry, pos);
  pos = end_box(init_data, stsd, pos);
  pos = end_box(init_data, stbl, pos);
  pos = end_box(init_data, minf, pos);
  pos = end_box(init_data, mdia, pos);
  pos = end_box(init_data, trak, pos);
  pos = append_audio_track(pos);
  mvex = pos;
  pos = box(init_data, pos, TYPE('m', 'v', 'e', 'x'));
  memset(d, 0, 24);
  put32(d + 4, 7);
  put32(d + 12, 3000);
  put32(d + 16, 99);
  pos = leaf(init_data, pos, TYPE('t', 'r', 'e', 'x'), d, 24);
  memset(d, 0, 24);
  put32(d + 4, 8);
  put32(d + 12, 1024);
  put32(d + 16, 512);
  pos = leaf(init_data, pos, TYPE('t', 'r', 'e', 'x'), d, 24);
  pos = end_box(init_data, mvex, pos);
  init_len = end_box(init_data, moov, pos);
}
static void make_fragment(void) {
  uint32_t pos, traf, audio_traf, q;
  uint8_t d[64];
  pos = box(frag_data, 0, TYPE('m', 'o', 'o', 'f'));
  traf = pos;
  pos = box(frag_data, pos, TYPE('t', 'r', 'a', 'f'));
  memset(d, 0, 8);
  d[1] = 2;
  put32(d + 4, 7);
  pos = leaf(frag_data, pos, TYPE('t', 'f', 'h', 'd'), d, 8);
  memset(d, 0, 8);
  put32(d + 4, 1000);
  tfdt_flags_offset = pos + 9;
  pos = leaf(frag_data, pos, TYPE('t', 'f', 'd', 't'), d, 8);
  memset(d, 0, sizeof(d));
  d[0] = 1;
  d[2] = 0x0f;
  d[3] = 1;
  put32(d + 4, 2);
  offset_field = pos + 16;
  put32(d + 8, 0);
  put32(d + 12, 1000);
  put32(d + 16, 3);
  put32(d + 20, 0);
  put32(d + 24, (uint32_t)-10);
  put32(d + 28, 1000);
  put32(d + 32, 4);
  put32(d + 36, 0);
  put32(d + 40, 60);
  pos = leaf(frag_data, pos, TYPE('t', 'r', 'u', 'n'), d, 44);
  pos = end_box(frag_data, traf, pos);

  audio_traf = pos;
  pos = box(frag_data, pos, TYPE('t', 'r', 'a', 'f'));
  memset(d, 0, 8);
  d[1] = 2;
  put32(d + 4, 8);
  pos = leaf(frag_data, pos, TYPE('t', 'f', 'h', 'd'), d, 8);
  memset(d, 0, 8);
  put32(d + 4, 489);
  pos = leaf(frag_data, pos, TYPE('t', 'f', 'd', 't'), d, 8);
  memset(d, 0, 16);
  d[2] = 2;
  d[3] = 1;
  put32(d + 4, 1);
  audio_offset_field = pos + 16;
  put32(d + 8, 0);
  put32(d + 12, 2);
  pos = leaf(frag_data, pos, TYPE('t', 'r', 'u', 'n'), d, 16);
  pos = end_box(frag_data, audio_traf, pos);
  pos = end_box(frag_data, 0, pos);
  put32(frag_data + offset_field, pos + 8);
  put32(frag_data + audio_offset_field, pos + 8 + 7);
  q = box(frag_data, pos, TYPE('m', 'd', 'a', 't'));
  frag_data[q++] = 0x11;
  frag_data[q++] = 0x22;
  frag_data[q++] = 0x33;
  frag_data[q++] = 0x44;
  frag_data[q++] = 0x55;
  frag_data[q++] = 0x66;
  frag_data[q++] = 0x77;
  frag_data[q++] = 0xa1;
  frag_data[q++] = 0xa2;
  frag_len = end_box(frag_data, pos, q);
}
static int test_media_queue(void) {
  TbMediaQueue q, duration_q, atomic_q, pair[2];
  TbMediaQueueConfig pair_config[2];
  TbMediaQueueItem items[4], duration_items[2], atomic_items[4];
  TbMediaQueueItem audio_items[1], video_items[1];
  TbFmp4Sample s[3], bad_batch[2];
  TbMediaQueueView view;
  uint8_t ring[8], duration_ring[8], atomic_ring[8], source[16];
  uint8_t shared_pool[12];
  TbFmp4Sample av_samples[2];
  uint32_t i;
  for (i = 0; i < sizeof(source); ++i)
    source[i] = (uint8_t)(0xa0u + i);
  memset(s, 0, sizeof(s));
  s[0].track_id = s[1].track_id = s[2].track_id = 7;
  s[0].timescale = s[1].timescale = s[2].timescale = 1000;
  s[0].offset = 0;
  s[0].size = 5;
  s[0].duration = 10;
  s[0].dts = s[0].pts = 0;
  s[1].offset = 5;
  s[1].size = 2;
  s[1].duration = 10;
  s[1].dts = s[1].pts = 10;
  s[2].offset = 7;
  s[2].size = 5;
  s[2].duration = 10;
  s[2].dts = s[2].pts = 20;
  CHECK(
      tb_media_queue_init(&q, 7, 1000, ring, sizeof(ring), items, 4, 8, 30000));
  CHECK(tb_media_queue_enqueue(&q, source, sizeof(source), s, 2) ==
        TB_MEDIA_QUEUE_OK);
  CHECK(q.item_count == 2 && tb_media_queue_pending_bytes(&q) == 7 &&
        q.expected_dts == 20 && tb_media_queue_duration_us(&q) == 20000);
  bad_batch[0] = s[2];
  bad_batch[0].dts = bad_batch[0].pts = 21;
  CHECK(tb_media_queue_enqueue(&q, source, sizeof(source), bad_batch, 1) ==
        TB_MEDIA_QUEUE_DISCONTINUITY);
  CHECK(tb_media_queue_enqueue(&q, source, sizeof(source), s + 2, 1) ==
        TB_MEDIA_QUEUE_FULL);
  CHECK(q.item_count == 2 && q.bytes_used == 7 && q.expected_dts == 20);
  CHECK(tb_media_queue_peek(&q, &view) && view.size == 5 &&
        view.first_size == 5 && view.second_size == 0 &&
        view.first[0] == source[0] && view.first[4] == source[4]);
  CHECK(tb_media_queue_consume(&q));
  CHECK(tb_media_queue_enqueue(&q, source, sizeof(source), s + 2, 1) ==
        TB_MEDIA_QUEUE_OK);
  CHECK(q.item_count == 2 && q.bytes_used == 7);
  CHECK(tb_media_queue_peek(&q, &view) && view.track_id == 7 &&
        view.dts == 10 && view.first_size == 2 && view.second_size == 0);
  CHECK(tb_media_queue_consume(&q));
  CHECK(tb_media_queue_peek(&q, &view) && view.dts == 20 && view.size == 5 &&
        view.first_size == 1 && view.second_size == 4 &&
        view.first[0] == source[7] && view.second[0] == source[8] &&
        view.second[3] == source[11]);
  CHECK(tb_media_queue_consume(&q) && q.item_count == 0 && q.bytes_used == 0);
  bad_batch[0] = s[2];
  bad_batch[0].dts = bad_batch[0].pts = 31;
  CHECK(tb_media_queue_enqueue(&q, source, sizeof(source), bad_batch, 1) ==
        TB_MEDIA_QUEUE_DISCONTINUITY);
  tb_media_queue_reset(&q);
  CHECK(!q.item_count && !q.bytes_used && !q.have_expected_dts);

  CHECK(tb_media_queue_init(&duration_q, 7, 1000, duration_ring,
                            sizeof(duration_ring), duration_items, 2, 8,
                            15000));
  CHECK(tb_media_queue_enqueue(&duration_q, source, sizeof(source), s, 1) ==
        TB_MEDIA_QUEUE_OK);
  CHECK(tb_media_queue_enqueue(&duration_q, source, sizeof(source), s + 1, 1) ==
        TB_MEDIA_QUEUE_FULL);
  CHECK(duration_q.item_count == 1 && duration_q.bytes_used == 5 &&
        duration_q.expected_dts == 10 &&
        tb_media_queue_duration_us(&duration_q) == 10000);
  bad_batch[0] = s[1];
  bad_batch[0].duration = 5;
  CHECK(tb_media_queue_enqueue(&duration_q, source, sizeof(source), bad_batch,
                               1) == TB_MEDIA_QUEUE_OK);
  CHECK(duration_q.item_count == 2 && duration_q.bytes_used == 7 &&
        tb_media_queue_duration_us(&duration_q) == 15000);
  CHECK(tb_media_queue_enqueue(&duration_q, source, sizeof(source), s + 2, 1) ==
        TB_MEDIA_QUEUE_FULL);

  CHECK(tb_media_queue_init(&atomic_q, 7, 1000, atomic_ring,
                            sizeof(atomic_ring), atomic_items, 4, 8, 30000));
  bad_batch[0] = s[0];
  bad_batch[0].track_id = 8;
  CHECK(tb_media_queue_enqueue(&atomic_q, source, sizeof(source), bad_batch,
                               1) == TB_MEDIA_QUEUE_INVALID);
  CHECK(!atomic_q.item_count && !atomic_q.bytes_used);
  bad_batch[0] = s[0];
  bad_batch[1] = s[1];
  bad_batch[1].offset = sizeof(source);
  CHECK(tb_media_queue_enqueue(&atomic_q, source, sizeof(source), bad_batch,
                               2) == TB_MEDIA_QUEUE_INVALID);
  CHECK(!atomic_q.item_count && !atomic_q.bytes_used &&
        !atomic_q.have_expected_dts);

  memset(pair_config, 0, sizeof(pair_config));
  pair_config[0].track_id = 8;
  pair_config[0].timescale = 44100;
  pair_config[0].storage_bytes = 4;
  pair_config[0].item_capacity = 1;
  pair_config[0].max_bytes = 4;
  pair_config[0].max_duration_us = 1000000;
  pair_config[0].items = audio_items;
  pair_config[1].track_id = 7;
  pair_config[1].timescale = 90000;
  pair_config[1].storage_bytes = 8;
  pair_config[1].item_capacity = 1;
  pair_config[1].max_bytes = 8;
  pair_config[1].max_duration_us = 1000000;
  pair_config[1].items = video_items;
  CHECK(!tb_media_queue_init_pair(pair, shared_pool, sizeof(shared_pool) - 1u,
                                  pair_config));
  CHECK(tb_media_queue_init_pair(pair, shared_pool, sizeof(shared_pool),
                                 pair_config));
  CHECK(pair[0].storage == shared_pool && pair[1].storage == shared_pool + 4);
  memset(av_samples, 0, sizeof(av_samples));
  av_samples[0].track_id = 8;
  av_samples[0].timescale = 44100;
  av_samples[0].size = 4;
  av_samples[0].duration = 1024;
  av_samples[1].track_id = 7;
  av_samples[1].timescale = 90000;
  av_samples[1].offset = 4;
  av_samples[1].size = 8;
  av_samples[1].duration = 3000;
  CHECK(tb_media_queue_enqueue(&pair[1], source, sizeof(source), av_samples + 1,
                               1) == TB_MEDIA_QUEUE_OK);
  CHECK(tb_media_queue_enqueue(&pair[0], source, sizeof(source), av_samples,
                               1) == TB_MEDIA_QUEUE_OK);
  CHECK(tb_media_queue_pending_bytes(&pair[0]) == 4 &&
        tb_media_queue_pending_bytes(&pair[1]) == 8);
  return 0;
}

static int test_media_session(const TbFmp4Track tracks[2],
                              const TbFmp4Sample *parsed, uint32_t count) {
  TbMediaSession session;
  TbMediaSessionConfig config;
  uint32_t n = 0, ai = 0, vi = 0, offset = 0;
  TbMediaSessionResult result;
  TbMediaQueueView view;
  uint32_t prefix, i;
  memset(&config, 0, sizeof(config));
  config.pool = session_pool;
  config.pool_bytes = sizeof(session_pool);
  config.tracks[0] = tracks[1];
  config.tracks[1] = tracks[0];
  config.track_bytes[0] = 256u * 1024u;
  config.track_bytes[1] = sizeof(session_pool) - config.track_bytes[0];
  config.track_max_bytes[0] = config.track_bytes[0];
  config.track_max_bytes[1] = 70;
  config.track_max_duration_us[0] = 3000000;
  config.track_max_duration_us[1] = 3000000;
  config.items[0] = session_items[0];
  config.items[1] = session_items[1];
  config.item_capacity[0] = 1;
  config.item_capacity[1] = 128;
  CHECK(tb_media_session_init(&session, &config));
  CHECK(session.audio_track_id == 8 && session.video_track_id == 7);
  CHECK(session.queues[0].storage == session_pool &&
        session.queues[1].storage == session_pool + config.track_bytes[0]);
  CHECK(tb_media_session_input(&session, 0) == TB_MEDIA_INPUT_READ &&
        !tb_media_session_ready(&session));
  CHECK(tb_media_session_enqueue_fragment(&session, frag_data, frag_len,
                                           parsed, count) == TB_MEDIA_SESSION_OK);
  CHECK(tb_media_queue_peek(&session.queues[0], &view) && view.dts == 489 &&
        view.first_size == 2 && view.first[0] == 0xa1 && view.first[1] == 0xa2);
  CHECK(tb_media_queue_peek(&session.queues[1], &view) && view.pts == 990 &&
        view.first_size == 3 && view.first[0] == 0x11);
  CHECK(tb_media_session_input(&session, 0) == TB_MEDIA_INPUT_START_BLOCKED);
  tb_media_session_mark_eof(&session);
  CHECK(tb_media_session_input(&session, 0) == TB_MEDIA_INPUT_STOP &&
        tb_media_session_ready(&session));
  tb_media_session_reset(&session);
  tb_media_session_mark_eof(&session);
  CHECK(!tb_media_session_ready(&session));

  config.item_capacity[0] = 128;
  CHECK(tb_media_session_init(&session, &config));

  while (ai < 44 || vi < 30) {
    int take_audio = vi == 30 ||
                     (ai < 44 &&
                      (uint64_t)ai * 1024u * 90000u <=
                          (uint64_t)vi * 3000u * 44100u);
    TbFmp4Sample *sample = &session_samples[n++];
    memset(sample, 0, sizeof(*sample));
    sample->track_id = take_audio ? 8 : 7;
    sample->timescale = take_audio ? 44100 : 90000;
    sample->dts = take_audio ? (uint64_t)ai * 1024u
                             : (uint64_t)vi * 3000u;
    sample->pts = (int64_t)sample->dts;
    sample->duration = take_audio ? 1024u : 3000u;
    sample->offset = offset;
    sample->size = 2;
    session_fragment[offset++] = (uint8_t)n;
    session_fragment[offset++] = (uint8_t)(n ^ 0x5au);
    if (take_audio)
      ++ai;
    else
      ++vi;
  }
  prefix = n * 7u / 8u;
  CHECK(tb_media_session_enqueue_fragment(&session, session_fragment, offset,
                                          session_samples, prefix) ==
        TB_MEDIA_SESSION_OK);
  CHECK(tb_media_queue_duration_us(&session.queues[0]) >= 500000u &&
        tb_media_queue_duration_us(&session.queues[1]) >= 500000u);
  CHECK(tb_media_session_input(&session, 0) == TB_MEDIA_INPUT_READ &&
        !tb_media_session_ready(&session));
  CHECK(tb_media_session_enqueue_fragment(&session, session_fragment, offset,
                                          session_samples + prefix, n - prefix) ==
        TB_MEDIA_SESSION_OK);
  CHECK(tb_media_queue_duration_us(&session.queues[0]) >= 1000000u &&
        tb_media_queue_duration_us(&session.queues[1]) >= 1000000u);
  CHECK(tb_media_session_ready(&session) &&
        tb_media_session_input(&session, 1) == TB_MEDIA_INPUT_WAIT);

  memset(session_samples, 0, sizeof(session_samples));
  session_samples[0].track_id = 8;
  session_samples[0].timescale = 44100;
  session_samples[0].dts = (uint64_t)ai * 1024u;
  session_samples[0].pts = (int64_t)session_samples[0].dts;
  session_samples[0].duration = 1024;
  session_samples[0].size = 2;
  session_samples[0].offset = 0;
  session_samples[1].track_id = 7;
  session_samples[1].timescale = 90000;
  session_samples[1].dts = (uint64_t)vi * 3000u;
  session_samples[1].pts = (int64_t)session_samples[1].dts;
  session_samples[1].duration = 3000;
  session_samples[1].size = 12;
  session_samples[1].offset = 2;
  result = tb_media_session_enqueue_fragment(&session, session_fragment,
                                              sizeof(session_fragment),
                                              session_samples, 2);
  CHECK(result == TB_MEDIA_SESSION_FULL);
  CHECK(session.queues[0].item_count == 44 &&
        session.queues[1].item_count == 30 &&
        session.queues[0].expected_dts == (uint64_t)ai * 1024u &&
        session.queues[1].expected_dts == (uint64_t)vi * 3000u);
  for (i = 0; i < 5; ++i)
    CHECK(tb_media_queue_consume(&session.queues[1]));
  CHECK(tb_media_session_input(&session, 1) == TB_MEDIA_INPUT_WAIT);
  for (; i < 16; ++i)
    CHECK(tb_media_queue_consume(&session.queues[1]));
  CHECK(tb_media_session_input(&session, 1) == TB_MEDIA_INPUT_READ);
  CHECK(tb_media_session_enqueue_fragment(&session, session_fragment,
                                          sizeof(session_fragment),
                                          session_samples, 2) ==
        TB_MEDIA_SESSION_OK);
  CHECK(tb_media_queue_duration_us(&session.queues[1]) == 500000u &&
        tb_media_session_input(&session, 1) == TB_MEDIA_INPUT_READ);
  tb_media_session_mark_eof(&session);
  CHECK(tb_media_session_input(&session, 1) == TB_MEDIA_INPUT_STOP &&
        tb_media_session_ready(&session));
  tb_media_session_reset(&session);
  CHECK(!session.eof && !session.queues[0].item_count &&
        !session.queues[1].item_count &&
        tb_media_session_input(&session, 0) == TB_MEDIA_INPUT_READ);

  config.pool_bytes = TB_MEDIA_SESSION_POOL_MIN + 1u;
  CHECK(!tb_media_session_init(&session, &config));
  return 0;
}

int tb_test_media_file(void);

int tb_test_fmp4_demux(void) {
  TbFmp4Track tracks[TB_FMP4_TRACK_LIMIT], invalid_tracks[2];
  TbFmp4Sample samples[4];
  uint32_t nt = 0, ns = 0, original_offset, config_offset;
  uint8_t saved, saved_asc[2];
  uint8_t high[] = {1, 100, 0, 30, 0xff, 0xe1, 0, 2, 0x67, 0x64, 1, 0, 2, 0x68, 0xce,
                    0xfd, 0xf8, 0xf8, 0};
  CHECK(tb_fmp4_avcc_tail_supported(high, sizeof(high), 15));
  CHECK(!tb_fmp4_avcc_tail_supported(high, sizeof(high) - 1, 15));
  high[15] = 0xfc;
  CHECK(tb_fmp4_avcc_tail_supported(high, sizeof(high), 15));
  high[15] = 0xfe;
  CHECK(!tb_fmp4_avcc_tail_supported(high, sizeof(high), 15));
  high[15] = 0xfd; high[16] = 0xfa;
  CHECK(!tb_fmp4_avcc_tail_supported(high, sizeof(high), 15));
  high[16] = 0xf8; high[18] = 1;
  CHECK(!tb_fmp4_avcc_tail_supported(high, sizeof(high), 15));
  for (int edit = 1; edit <= 7; ++edit) {
    make_init(edit);
    CHECK(tb_fmp4_parse_init(init_data, init_len, tracks, TB_FMP4_TRACK_LIMIT, &nt) &&
          nt == 2 && tracks[0].has_edits == (edit != 2 && edit != 3) && !tracks[1].has_edits);
  }
  make_init(0);
  make_fragment();
  CHECK(tb_fmp4_parse_init(init_data, init_len, tracks, TB_FMP4_TRACK_LIMIT,
                           &nt));
  CHECK(nt == 2 && tracks[0].track_id == 7 &&
        tracks[0].handler == TYPE('v', 'i', 'd', 'e') && !tracks[0].has_edits && !tracks[1].has_edits);
  CHECK(tracks[0].codec == TYPE('a', 'v', 'c', '1') &&
        tracks[0].timescale == 90000);
  CHECK(tracks[0].width == 640 && tracks[0].height == 360 &&
        tracks[0].nal_length_size == 4 && tracks[0].config_size == 15 &&
        init_data[tracks[0].config_offset] == 1);
  config_offset = tracks[0].config_offset;
  CHECK(tracks[0].default_duration == 3000 && tracks[0].default_size == 99);
  CHECK(tracks[1].track_id == 8 &&
        tracks[1].handler == TYPE('s', 'o', 'u', 'n'));
  CHECK(tracks[1].codec == TYPE('m', 'p', '4', 'a') &&
        tracks[1].timescale == 44100 && tracks[1].default_duration == 1024 &&
        tracks[1].default_size == 512);
  CHECK(tracks[1].audio_object_type == 2 && tracks[1].sample_rate == 44100 &&
        tracks[1].channels == 2 && tracks[1].config_size == 2 &&
        tracks[1].config_offset == audio_asc_offset &&
        init_data[tracks[1].config_offset] == 0x12 &&
        init_data[tracks[1].config_offset + 1] == 0x10);
  CHECK(
      tb_fmp4_parse_fragment(frag_data, frag_len, tracks, nt, samples, 4, &ns));
  CHECK(ns == 3 && samples[0].track_id == 8 && samples[0].dts == 489 &&
        samples[0].pts == 489 && samples[0].duration == 1024 &&
        samples[0].timescale == 44100 && samples[0].size == 2 &&
        samples[0].offset == samples[1].offset + 7);
  CHECK(samples[1].track_id == 7 && samples[1].dts == 1000 &&
        samples[1].pts == 990 && samples[1].timescale == 90000 &&
        samples[1].size == 3 && samples[1].duration == 1000 &&
        samples[1].offset + 3 == samples[2].offset);
  CHECK(samples[2].track_id == 7 && samples[2].dts == 2000 &&
        samples[2].pts == 2060 && samples[2].size == 4);
  CHECK(test_media_session(tracks, samples, ns) == 0);
  memcpy(invalid_tracks, tracks, sizeof(invalid_tracks));
  invalid_tracks[1].timescale = 0;
  CHECK(!tb_fmp4_parse_fragment(frag_data, frag_len, invalid_tracks, 2, samples,
                                4, &ns) &&
        ns == 0);
  CHECK(!tb_fmp4_parse_fragment(frag_data, frag_len, tracks, nt, samples, 1,
                                &ns) &&
        ns == 0);
  CHECK(!tb_fmp4_parse_fragment(frag_data, frag_len, tracks, nt, samples,
                                TB_FMP4_SAMPLE_LIMIT + 1u, &ns));
  saved = frag_data[offset_field - 7];
  frag_data[offset_field - 7] |= 0x80;
  CHECK(!tb_fmp4_parse_fragment(frag_data, frag_len, tracks, nt, samples, 4,
                                &ns));
  frag_data[offset_field - 7] = saved;
  frag_data[tfdt_flags_offset] = 1;
  CHECK(!tb_fmp4_parse_fragment(frag_data, frag_len, tracks, nt, samples, 4,
                                &ns));
  frag_data[tfdt_flags_offset] = 0;
  original_offset = frag_len - 9u;
  put32(frag_data + offset_field, 0x7ffffff0u);
  CHECK(!tb_fmp4_parse_fragment(frag_data, frag_len, tracks, nt, samples, 4,
                                &ns));
  put32(frag_data + offset_field, original_offset);
  CHECK(!tb_fmp4_parse_fragment(frag_data, frag_len - 1, tracks, nt, samples, 4,
                                &ns));
  CHECK(!tb_fmp4_parse_init(init_data, init_len - 8, tracks,
                            TB_FMP4_TRACK_LIMIT, &nt));
  init_data[config_offset] = 2;
  CHECK(!tb_fmp4_parse_init(init_data, init_len, tracks, TB_FMP4_TRACK_LIMIT,
                            &nt));
  init_data[config_offset] = 1;
  saved_asc[0] = init_data[audio_asc_offset];
  saved_asc[1] = init_data[audio_asc_offset + 1];
  init_data[audio_asc_offset] = 0x1a;
  CHECK(!tb_fmp4_parse_init(init_data, init_len, tracks, TB_FMP4_TRACK_LIMIT,
                            &nt));
  init_data[audio_asc_offset] = 0x16;
  init_data[audio_asc_offset + 1] = 0x90;
  CHECK(!tb_fmp4_parse_init(init_data, init_len, tracks, TB_FMP4_TRACK_LIMIT,
                            &nt));
  init_data[audio_asc_offset] = 0x12;
  init_data[audio_asc_offset + 1] = 0x30;
  CHECK(!tb_fmp4_parse_init(init_data, init_len, tracks, TB_FMP4_TRACK_LIMIT,
                            &nt));
  init_data[audio_asc_offset] = 0x12;
  init_data[audio_asc_offset + 1] = 0x10;
  put16(init_data + audio_entry_offset + 8 + 16, 1);
  CHECK(!tb_fmp4_parse_init(init_data, init_len, tracks, TB_FMP4_TRACK_LIMIT,
                            &nt));
  put16(init_data + audio_entry_offset + 8 + 16, 2);
  put32(init_data + audio_entry_offset + 8 + 24, 48000u << 16);
  CHECK(!tb_fmp4_parse_init(init_data, init_len, tracks, TB_FMP4_TRACK_LIMIT,
                            &nt));
  put32(init_data + audio_entry_offset + 8 + 24, 44100u << 16);
  saved = init_data[audio_asc_offset - 1];
  init_data[audio_asc_offset - 1] = 0x7f;
  CHECK(!tb_fmp4_parse_init(init_data, init_len, tracks, TB_FMP4_TRACK_LIMIT,
                            &nt));
  init_data[audio_asc_offset - 1] = saved;
  CHECK(!tb_fmp4_parse_init(init_data, audio_esds_offset + 8 + 4 + 22, tracks,
                            TB_FMP4_TRACK_LIMIT, &nt));
  init_data[audio_asc_offset] = saved_asc[0];
  init_data[audio_asc_offset + 1] = saved_asc[1];
  CHECK(test_media_queue() == 0);
  CHECK(tb_test_media_file() == 0);
  puts("fMP4 init/fragment/media queue/session tests passed");
  return 0;
}

#ifndef TB_FMP4_EMBEDDED_TEST
int main(void) { return tb_test_fmp4_demux(); }
#endif
