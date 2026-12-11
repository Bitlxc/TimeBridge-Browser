#include "media_queue.h"
#include <string.h>

#define TB_US_PER_SECOND 1000000u

static uint32_t advance(uint32_t offset, uint32_t amount, uint32_t capacity) {
  uint32_t tail = capacity - offset;
  return amount >= tail ? amount - tail : offset + amount;
}

static int within_duration(uint64_t ticks, uint32_t scale, uint64_t limit_us) {
  uint64_t seconds = ticks / scale;
  uint64_t remainder = ticks % scale;
  uint64_t limit_seconds = limit_us / TB_US_PER_SECOND;
  uint64_t limit_remainder = limit_us % TB_US_PER_SECOND;
  if (seconds != limit_seconds)
    return seconds < limit_seconds;
  return remainder * TB_US_PER_SECOND <= limit_remainder * scale;
}

int tb_media_queue_init(TbMediaQueue *q, uint32_t track_id, uint32_t timescale,
                        uint8_t *storage, uint32_t storage_capacity,
                        TbMediaQueueItem *items, uint32_t item_capacity,
                        uint32_t max_bytes, uint64_t max_duration_us) {
  if (!q)
    return 0;
  memset(q, 0, sizeof(*q));
  if (!track_id || !timescale || !storage || !storage_capacity || !items ||
      !item_capacity || item_capacity > TB_FMP4_SAMPLE_LIMIT || !max_bytes ||
      max_bytes > storage_capacity || !max_duration_us)
    return 0;
  q->storage = storage;
  q->items = items;
  q->track_id = track_id;
  q->timescale = timescale;
  q->storage_capacity = storage_capacity;
  q->item_capacity = item_capacity;
  q->max_bytes = max_bytes;
  q->max_duration_us = max_duration_us;
  return 1;
}

int tb_media_queue_init_pair(TbMediaQueue queues[2], uint8_t *pool,
                             uint32_t pool_capacity,
                             const TbMediaQueueConfig config[2]) {
  uint64_t storage_bytes;
  uint32_t i, offset = 0;
  if (!queues || !pool || !pool_capacity || !config ||
      config[0].track_id == config[1].track_id)
    return 0;
  storage_bytes = (uint64_t)config[0].storage_bytes + config[1].storage_bytes;
  if (!storage_bytes || storage_bytes != pool_capacity)
    return 0;
  for (i = 0; i < 2; ++i)
    if (!config[i].track_id || !config[i].timescale ||
        !config[i].storage_bytes || !config[i].items ||
        !config[i].item_capacity ||
        config[i].item_capacity > TB_FMP4_SAMPLE_LIMIT ||
        !config[i].max_bytes || config[i].max_bytes > config[i].storage_bytes ||
        !config[i].max_duration_us)
      return 0;
  for (i = 0; i < 2; ++i) {
    if (!tb_media_queue_init(
            &queues[i], config[i].track_id, config[i].timescale, pool + offset,
            config[i].storage_bytes, config[i].items, config[i].item_capacity,
            config[i].max_bytes, config[i].max_duration_us)) {
      memset(queues, 0, sizeof(TbMediaQueue) * 2u);
      return 0;
    }
    offset += config[i].storage_bytes;
  }
  return 1;
}

typedef struct TbMediaQueueBatch {
  uint64_t first_dts, end_dts, bytes;
  uint32_t count, write_offset;
} TbMediaQueueBatch;

static int queue_valid(const TbMediaQueue *q) {
  return q->storage && q->items && q->timescale && q->storage_capacity &&
         q->item_capacity && q->item_count <= q->item_capacity &&
         q->item_head < q->item_capacity && q->byte_head < q->storage_capacity &&
         q->bytes_used <= q->max_bytes && q->max_bytes <= q->storage_capacity;
}

static TbMediaQueueResult check_sample(const TbMediaQueue *q,
                                      TbMediaQueueBatch *batch,
                                      const TbFmp4Sample *s,
                                      uint32_t source_size) {
  if (s->timescale != q->timescale || !s->size || !s->duration ||
      s->offset > source_size || s->size > source_size - s->offset ||
      s->dts > UINT64_MAX - s->duration)
    return TB_MEDIA_QUEUE_INVALID;
  if (batch->count) {
    if (s->dts != batch->end_dts)
      return TB_MEDIA_QUEUE_DISCONTINUITY;
  } else {
    if (q->have_expected_dts && s->dts != q->expected_dts)
      return TB_MEDIA_QUEUE_DISCONTINUITY;
    batch->first_dts = s->dts;
  }
  batch->end_dts = s->dts + s->duration;
  batch->bytes += s->size;
  ++batch->count;
  return TB_MEDIA_QUEUE_OK;
}

static void copy_sample(TbMediaQueue *q, TbMediaQueueBatch *batch,
                        const uint8_t *source, const TbFmp4Sample *s) {
  uint32_t index = advance(q->item_head, q->item_count, q->item_capacity);
  uint32_t offset = batch->write_offset;
  uint32_t first = q->storage_capacity - offset;
  TbMediaQueueItem *item = &q->items[index];
  if (first > s->size)
    first = s->size;
  memcpy(q->storage + offset, source + s->offset, first);
  if (first < s->size)
    memcpy(q->storage, source + s->offset + first, s->size - first);
  item->offset = offset;
  item->size = s->size;
  item->duration = s->duration;
  item->flags = s->flags;
  item->dts = s->dts;
  item->pts = s->pts;
  batch->write_offset = advance(offset, s->size, q->storage_capacity);
  ++q->item_count;
}

static TbMediaQueueResult enqueue(TbMediaQueue *queues, uint32_t track_count,
                                  const uint8_t *source, uint32_t source_size,
                                  const TbFmp4Sample *samples, uint32_t count) {
  TbMediaQueueBatch batches[2] = {{0}};
  uint32_t i, slot;
  int full = 0;
  if (!queues || !source || !samples || !count)
    return TB_MEDIA_QUEUE_INVALID;
  for (slot = 0; slot < track_count; ++slot)
    if (!queue_valid(&queues[slot]))
      return TB_MEDIA_QUEUE_INVALID;
  if (track_count == 1 && count > queues[0].item_capacity - queues[0].item_count)
    return TB_MEDIA_QUEUE_FULL;
  if (count > TB_FMP4_SAMPLE_LIMIT)
    return TB_MEDIA_QUEUE_INVALID;

  for (i = 0; i < count; ++i) {
    TbMediaQueueResult result;
    slot = samples[i].track_id == queues[0].track_id ? 0u : 1u;
    if (slot >= track_count || samples[i].track_id != queues[slot].track_id)
      return TB_MEDIA_QUEUE_INVALID;
    result = check_sample(&queues[slot], &batches[slot], &samples[i], source_size);
    if (result != TB_MEDIA_QUEUE_OK)
      return result;
  }
  for (slot = 0; slot < track_count; ++slot) {
    TbMediaQueue *q = &queues[slot];
    TbMediaQueueBatch *batch = &batches[slot];
    uint64_t first_dts;
    if (!batch->count)
      continue;
    first_dts = q->item_count ? q->items[q->item_head].dts : batch->first_dts;
    if (batch->count > q->item_capacity - q->item_count ||
        batch->bytes > q->max_bytes - q->bytes_used ||
        !within_duration(batch->end_dts - first_dts, q->timescale,
                         q->max_duration_us)) {
      if (track_count == 2 &&
          (!q->item_count || batch->count > q->item_capacity ||
           batch->bytes > q->max_bytes ||
           !within_duration(batch->end_dts - batch->first_dts, q->timescale,
                            q->max_duration_us)))
        return TB_MEDIA_QUEUE_LIMIT;
      full = 1;
    }
    batch->write_offset = advance(q->byte_head, q->bytes_used, q->storage_capacity);
  }
  if (full)
    return TB_MEDIA_QUEUE_FULL;

  for (i = 0; i < count; ++i) {
    slot = samples[i].track_id == queues[0].track_id ? 0u : 1u;
    copy_sample(&queues[slot], &batches[slot], source, &samples[i]);
  }
  for (slot = 0; slot < track_count; ++slot) {
    if (!batches[slot].count)
      continue;
    queues[slot].bytes_used += (uint32_t)batches[slot].bytes;
    queues[slot].expected_dts = batches[slot].end_dts;
    queues[slot].have_expected_dts = 1;
  }
  return TB_MEDIA_QUEUE_OK;
}

TbMediaQueueResult tb_media_queue_enqueue(TbMediaQueue *q,
                                         const uint8_t *source,
                                         uint32_t source_size,
                                         const TbFmp4Sample *samples,
                                         uint32_t count) {
  return enqueue(q, 1, source, source_size, samples, count);
}

TbMediaQueueResult tb_media_queue_enqueue_pair(TbMediaQueue queues[2],
                                              const uint8_t *source,
                                              uint32_t source_size,
                                              const TbFmp4Sample *samples,
                                              uint32_t count) {
  if (!queues || queues[0].track_id == queues[1].track_id)
    return TB_MEDIA_QUEUE_INVALID;
  return enqueue(queues, 2, source, source_size, samples, count);
}

int tb_media_queue_peek(const TbMediaQueue *q, TbMediaQueueView *view) {
  const TbMediaQueueItem *item;
  uint32_t first;
  if (!q || !view || !q->storage || !q->items || !q->item_count)
    return 0;
  item = &q->items[q->item_head];
  first = q->storage_capacity - item->offset;
  if (first > item->size)
    first = item->size;
  view->first = q->storage + item->offset;
  view->first_size = first;
  view->second = first < item->size ? q->storage : NULL;
  view->second_size = item->size - first;
  view->track_id = q->track_id;
  view->size = item->size;
  view->duration = item->duration;
  view->flags = item->flags;
  view->timescale = q->timescale;
  view->dts = item->dts;
  view->pts = item->pts;
  return 1;
}

int tb_media_queue_consume(TbMediaQueue *q) {
  const TbMediaQueueItem *item;
  if (!q || !q->item_count || !q->items)
    return 0;
  item = &q->items[q->item_head];
  q->byte_head = advance(q->byte_head, item->size, q->storage_capacity);
  q->bytes_used -= item->size;
  q->item_head = advance(q->item_head, 1, q->item_capacity);
  --q->item_count;
  return 1;
}

uint32_t tb_media_queue_pending_bytes(const TbMediaQueue *q) {
  return q ? q->bytes_used : 0;
}

uint64_t tb_media_queue_duration_us(const TbMediaQueue *q) {
  uint64_t ticks, seconds, remainder, fraction;
  if (!q || !q->item_count || !q->timescale || !q->items ||
      q->expected_dts < q->items[q->item_head].dts)
    return 0;
  ticks = q->expected_dts - q->items[q->item_head].dts;
  seconds = ticks / q->timescale;
  remainder = ticks % q->timescale;
  fraction = remainder * TB_US_PER_SECOND / q->timescale;
  if (seconds > (UINT64_MAX - fraction) / TB_US_PER_SECOND)
    return UINT64_MAX;
  return seconds * TB_US_PER_SECOND + fraction;
}

void tb_media_queue_reset(TbMediaQueue *q) {
  if (!q)
    return;
  q->byte_head = 0;
  q->item_head = 0;
  q->item_count = 0;
  q->bytes_used = 0;
  q->expected_dts = 0;
  q->have_expected_dts = 0;
}
