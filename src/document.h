#ifndef TB_DOCUMENT_H
#define TB_DOCUMENT_H

#include <stddef.h>
#include <stdint.h>

#include "band_cache.h"
#include "layout.h"
#include "line_index.h"

#ifdef __cplusplus
extern "C" {
#endif

enum TbDocumentError {
    TB_DOCUMENT_OK = 0,
    TB_DOCUMENT_EINVAL = -1,
    TB_DOCUMENT_ELAYOUT = -2,
    TB_DOCUMENT_EINDEX = -3,
    TB_DOCUMENT_ECACHE = -4,
    TB_DOCUMENT_ERENDER = -5,
    TB_DOCUMENT_ERANGE = -6,
    TB_DOCUMENT_ECANCEL = -7
};

/* A flat source-backed document, not a DOM and not a retained render tree.
 * The caller owns all storage. The original source must remain immutable and
 * outlive this object because cache misses replay it from a checkpoint.
 * All operations belong to one owner thread. Glyph bitmap height must not
 * exceed floor(line_height); glyph metrics and content_x stay fixed in use. */
typedef struct TbDocument {
    const char *source;
    size_t source_length;
    size_t position;
    const TbFixed *glyph_width;
    TbFixed max_width;
    TbFixed line_height;
    TbFixed first_baseline;

    TbLineIndex lines;
    TbLayoutCheckpoint *checkpoints;
    size_t checkpoint_capacity;
    size_t checkpoint_count;
    size_t checkpoint_interval_lines;
    uint32_t next_checkpoint_line;

    TbBandCache *cache;
    uint32_t background;
    int content_x;
    int finished;
    int error;
    int render_error;
    volatile uint32_t indexed_height;
    volatile uint32_t *cancel;

    TbLayoutCtx layout;
    TbLayoutCtx replay;
    uint32_t *target_pixels;
    uint32_t target_band;
    int replaying;
} TbDocument;

int tb_document_init(TbDocument *document,
                     const char *source,
                     size_t source_length,
                     const TbFixed glyph_width[256],
                     TbFixed max_width,
                     TbFixed line_height,
                     TbFixed first_baseline,
                     TbBandCache *cache,
                     TbLineRecord *line_storage,
                     size_t line_capacity,
                     TbLayoutCheckpoint *checkpoint_storage,
                     size_t checkpoint_capacity,
                     size_t checkpoint_interval_lines);

/* Optional cancellation flag shared with a worker. It is checked between
 * source chunks, never while a layout event or GDI resource is active. */
void tb_document_set_cancel(TbDocument *document, volatile uint32_t *cancel);

/* Feed at most max_bytes from the immutable source and update the flat index.
 * Checkpoints are taken between chunks in NORMAL state. finished becomes 1
 * after the final line is committed. Errors are sticky for the source pass. */
int tb_document_step(TbDocument *document, size_t max_bytes);

/* Convenience synchronous driver; chunk_size must be nonzero. */
int tb_document_build(TbDocument *document, size_t chunk_size);

/* Make one band READY. A miss restores the nearest checkpoint recorded when
 * the first intersecting line began, replays source, and renders only that
 * band. Protected resident bands are never evicted. ECACHE is retryable. */
int tb_document_ensure_band(TbDocument *document,
                            uint32_t band_index,
                            const uint32_t *protected_bands,
                            size_t protected_count);

/* Ensure every band intersecting [document_y, document_y + height). The new
 * range is added to the caller's protection set while it is being prepared. */
int tb_document_ensure_range(TbDocument *document,
                             uint32_t document_y,
                             int height,
                             const uint32_t *protected_bands,
                             size_t protected_count);

#ifdef __cplusplus
}
#endif

#endif
