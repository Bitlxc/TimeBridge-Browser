#ifndef TB_MEDIA_PREFETCH_H
#define TB_MEDIA_PREFETCH_H
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "../src/media_file.h"

typedef struct {
    void *ctx;
    /* Called on the producer only. close must also handle a failed open. */
    int (*open)(void *, int (*cancel)(void *), void *, TbMediaSource *);
    void (*close)(void *);
} TbMediaBackend;

typedef struct {
    HANDLE worker, request, ready;
    volatile LONG state, stop;
    TbMediaBackend backend;
    TbMediaReader reader;
    TbMediaFileBuffers buffers;
    TbMediaFragment fragment;
    TbMediaFileResult result;
} TbMediaPrefetch;

/* One consumer, one producer. Zero initialize. Storage is borrowed until
 * close joins. The original scratch is the only handoff slot; HTTP is never
 * called by the consumer and queues are never touched by the producer. */
int tb_media_prefetch_start(TbMediaPrefetch *, const TbMediaBackend *, const TbMediaFileBuffers *);
TbMediaFileResult tb_media_prefetch_info(TbMediaPrefetch *, const TbFmp4Track **tracks, uint32_t *track_count, uint32_t *size);
TbMediaFileResult tb_media_prefetch_pump(void *, TbMediaSession *, int playing);
/* Optional wakeup (coalesced hint, not a count). Only for the consumer. */
HANDLE tb_media_prefetch_ready(const TbMediaPrefetch *);
/* On a timeout the caller still owns valid handles and backing memory. */
int tb_media_prefetch_close(TbMediaPrefetch *, DWORD timeout);
#endif
