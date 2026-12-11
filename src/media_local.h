#ifndef TB_MEDIA_LOCAL_H
#define TB_MEDIA_LOCAL_H
#include "media_file.h"
#include "media_avc.h"
#include "media_aac.h"
#include "video_timing.h"

#define TB_LOCAL_AUDIO_BLOCKS 4u
#define TB_LOCAL_REBUFFER_US 250000u

typedef enum {
  TB_LOCAL_NO_SOUND = -7, TB_LOCAL_BAD_TIME = -6, TB_LOCAL_STARVED = -5, TB_LOCAL_DEVICE = -4,
  TB_LOCAL_CODEC = -3, TB_LOCAL_INPUT = -2, TB_LOCAL_INVALID = -1,
  TB_LOCAL_WAIT = 0, TB_LOCAL_MORE = 1, TB_LOCAL_DONE = 2
} TbLocalResult;

typedef struct {
  void *ctx;
  /* open prepares a paused sink. close must also be safe after a failed open. */
  int (*open)(void *, uint32_t rate, unsigned channels);
  int (*close)(void *);
  int (*pause)(void *, int paused);
  int16_t *(*acquire)(void *); /* capacity TB_AAC_FRAMES * channels */
  int (*commit)(void *, unsigned frames); /* zero relinquishes the lease */
  unsigned (*pending)(void *); /* cheap queue occupancy, no clock query */
  int (*position)(void *, uint64_t *played, unsigned *pending);
  int (*present)(void *, const TbAvcFrame *, const TbVideoInterval *, uint64_t clock_us);
  int (*audio_available)(void *); /* optional check for media with an audio track */
} TbLocalOutput;

typedef struct {
  TbMediaFileBuffers file;
  TbMediaSessionConfig queues;
  TbAvcMemory avc;
  uint8_t *aac_wrap;
  uint32_t aac_wrap_capacity;
} TbLocalMemory;

typedef struct {
  uint64_t pcm_submitted, pcm_played, padded, trimmed;
  uint32_t video_submitted, shown, dropped, refills, underruns, rebuffers;
} TbLocalStats;

/* Nonblocking, single-consumer callback. IN_FLIGHT must be distinguishable
 * from WAIT (multiplexed input cannot progress until a queue is consumed). */
typedef TbMediaFileResult (*TbLocalPump)(void *, TbMediaSession *, int playing);

typedef struct {
  TbMediaFile input;
  TbLocalPump pump;
  void *pump_context;
  TbAvcDecoder avc;
  TbAacDecoder aac;
  TbLocalOutput sink;
  TbLocalStats stats;
  TbAvcFrame frame;
  TbVideoInterval interval;
  uint64_t audio_anchor, zero_left, clock_us, last_now, paused_at;
  uint64_t tail_at, tail_clock, video_end;
  unsigned audio_slot;
  int have_audio, have_frame, started, paused, tail, video_end_seen, video_done;
  int sink_live, buffering, video_primed;
  TbLocalResult state;
} TbLocalMedia;

/* All calls and synchronous callbacks belong to one media-worker owner.
 * Caller provides stable storage and owns stream. Sink copies/publishes any
 * pixels it needs before present returns. No whole-file loads or threading. */
TbLocalResult tb_local_open(TbLocalMedia *, FILE *, const TbLocalMemory *, const TbLocalOutput *);
/* Same decoder/device path, but queues are initialized from producer metadata.
 * The init box stays immutable; pump never blocks this thread on source I/O. */
TbLocalResult tb_local_open_async(TbLocalMedia *, const TbLocalMemory *, const TbLocalOutput *,
                                  const TbFmp4Track *tracks, uint32_t track_count, uint32_t init_size,
                                  TbLocalPump, void *);
/* One pump at most; at most four PCM blocks and one video decode per step.
 * Audio leads the clock when present. Video-only input uses now_us. */
TbLocalResult tb_local_step(TbLocalMedia *, uint64_t now_us);
TbLocalResult tb_local_pause(TbLocalMedia *, int paused, uint64_t now_us);
/* On sink-close failure retain ownership; caller may retry. */
int tb_local_close(TbLocalMedia *);
#endif
