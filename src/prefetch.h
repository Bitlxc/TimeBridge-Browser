#ifndef TB_PREFETCH_H
#define TB_PREFETCH_H

#include <stddef.h>
#include <stdint.h>

#include "band_cache.h"
#include "layout.h"

#ifdef __cplusplus
extern "C" {
#endif

enum TbPrefetchStatus {
    TB_PREFETCH_IDLE = 0,
    TB_PREFETCH_RUNNING = 1,
    TB_PREFETCH_DONE = 2,
    TB_PREFETCH_CANCELLED = 3,
    TB_PREFETCH_ERROR = 4
};

enum TbPrefetchError {
    TB_PREFETCH_OK = 0,
    TB_PREFETCH_EINVAL = -1,
    TB_PREFETCH_EBUSY = -2,
    TB_PREFETCH_ECANCELLED = -3,
    TB_PREFETCH_ECACHE = -4,
    TB_PREFETCH_ELAYOUT = -5,
    TB_PREFETCH_ERENDER = -6,
    TB_PREFETCH_ESOURCE = -7,
    TB_PREFETCH_ETHREAD = -8
};

typedef struct TbPrefetch TbPrefetch;

/* Feed the whole source through layout. Return zero on success. The source
 * should check tb_prefetch_cancelled() between chunks for prompt cancellation
 * and may update job->units_done. It must not call tb_layout_finish(). */
typedef int (*TbPrefetchFeed)(TbPrefetch *job, TbLayoutCtx *layout);

struct TbPrefetch {
    TbBandCache *cache;
    const TbFixed *glyph_width;
    TbFixed max_width;
    TbFixed line_height;
    TbFixed first_baseline;
    TbPrefetchFeed feed;
    void *user;

    uint32_t total_units;
    volatile uint32_t units_done;
    volatile uint32_t frontier_band; /* Contiguous published band count. */
    volatile uint32_t document_height;
    volatile uint32_t epoch;
    volatile int cancel_requested;
    volatile int status;

    int error;
    int layout_error;
    int render_error;
    int source_error;
    uint32_t background;
    int content_x; /* Optional left margin in cache pixels; default zero. */

    /* Internal streaming state. One job is one immutable document render. */
    TbLayoutCtx layout;
    uint32_t active_epoch;
    uint32_t last_band;
    uint32_t band_shift; /* UINT32_MAX when band_height is not a power of two. */
    uint32_t slot_shift; /* UINT32_MAX when band_count is not a power of two. */
    int has_lines;
    uintptr_t thread;
};

/* cache storage and glyph_width are owned by the caller and must outlive the
 * job. line_height is also the maximum glyph ink height contract. The initial
 * implementation requires the document to fit cache->band_count; a full ring
 * reports TB_PREFETCH_ECACHE rather than overwriting a visible band. */
int tb_prefetch_init(TbPrefetch *job,
                     TbBandCache *cache,
                     const TbFixed glyph_width[256],
                     TbFixed max_width,
                     TbFixed line_height,
                     TbFixed first_baseline,
                     TbPrefetchFeed feed,
                     void *user,
                     uint32_t total_units);

/* Synchronous deterministic render; also used by the worker thread. */
int tb_prefetch_run(TbPrefetch *job);

/* Win32: one _beginthread worker, no GDI calls in the worker. */
int tb_prefetch_start(TbPrefetch *job);
void tb_prefetch_request_cancel(TbPrefetch *job);
int tb_prefetch_cancelled(const TbPrefetch *job);

/* 1 = thread joined, 0 = timeout, negative = invalid/no active thread. */
int tb_prefetch_wait(TbPrefetch *job, uint32_t timeout_ms);

/* Integer progress without 64-bit arithmetic. Unknown totals report 0 until
 * completion. An unfinished render never reports 1000 permille. */
uint32_t tb_prefetch_permille(const TbPrefetch *job);

#ifdef __cplusplus
}
#endif

#endif
