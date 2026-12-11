#ifndef TB_MEDIA_QUEUE_H
#define TB_MEDIA_QUEUE_H
#include "fmp4_demux.h"
#include <stdint.h>

typedef enum TbMediaQueueResult {
  TB_MEDIA_QUEUE_OK = 0,
  TB_MEDIA_QUEUE_INVALID = -1,
  TB_MEDIA_QUEUE_FULL = -2,
  TB_MEDIA_QUEUE_DISCONTINUITY = -3,
  TB_MEDIA_QUEUE_LIMIT = -4
} TbMediaQueueResult;

typedef struct TbMediaQueueItem {
  uint32_t offset, size, duration, flags;
  uint64_t dts;
  int64_t pts;
} TbMediaQueueItem;
typedef struct TbMediaQueue {
  uint8_t *storage;
  TbMediaQueueItem *items;
  uint32_t track_id, timescale;
  uint32_t storage_capacity, item_capacity, max_bytes;
  uint32_t byte_head, item_head, item_count, bytes_used;
  uint64_t max_duration_us, expected_dts;
  uint8_t have_expected_dts;
} TbMediaQueue;
typedef struct TbMediaQueueConfig {
  uint32_t track_id, timescale, storage_bytes, item_capacity, max_bytes;
  uint64_t max_duration_us;
  TbMediaQueueItem *items;
} TbMediaQueueConfig;
typedef struct TbMediaQueueView {
  const uint8_t *first, *second;
  uint32_t first_size, second_size;
  uint32_t track_id, size, duration, flags, timescale;
  uint64_t dts;
  int64_t pts;
} TbMediaQueueView;

/* Caller owns distinct, fixed storage and serializes queue access. For two
 * tracks, the caller partitions a shared byte budget between queue instances.
 */
int tb_media_queue_init(TbMediaQueue *, uint32_t, uint32_t, uint8_t *, uint32_t,
                        TbMediaQueueItem *, uint32_t, uint32_t, uint64_t);
/* Partitions the pool in config order; storage_bytes must sum to capacity. */
int tb_media_queue_init_pair(TbMediaQueue[2], uint8_t *, uint32_t,
                             const TbMediaQueueConfig[2]);
TbMediaQueueResult tb_media_queue_enqueue(TbMediaQueue *, const uint8_t *,
                                          uint32_t, const TbFmp4Sample *,
                                          uint32_t);
/* Accepts interleaved samples. Validates both tracks before copying either.
 * LIMIT means the batch could not fit even in empty queues. */
TbMediaQueueResult tb_media_queue_enqueue_pair(TbMediaQueue[2], const uint8_t *,
                                              uint32_t, const TbFmp4Sample *,
                                              uint32_t);
int tb_media_queue_peek(const TbMediaQueue *, TbMediaQueueView *);
int tb_media_queue_consume(TbMediaQueue *);
uint32_t tb_media_queue_pending_bytes(const TbMediaQueue *);
uint64_t tb_media_queue_duration_us(const TbMediaQueue *);
void tb_media_queue_reset(TbMediaQueue *);
#endif
