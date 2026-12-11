#ifndef TB_MEDIA_AVC_H
#define TB_MEDIA_AVC_H
#include "media_queue.h"
#include "video_pixels.h"

#define TB_AVC_PACKET_MAX (256u * 1024u)
#define TB_AVC_PENDING_MAX 32u

typedef enum {
  TB_AVC_INVALID = -1, TB_AVC_LIMIT = -2, TB_AVC_CODEC = -3,
  TB_AVC_OK = 0, TB_AVC_FRAME = 1, TB_AVC_END = 2
} TbAvcResult;

typedef struct {
  uint32_t duration, timescale;
  int64_t pts;
} TbAvcStamp;

typedef struct {
  TbVideoPlane planes[3];
  TbAvcStamp stamp;
  uint32_t width, height, serial;
} TbAvcFrame;

typedef struct {
  uint8_t *packet, *picture;
  uint32_t packet_capacity, picture_capacity;
  void *context;
  void *(*allocate)(void *, int32_t alignment, int32_t size);
  void (*release)(void *, void *);
} TbAvcMemory;

typedef struct {
  TbAvcStamp stamp;
  uint32_t serial;
} TbAvcPending;

typedef struct {
  void *codec;
  const uint8_t *avcc;
  TbAvcMemory mem;
  TbAvcPending pending[TB_AVC_PENDING_MAX];
  uint32_t plane_bytes[3], picture_bytes, packet_peak;
  uint32_t track_id, timescale, width, height, serial, delay, codec_error;
  uint8_t nal_length, state;
} TbAvcDecoder;

/* Single-owner adapter to the pinned libavc C build. The initially zeroed
 * object, two distinct caller buffers, and a capped allocator must survive
 * until close. The avcC record remains immutable until close. Only leading
 * byte-for-byte repetitions of its SPS/PPS are ignored. Uses one non-shared output
 * picture; a returned frame expires at the next submit/drain/close. */
TbAvcResult tb_avc_open(TbAvcDecoder *, const TbFmp4Track *,
                        const uint8_t *avcc, uint32_t avcc_size, const TbAvcMemory *);
TbAvcResult tb_avc_submit(TbAvcDecoder *, const TbMediaQueueView *, TbAvcFrame *);
TbAvcResult tb_avc_drain(TbAvcDecoder *, TbAvcFrame *);
void tb_avc_close(TbAvcDecoder *);

/* Repack one avc1 access unit (one or two queue spans), no in-band parameter
 * changes. On failure written is zero; scratch may have been overwritten.
 * The destination must not alias the queue or contain live decoder output. */
TbAvcResult tb_avc_pack(const TbMediaQueueView *, unsigned nal_length,
                        uint8_t *, uint32_t capacity, uint32_t *written);
#endif
