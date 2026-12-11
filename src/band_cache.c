#include "band_cache.h"

#include <limits.h>
#include <string.h>

#ifdef TB_USE_X86_COPY
#include "pixel_x86.h"
#endif

/*
 * Memory ordering
 * ---------------
 * The layout worker is the only writer; the UI thread(s) only read. A slot is
 * handed over through its state word:
 *
 *   begin()    : tag <- band, then WRITING   (release store)
 *   publish()  : [pixels already written]    (release store) -> READY
 *   lookup()   : state == READY              (acquire) then tag, then pixels
 *
 * On the Windows 98 target there is no C11 <stdatomic.h> and the CPU is a
 * single-core Pentium III (x86 is already load/load and store/store ordered),
 * so a compiler/CPU fence plus an atomic exchange is enough. Note that
 * `mfence` is an SSE2 instruction and does NOT exist on a Pentium III; the
 * i386 __sync primitives compile to `xchg` / `lock ...` which run on a 386.
 */

#if defined(_MSC_VER)

#include <windows.h>

#define TB_BARRIER() MemoryBarrier()

static __inline void tb_state_store_release(volatile uint32_t *p, uint32_t value)
{
    /* xchg: full fence on x86, safe on every Windows 9x CPU. */
    (void)InterlockedExchange((volatile LONG *)p, (LONG)value);
}

static __inline uint32_t tb_state_load(const volatile uint32_t *p)
{
    return *p;
}

#elif defined(__GNUC__)

#define TB_BARRIER() __sync_synchronize()

static __inline__ void tb_state_store_release(volatile uint32_t *p, uint32_t value)
{
    /* __sync_lock_test_and_set is an xchg on i386: no SSE2, no libatomic. */
    (void)__sync_lock_test_and_set(p, value);
}

static __inline__ uint32_t tb_state_load(const volatile uint32_t *p)
{
    return *p;
}

#else

/* Single-threaded fallback compile (no atomics available). */
#define TB_BARRIER() ((void)0)

static void tb_state_store_release(volatile uint32_t *p, uint32_t value)
{
    *p = value;
}

static uint32_t tb_state_load(const volatile uint32_t *p)
{
    return *p;
}

#endif

/* Keep every band/document row computation inside 31 bits so that no uint32_t
 * intermediate can wrap. Documents are measured in pixels; 2^31 rows is far
 * beyond anything this browser can render. */
#define TB_BAND_MAX_ROW UINT32_C(0x7FFFFFFF)

static const uint32_t *tb_band_base(const TbBandCache *cache, uint32_t slot_index)
{
    return cache->pixels +
           (size_t)slot_index * (size_t)cache->band_height * (size_t)cache->width;
}

static uint32_t *tb_band_base_rw(TbBandCache *cache, uint32_t slot_index)
{
    return cache->pixels +
           (size_t)slot_index * (size_t)cache->band_height * (size_t)cache->width;
}

/* One overlap-safe move spans the entire contiguous run of rows. */
static void tb_copy_words(uint32_t *dst, const uint32_t *src, size_t count)
{
#ifdef TB_USE_X86_COPY
    tb_x86_move_words(dst, src, count);
#else
    memmove(dst, src, count * sizeof(*dst));
#endif
}

/* Resolve [document_y, document_y + height) to a band range.
 * Returns 1 and fills first/last on success, 0 for an unusable range. */
static int tb_band_range(const TbBandCache *cache,
                         uint32_t document_y,
                         int height,
                         uint32_t *first,
                         uint32_t *last)
{
    uint32_t span;
    uint32_t end_y;

    if (height <= 0) {
        return 0;
    }
    if (document_y > TB_BAND_MAX_ROW) {
        return 0;
    }
    span = (uint32_t)height - 1U;
    if (span > TB_BAND_MAX_ROW - document_y) {
        return 0;
    }
    end_y = document_y + span;

    *first = document_y / (uint32_t)cache->band_height;
    *last = end_y / (uint32_t)cache->band_height;
    return 1;
}

/* Check every band in [first, last] and collect its pixel base.
 * Returns the band count (> 0) when all are READY, 0 otherwise.
 * On success a single fence orders the pixel reads of the caller after the
 * state/tag loads, which is all x86 needs and all C requires. */
static int tb_band_prepare(const TbBandCache *cache,
                           uint32_t first,
                           uint32_t last,
                           const uint32_t **bases)
{
    uint32_t count = last - first + 1U;
    uint32_t band_count = (uint32_t)cache->band_count;
    uint32_t slot_index;
    uint32_t i;

    /* More distinct bands than slots can never all be resident at once. */
    if (count > band_count) {
        return 0;
    }

    /* Consecutive bands live in consecutive slots (wrapping), so the slot
     * index is advanced instead of recomputed: one divide per call, none in
     * the loop (a Pentium III divide is ~20 cycles). */
    slot_index = first % band_count;

    for (i = 0; i < count; ++i) {
        const TbBandSlot *slot = &cache->slots[slot_index];

        if (slot->state != TB_BAND_READY) {
            return 0;
        }
        if (slot->tag != first + i) {
            return 0;
        }
        bases[i] = tb_band_base(cache, slot_index);

        if (++slot_index == band_count) {
            slot_index = 0;
        }
    }

    TB_BARRIER();
    return (int)count;
}

int tb_band_cache_init(TbBandCache *cache,
                       uint32_t *pixels,
                       int width,
                       int band_height,
                       int band_count)
{
    size_t rows;
    size_t total;
    int i;

    if (cache == NULL || pixels == NULL) {
        return 0;
    }
    if (width <= 0 || band_height <= 0) {
        return 0;
    }
    if (band_count < 1 || band_count > TB_BAND_MAX_SLOTS) {
        return 0;
    }

    /* band_count * band_height * width must fit in size_t. */
    if ((size_t)band_count > (size_t)((size_t)-1) / (size_t)band_height) {
        return 0;
    }
    rows = (size_t)band_count * (size_t)band_height;
    if (rows > (size_t)((size_t)-1) / (size_t)width) {
        return 0;
    }
    total = rows * (size_t)width;
    if (total == 0) {
        return 0;
    }

    cache->pixels = pixels;
    cache->width = width;
    cache->band_height = band_height;
    cache->band_count = band_count;
    for (i = 0; i < TB_BAND_MAX_SLOTS; ++i) {
        cache->slots[i].tag = 0;
        cache->slots[i].state = TB_BAND_EMPTY;
    }
    return 1;
}

/* Is `tag` listed in a caller-supplied protection set? The set is tiny (one
 * entry per slot at most), so a linear scan beats any hash. */
static int tb_band_tag_protected(const uint32_t *bands, size_t count, uint32_t tag)
{
    size_t i;

    for (i = 0; i < count; ++i) {
        if (bands[i] == tag) {
            return 1;
        }
    }
    return 0;
}

/* Shared begin path.
 *   reject_same : a READY slot already holding `band_index` is refused
 *                 (the band is already rendered and possibly on screen).
 *   bands/count : optional set of tags the slot must not evict.
 * A refused call leaves the slot word-for-word untouched (tag, state, pixels),
 * so a worker can retry later without disturbing readers. */
static uint32_t *tb_band_begin_impl(TbBandCache *cache,
                                    uint32_t band_index,
                                    const uint32_t *bands,
                                    size_t count,
                                    int reject_same)
{
    uint32_t slot_index;
    TbBandSlot *slot;
    uint32_t state;

    if (cache == NULL || cache->pixels == NULL || cache->band_count <= 0) {
        return NULL;
    }

    slot_index = band_index % (uint32_t)cache->band_count;
    slot = &cache->slots[slot_index];

    state = tb_state_load(&slot->state);

    /* Only one writer exists, so a WRITING slot is never ours to reuse. */
    if (state == TB_BAND_WRITING) {
        return NULL;
    }

    if (state == TB_BAND_READY) {
        uint32_t old_tag = slot->tag;

        if (reject_same && old_tag == band_index) {
            return NULL;
        }
        if (count != 0 && tb_band_tag_protected(bands, count, old_tag)) {
            return NULL;
        }
    }
    /* EMPTY, or an unprotected READY slot: recycle it. */

    /* Tag first, then publish the WRITING state: a reader that still sees an
     * old READY keeps the old tag, so it never reads a half-relabelled slot. */
    slot->tag = band_index;
    TB_BARRIER();
    tb_state_store_release(&slot->state, TB_BAND_WRITING);

    return tb_band_base_rw(cache, slot_index);
}

uint32_t *tb_band_cache_begin(TbBandCache *cache, uint32_t band_index)
{
    /* Unprotected begin: re-beginning a READY band refreshes it in place. */
    return tb_band_begin_impl(cache, band_index, NULL, 0, 0);
}

uint32_t *tb_band_cache_begin_protected(TbBandCache *cache,
                                        uint32_t band_index,
                                        const uint32_t *protected_bands,
                                        size_t protected_count)
{
    /* A non-empty set needs a real array: passing NULL there is a caller bug,
     * not "protect nothing". */
    if (protected_count != 0 && protected_bands == NULL) {
        return NULL;
    }
    return tb_band_begin_impl(cache, band_index, protected_bands,
                              protected_count, 1);
}

int tb_band_cache_publish(TbBandCache *cache, uint32_t band_index)
{
    uint32_t slot_index;
    TbBandSlot *slot;

    if (cache == NULL || cache->pixels == NULL || cache->band_count <= 0) {
        return 0;
    }

    slot_index = band_index % (uint32_t)cache->band_count;
    slot = &cache->slots[slot_index];

    if (tb_state_load(&slot->state) != TB_BAND_WRITING) {
        return 0;
    }
    if (slot->tag != band_index) {
        return 0;
    }

    /* Pixels and tag are already in memory; release the READY state last. */
    TB_BARRIER();
    tb_state_store_release(&slot->state, TB_BAND_READY);
    return 1;
}

void tb_band_cache_cancel(TbBandCache *cache, uint32_t band_index)
{
    uint32_t slot_index;
    TbBandSlot *slot;

    if (cache == NULL || cache->pixels == NULL || cache->band_count <= 0) {
        return;
    }

    slot_index = band_index % (uint32_t)cache->band_count;
    slot = &cache->slots[slot_index];

    if (tb_state_load(&slot->state) != TB_BAND_WRITING) {
        return;
    }
    if (slot->tag != band_index) {
        return;
    }

    tb_state_store_release(&slot->state, TB_BAND_EMPTY);
    slot->tag = 0;
}

const uint32_t *tb_band_cache_lookup(const TbBandCache *cache, uint32_t band_index)
{
    uint32_t slot_index;
    const TbBandSlot *slot;

    if (cache == NULL || cache->pixels == NULL || cache->band_count <= 0) {
        return NULL;
    }

    slot_index = band_index % (uint32_t)cache->band_count;
    slot = &cache->slots[slot_index];

    if (tb_state_load(&slot->state) != TB_BAND_READY) {
        return NULL;
    }
    if (slot->tag != band_index) {
        return NULL;
    }

    /* Order the caller's pixel reads after the READY observation. */
    TB_BARRIER();
    return tb_band_base(cache, slot_index);
}

int tb_band_cache_rows_ready(const TbBandCache *cache,
                             uint32_t document_y,
                             int height)
{
    const uint32_t *bases[TB_BAND_MAX_SLOTS];
    uint32_t first;
    uint32_t last;

    if (cache == NULL || cache->pixels == NULL || cache->band_count <= 0) {
        return 0;
    }
    if (!tb_band_range(cache, document_y, height, &first, &last)) {
        return 0;
    }
    return tb_band_prepare(cache, first, last, bases) != 0;
}

int tb_band_cache_copy_rows(const TbBandCache *cache,
                            uint32_t *dest,
                            uint32_t document_y,
                            int height)
{
    const uint32_t *bases[TB_BAND_MAX_SLOTS];
    uint32_t first;
    uint32_t last;
    uint32_t count;
    uint32_t i;
    uint32_t band_height;
    uint32_t end_y;

    if (cache == NULL || cache->pixels == NULL || cache->band_count <= 0) {
        return 0;
    }
    if (dest == NULL) {
        return 0;
    }
    if (!tb_band_range(cache, document_y, height, &first, &last)) {
        return 0;
    }

    /* Preflight every band before touching dest: all-or-nothing. */
    count = (uint32_t)tb_band_prepare(cache, first, last, bases);
    if (count == 0) {
        return 0;
    }

    band_height = (uint32_t)cache->band_height;
    end_y = document_y + (uint32_t)height - 1U;

    for (i = 0; i < count; ++i) {
        uint32_t band = first + i;
        uint32_t band_start = band * band_height;
        uint32_t band_end = band_start + band_height - 1U;
        uint32_t from_y = document_y > band_start ? document_y : band_start;
        uint32_t to_y = end_y < band_end ? end_y : band_end;
        size_t rows = (size_t)(to_y - from_y) + 1U;
        const uint32_t *src =
            bases[i] + (size_t)(from_y - band_start) * (size_t)cache->width;
        uint32_t *dst =
            dest + (size_t)(from_y - document_y) * (size_t)cache->width;

        tb_copy_words(dst, src, rows * (size_t)cache->width);
    }
    return 1;
}

int tb_band_cache_scroll(const TbBandCache *cache,
                         uint32_t *view,
                         int view_height,
                         int old_offset,
                         int new_offset)
{
    int distance;

    if (cache == NULL || cache->pixels == NULL || cache->band_count <= 0) {
        return 0;
    }
    if (view == NULL || view_height <= 0) {
        return 0;
    }
    if (old_offset < 0 || new_offset < 0) {
        return 0;
    }
    /* Keep new_offset + view_height inside int. Offsets are int, so both stay
     * within TB_BAND_MAX_ROW and cannot wrap when widened to uint32_t. */
    if (new_offset > INT_MAX - view_height) {
        return 0;
    }

    if (new_offset == old_offset) {
        return 1;
    }

    if (new_offset > old_offset) {
        distance = new_offset - old_offset;
        if (distance >= view_height) {
            /* Big jump: nothing survives, the whole viewport comes from bands. */
            return tb_band_cache_copy_rows(cache, view, (uint32_t)new_offset,
                                           view_height);
        }

        /* Small scroll down: rows [old+vh, new+vh) are the newly exposed ones. */
        if (!tb_band_cache_rows_ready(cache,
                                      (uint32_t)(old_offset + view_height),
                                      distance)) {
            return 0;
        }
        tb_copy_words(view, view + (size_t)distance * (size_t)cache->width,
                      (size_t)cache->width * (size_t)(view_height - distance));
        return tb_band_cache_copy_rows(
            cache,
            view + (size_t)(view_height - distance) * (size_t)cache->width,
            (uint32_t)(old_offset + view_height),
            distance);
    }

    distance = old_offset - new_offset;
    if (distance >= view_height) {
        /* Big jump up: refill the whole viewport from bands. */
        return tb_band_cache_copy_rows(cache, view, (uint32_t)new_offset,
                                       view_height);
    }

    /* Small scroll up: rows [new, old) become visible at the top. */
    if (!tb_band_cache_rows_ready(cache, (uint32_t)new_offset, distance)) {
        return 0;
    }
    tb_copy_words(view + (size_t)distance * (size_t)cache->width, view,
                  (size_t)cache->width * (size_t)(view_height - distance));
    return tb_band_cache_copy_rows(cache, view, (uint32_t)new_offset, distance);
}
