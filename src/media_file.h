#ifndef TB_MEDIA_FILE_H
#define TB_MEDIA_FILE_H

#include "media_session.h"
#include <stdio.h>

#define TB_MEDIA_FILE_INIT_MAX (256u * 1024u)
#define TB_MEDIA_FILE_FRAGMENT_MAX (1024u * 1024u)

typedef enum TbMediaFileResult {
  TB_MEDIA_FILE_INVALID = -1,
  TB_MEDIA_FILE_IO_ERROR = -2,
  TB_MEDIA_FILE_LIMIT = -3,
  TB_MEDIA_FILE_DISCONTINUITY = -4,
  TB_MEDIA_FILE_EOF = 0,
  TB_MEDIA_FILE_OK = 1,
  TB_MEDIA_FILE_WAIT = 2,
  TB_MEDIA_FILE_START_BLOCKED = 3,
  TB_MEDIA_FILE_IN_FLIGHT = 4
} TbMediaFileResult;

typedef struct TbMediaFileBuffers {
  uint8_t *init, *fragment;
  TbFmp4Sample *samples;
  uint32_t init_capacity, fragment_capacity, sample_capacity;
} TbMediaFileBuffers;

/* Source with a known, immutable byte length. The demuxer reads in ascending
 * order and may skip boxes. read_at succeeds only after filling the request.
 * finish optionally checks a skipped tail before EOF. Failed scratch reads
 * are discarded, never enqueued. Borrowed for one owner. */
typedef struct {
  void *ctx;
  uint32_t length;
  int (*read_at)(void *, uint32_t offset, uint8_t *dst, uint32_t bytes);
  int (*finish)(void *);
} TbMediaSource;

typedef struct {
  FILE *stream;
  TbMediaSource source;
  TbMediaFileBuffers buffers;
  TbFmp4Track tracks[2];
  uint32_t file_size, offset, init_size, stream_pos, track_count;
  TbMediaFileResult status;
} TbMediaReader;

typedef struct {
  const uint8_t *data;
  const TbFmp4Sample *samples;
  uint32_t size, count;
  int last;
} TbMediaFragment;

typedef struct TbMediaFile {
  TbMediaReader reader;
  TbMediaSession session;
  TbMediaFragment fragment;
  TbMediaFileResult status;
} TbMediaFile;

/* Reader-only interface. A single owner opens and pulls; init bytes never
 * change, and a successful fragment borrows scratch until the next pull. */
TbMediaFileResult tb_media_reader_open(TbMediaReader *, const TbMediaSource *,
                                       const TbMediaFileBuffers *);
TbMediaFileResult tb_media_reader_pull(TbMediaReader *, TbMediaFragment *);
/* Preflight and publish a whole fragment, or leave both queues untouched. */
TbMediaFileResult tb_media_fragment_commit(TbMediaSession *, const TbMediaFragment *, int playing);

/* Borrows a seekable binary file and distinct fixed storage until the caller
 * stops using the reader. Init bytes stay stable for the codec configuration.
 * queue_config supplies storage policy; tracks are read from the file. */
TbMediaFileResult tb_media_file_init(TbMediaFile *, FILE *,
                                    const TbMediaFileBuffers *,
                                    const TbMediaSessionConfig *queue_config);
TbMediaFileResult tb_media_source_init(TbMediaFile *, const TbMediaSource *,
                                      const TbMediaFileBuffers *, const TbMediaSessionConfig *);
/* One synchronous fragment at most. Call from the media worker. WAIT preserves
 * any parsed fragment for retry after consumption. START_BLOCKED requires
 * a startup policy decision. Negative results and EOF are terminal. */
TbMediaFileResult tb_media_file_pump(TbMediaFile *, int playing);

#endif
