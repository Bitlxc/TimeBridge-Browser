#ifndef TB_MEDIA_SESSION_H
#define TB_MEDIA_SESSION_H
#include "media_queue.h"

#define TB_MEDIA_SESSION_POOL_MIN (1024u * 1024u)
#define TB_MEDIA_SESSION_POOL_MAX (2u * 1024u * 1024u)
#define TB_MEDIA_SESSION_START_US 1000000u
#define TB_MEDIA_SESSION_LOW_US 500000u
#define TB_MEDIA_SESSION_HIGH_US 3000000u
#define TB_MEDIA_SESSION_HIGH_BYTES_PERCENT 80u

typedef enum TbMediaSessionResult {
  TB_MEDIA_SESSION_OK = 0,
  TB_MEDIA_SESSION_INVALID = -1,
  TB_MEDIA_SESSION_FULL = -2,
  TB_MEDIA_SESSION_DISCONTINUITY = -3,
  TB_MEDIA_SESSION_LIMIT = -4
} TbMediaSessionResult;

typedef enum TbMediaSessionInput {
  TB_MEDIA_INPUT_STOP,
  TB_MEDIA_INPUT_READ,
  TB_MEDIA_INPUT_WAIT,
  TB_MEDIA_INPUT_START_BLOCKED
} TbMediaSessionInput;

typedef struct TbMediaSessionConfig {
  uint8_t *pool;
  uint32_t pool_bytes;
  TbFmp4Track tracks[2];
  uint32_t track_bytes[2];
  uint32_t track_max_bytes[2];
  uint64_t track_max_duration_us[2];
  TbMediaQueueItem *items[2];
  uint32_t item_capacity[2];
} TbMediaSessionConfig;

typedef struct TbMediaSession {
  TbMediaQueue queues[2];
  uint32_t video_track_id, audio_track_id;
  uint32_t high_bytes[2];
  uint8_t eof, refilling;
} TbMediaSession;

/* The caller owns pool and descriptor arrays for the full session lifetime.
 * Accepts AVC1 video, optionally paired with AAC-LC audio. */
int tb_media_session_init(TbMediaSession *, const TbMediaSessionConfig *);
int tb_media_session_init_tracks(TbMediaSession *, const TbMediaSessionConfig *, const TbFmp4Track *tracks, uint32_t track_count);
/* Accepts the demuxer's globally DTS-sorted sample list. Both tracks are
 * preflighted before either queue is modified. On FULL, retain the same
 * fragment for retry after draining. LIMIT means it cannot fit even after
 * draining. If startup is blocked by this fragment,
 * the caller must choose a lower startup threshold or fail explicitly.
 * Caller serializes all access, and source and queue storage must be distinct. */
TbMediaSessionResult tb_media_session_enqueue_fragment(
    TbMediaSession *, const uint8_t *, uint32_t, const TbFmp4Sample *,
    uint32_t);
int tb_media_session_ready(const TbMediaSession *);
/* Set playing only after startup. START_BLOCKED requires a source or startup
 * policy change because the next multiplexed read cannot currently be allowed. */
TbMediaSessionInput tb_media_session_input(TbMediaSession *, int playing);
void tb_media_session_mark_eof(TbMediaSession *);
void tb_media_session_reset(TbMediaSession *);

#endif
