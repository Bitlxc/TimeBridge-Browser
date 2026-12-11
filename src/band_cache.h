#ifndef TB_BAND_CACHE_H
#define TB_BAND_CACHE_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * TimeBridge band cache: a ring of fixed-height pixel bands over one
 * caller-owned buffer. A background worker writes bands; the UI thread reads
 * them. No allocation, no floating point, no GDI, no global state.
 *
 * Concurrency contract
 *   - Exactly one writer (the layout worker) may call begin/publish/cancel.
 *   - Any number of readers may call lookup/rows_ready/copy_rows/scroll.
 *   - A slot's tag and pixels are written before its state becomes READY;
 *     readers observe READY first, then the pixels behind an acquire fence.
 *   - The writer must not begin() a band whose pixels a reader still uses.
 *     The cache cannot know viewport usage, so that is the caller's job
 *     (typically: keep band_count >= visible bands + 1 and never rewrite a
 *     band that intersects the current viewport). begin_protected() lets the
 *     writer enforce it per call by naming the bands it must not evict.
 *
 * Band numbering
 *   band_index = document_y / band_height, so bands tile the document from
 *   row zero. slot_index = band_index % band_count.
 */

#define TB_BAND_MAX_SLOTS 16

#define TB_BAND_EMPTY   0u
#define TB_BAND_WRITING 1u
#define TB_BAND_READY   2u

typedef struct TbBandSlot {
    uint32_t tag;            /* band_index this slot currently holds */
    volatile uint32_t state; /* TB_BAND_EMPTY / WRITING / READY */
} TbBandSlot;

typedef struct TbBandCache {
    /* Caller-owned, at least band_count * band_height * width uint32_t. */
    uint32_t *pixels;
    /* Row stride in pixels, tightly packed; also the visible row width. */
    int width;
    int band_height;
    int band_count;         /* 1..TB_BAND_MAX_SLOTS */
    TbBandSlot slots[TB_BAND_MAX_SLOTS];
} TbBandCache;

/*
 * Bind cache to a caller-owned pixel buffer.
 * Returns 1 on success, 0 on invalid arguments (nothing is modified then).
 * All slots start EMPTY, so a fresh cache answers no lookups.
 */
int tb_band_cache_init(TbBandCache *cache,
                       uint32_t *pixels,
                       int width,
                       int band_height,
                       int band_count);

/*
 * Start writing one band. Returns the band's first pixel, or NULL when the
 * mapped slot is already WRITING (a previous begin() is still outstanding).
 * A READY slot is recyclable, whether it holds another band (eviction) or the
 * same band (refresh); the state flips to WRITING before any pixel changes, so
 * a reader that has not yet accepted the tag never sees a half-drawn band.
 * Keeping a band that is still displayed is the caller's responsibility.
 */
uint32_t *tb_band_cache_begin(TbBandCache *cache, uint32_t band_index);

/*
 * begin() that refuses to disturb bands the caller still displays.
 * `protected_bands[0 .. protected_count)` is a set of band indices that must
 * keep their pixels; duplicates are allowed and the order is irrelevant.
 *
 * Returns NULL (and leaves the slot word-for-word unchanged: same tag, same
 * state, same pixels) when
 *   - the mapped slot is WRITING, or
 *   - the mapped slot is READY and already holds `band_index` itself (the band
 *     is rendered; there is nothing to do), or
 *   - the mapped slot is READY, holds another band, and that band is listed in
 *     `protected_bands`.
 * A READY slot holding an unprotected band may be evicted, and an EMPTY slot
 * is always writable, so the function returns the band's first pixel then.
 *
 * A non-empty set requires a non-NULL array; (NULL, 0) supplies no protected
 * bands. Unlike plain begin(), an already READY target is still left untouched.
 * Note that protected begin() never refreshes: to
 * re-render a band that is already READY, either call plain begin(), which
 * refreshes in place, or tb_band_cache_cancel() while it is still WRITING.
 */
uint32_t *tb_band_cache_begin_protected(TbBandCache *cache,
                                        uint32_t band_index,
                                        const uint32_t *protected_bands,
                                        size_t protected_count);

/*
 * Publish the band started by the matching begin(). Pixels and tag are made
 * visible before the READY store.
 * Returns 1 on success, 0 when no begin(band_index) is outstanding.
 */
int tb_band_cache_publish(TbBandCache *cache, uint32_t band_index);

/*
 * Abandon an in-progress band, returning its slot to EMPTY. No-op unless
 * begin(band_index) is outstanding.
 */
void tb_band_cache_cancel(TbBandCache *cache, uint32_t band_index);

/*
 * Return the band's pixels when READY, else NULL. The pointer stays valid
 * until the caller allows that band to be rewritten.
 */
const uint32_t *tb_band_cache_lookup(const TbBandCache *cache,
                                     uint32_t band_index);

/*
 * 1 when every band covering [document_y, document_y + height) is READY.
 * height must be positive; a range needing more bands than the cache holds
 * can never be ready and returns 0.
 */
int tb_band_cache_rows_ready(const TbBandCache *cache,
                             uint32_t document_y,
                             int height);

/*
 * Copy height document rows into dest (tightly packed, width pixels/row).
 * Every source band is checked first, so a failure writes nothing and
 * returns 0. Returns 1 on success.
 */
int tb_band_cache_copy_rows(const TbBandCache *cache,
                            uint32_t *dest,
                            uint32_t document_y,
                            int height);

/*
 * Scroll a viewport over the cache.
 *   Small scroll (|delta| < view_height): memmove the still-valid rows and
 *   fetch only the newly exposed strip from the cache.
 *   Large scroll: copy the whole new viewport from the cache.
 * On success returns 1. When any required band is not READY returns 0 and
 * leaves view untouched (readiness is checked before the first write).
 * A no-op scroll (same offset) returns 1.
 */
int tb_band_cache_scroll(const TbBandCache *cache,
                         uint32_t *view,
                         int view_height,
                         int old_offset,
                         int new_offset);

#ifdef __cplusplus
}
#endif

#endif
