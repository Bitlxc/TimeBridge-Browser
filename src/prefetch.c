#include "prefetch.h"

#include <limits.h>

#include "render_layout.h"

#ifdef _WIN32
#include <windows.h>
#include <process.h>
#endif

#if defined(__GNUC__)
#define TB_PREFETCH_RELEASE_U32(p, v) \
    __atomic_store_n((p), (uint32_t)(v), __ATOMIC_RELEASE)
#define TB_PREFETCH_RELEASE_I32(p, v) \
    __atomic_store_n((p), (int)(v), __ATOMIC_RELEASE)
#define TB_PREFETCH_FETCH_ADD_U32(p) \
    __atomic_add_fetch((p), 1U, __ATOMIC_ACQ_REL)
#elif defined(_MSC_VER) && defined(_WIN32)
#define TB_PREFETCH_RELEASE_U32(p, v) \
    InterlockedExchange((volatile LONG *)(p), (LONG)(uint32_t)(v))
#define TB_PREFETCH_RELEASE_I32(p, v) \
    InterlockedExchange((volatile LONG *)(p), (LONG)(v))
#define TB_PREFETCH_FETCH_ADD_U32(p) \
    ((uint32_t)InterlockedIncrement((volatile LONG *)(p)))
#else
#define TB_PREFETCH_RELEASE_U32(p, v) (*(p) = (uint32_t)(v))
#define TB_PREFETCH_RELEASE_I32(p, v) (*(p) = (int)(v))
#define TB_PREFETCH_FETCH_ADD_U32(p) (++*(p))
#endif

static uint32_t tb_prefetch_log2_power(uint32_t value)
{
    uint32_t shift = 0;
    if (value == 0 || (value & (value - 1U)) != 0) {
        return UINT32_MAX;
    }
    while (value > 1U) {
        value >>= 1;
        ++shift;
    }
    return shift;
}

static void tb_prefetch_clear_band(TbPrefetch *job, uint32_t *pixels)
{
    size_t count = (size_t)job->cache->width *
                   (size_t)job->cache->band_height;
    size_t i;
    for (i = 0; i < count; ++i) {
        pixels[i] = job->background;
    }
}

static void tb_prefetch_set_error(TbPrefetch *job, int error)
{
    if (job->error == TB_PREFETCH_OK) {
        job->error = error;
    }
}

static uint32_t *tb_prefetch_open_band(TbPrefetch *job, uint32_t band)
{
    TbBandCache *cache = job->cache;
    uint32_t slot = job->slot_shift != UINT32_MAX
                  ? band & ((uint32_t)cache->band_count - 1U)
                  : band % (uint32_t)cache->band_count;
    uint32_t *pixels;

    if (band > (uint32_t)INT_MAX / (uint32_t)cache->band_height) {
        tb_prefetch_set_error(job, TB_PREFETCH_EINVAL);
        return NULL;
    }
    if (cache->slots[slot].state == TB_BAND_WRITING &&
        cache->slots[slot].tag == band) {
        return cache->pixels + (size_t)slot *
               ((size_t)cache->width * (size_t)cache->band_height);
    }

    /* Any READY collision is forbidden in this first protocol: the document
     * must fit the ring. Never evict a band the UI may still be reading. */
    if (cache->slots[slot].state == TB_BAND_READY) {
        tb_prefetch_set_error(job, TB_PREFETCH_ECACHE);
        return NULL;
    }
    pixels = tb_band_cache_begin(cache, band);
    if (pixels == NULL) {
        tb_prefetch_set_error(job, TB_PREFETCH_ECACHE);
        return NULL;
    }
    tb_prefetch_clear_band(job, pixels);
    return pixels;
}

/* Publish every band before band_limit. Empty gaps are real blank document
 * bands and are cleared/published too, so frontier never skips a region. */
static int tb_prefetch_publish_before(TbPrefetch *job, uint32_t band_limit)
{
    TbBandCache *cache = job->cache;
    uint32_t band = job->frontier_band;

    while (band < band_limit) {
        uint32_t *pixels = tb_prefetch_open_band(job, band);
        if (pixels == NULL) {
            return -1;
        }
        if (!tb_band_cache_publish(cache, band)) {
            tb_prefetch_set_error(job, TB_PREFETCH_ECACHE);
            return -1;
        }
        ++band;
        /* Release pairs with the UI's acquire/volatile frontier read. */
        TB_PREFETCH_RELEASE_U32(&job->frontier_band, band);
    }
    return 0;
}

static void tb_prefetch_line_write(void *user, const TbLineEvent *event)
{
    TbPrefetch *job = (TbPrefetch *)user;
    TbBandCache *cache = job->cache;
    int content_height;
    int baseline;
    int top;
    uint32_t top_band;
    uint32_t bottom_band;
    uint32_t band;

    if (job->error != TB_PREFETCH_OK || tb_prefetch_cancelled(job)) {
        return;
    }

    /* Glyph ink must not exceed line_height. Using the exclusive baseline as
     * bottom makes band ownership independent of the renderer's glyph cache. */
    content_height = TB_FP_TO_INT(job->line_height - 1) + 1;
    baseline = TB_FP_TO_INT(event->baseline_y);
    top = baseline - content_height;
    if (top < 0) {
        top = 0;
    }
    if (baseline <= 0) {
        return;
    }

    if (job->band_shift != UINT32_MAX) {
        top_band = (uint32_t)top >> job->band_shift;
        bottom_band = (uint32_t)(baseline - 1) >> job->band_shift;
    } else {
        top_band = (uint32_t)top / (uint32_t)cache->band_height;
        bottom_band = (uint32_t)(baseline - 1) /
                      (uint32_t)cache->band_height;
    }
    if (top_band < job->frontier_band) {
        tb_prefetch_set_error(job, TB_PREFETCH_ECACHE);
        return;
    }
    if (tb_prefetch_publish_before(job, top_band) != 0) {
        return;
    }

    /* Open/clear every newly touched band, but render the line only once.
     * Slots are contiguous in this no-eviction protocol, so the whole cache is
     * also a normal top-down canvas. This avoids duplicate font lookups and
     * duplicate Y scans when a baseline crosses a band boundary. */
    for (band = top_band; band <= bottom_band; ++band) {
        if (tb_prefetch_open_band(job, band) == NULL) {
            return;
        }
    }
    job->last_band = bottom_band;
    job->has_lines = 1;
    job->document_height = (uint32_t)baseline;

    {
        int result = tb_render_layout_band_at(
            &job->layout, cache->pixels, cache->width, job->content_x,
            0, cache->band_height * cache->band_count);
        if (result != TB_RENDER_OK) {
            job->render_error = result;
            tb_prefetch_set_error(job, TB_PREFETCH_ERENDER);
        }
    }
}

int tb_prefetch_init(TbPrefetch *job,
                     TbBandCache *cache,
                     const TbFixed glyph_width[256],
                     TbFixed max_width,
                     TbFixed line_height,
                     TbFixed first_baseline,
                     TbPrefetchFeed feed,
                     void *user,
                     uint32_t total_units)
{
    int content_height;

    if (job == NULL || cache == NULL || glyph_width == NULL || feed == NULL ||
        cache->pixels == NULL || cache->band_count == 0 ||
        cache->width == 0 || cache->band_height == 0 || max_width <= 0 ||
        line_height <= 0 || first_baseline < 0) {
        return TB_PREFETCH_EINVAL;
    }
    content_height = TB_FP_TO_INT(line_height - 1) + 1;
    if (content_height > cache->band_height ||
        cache->band_count > INT_MAX / cache->band_height) {
        return TB_PREFETCH_EINVAL;
    }

    job->cache = cache;
    job->glyph_width = glyph_width;
    job->max_width = max_width;
    job->line_height = line_height;
    job->first_baseline = first_baseline;
    job->feed = feed;
    job->user = user;
    job->total_units = total_units;
    job->units_done = 0;
    job->frontier_band = 0;
    job->document_height = 0;
    job->epoch = 0;
    job->cancel_requested = 0;
    job->status = TB_PREFETCH_IDLE;
    job->error = TB_PREFETCH_OK;
    job->layout_error = 0;
    job->render_error = TB_RENDER_OK;
    job->source_error = 0;
    job->background = 0xFFF0F0F0U;
    job->content_x = 0;
    job->active_epoch = 0;
    job->last_band = 0;
    job->band_shift = tb_prefetch_log2_power((uint32_t)cache->band_height);
    job->slot_shift = tb_prefetch_log2_power((uint32_t)cache->band_count);
    job->has_lines = 0;
    job->thread = 0;
    return TB_PREFETCH_OK;
}

int tb_prefetch_cancelled(const TbPrefetch *job)
{
    if (job == NULL) {
        return 1;
    }
    return job->cancel_requested || job->epoch != job->active_epoch;
}

int tb_prefetch_run(TbPrefetch *job)
{
    int result;

    if (job == NULL) {
        return TB_PREFETCH_EINVAL;
    }
    if (job->status == TB_PREFETCH_IDLE) {
        job->active_epoch = job->epoch;
        TB_PREFETCH_RELEASE_I32(&job->status, TB_PREFETCH_RUNNING);
    } else if (job->status != TB_PREFETCH_RUNNING) {
        return TB_PREFETCH_EBUSY;
    }

    if (job->content_x < 0 || job->content_x >= job->cache->width) {
        tb_prefetch_set_error(job, TB_PREFETCH_EINVAL);
    }
    result = tb_layout_init(&job->layout, job->max_width, job->line_height,
                            job->first_baseline, job->glyph_width,
                            tb_prefetch_line_write, job);
    if (result != 0) {
        job->layout_error = result;
        tb_prefetch_set_error(job, TB_PREFETCH_ELAYOUT);
    }

    if (job->error == TB_PREFETCH_OK && !tb_prefetch_cancelled(job)) {
        job->source_error = job->feed(job, &job->layout);
        if (job->source_error != 0) {
            tb_prefetch_set_error(job, TB_PREFETCH_ESOURCE);
        }
    }
    if (job->error == TB_PREFETCH_OK && !tb_prefetch_cancelled(job)) {
        result = tb_layout_finish(&job->layout);
        if (result != 0) {
            job->layout_error = result;
            tb_prefetch_set_error(job, TB_PREFETCH_ELAYOUT);
        }
    }
    if (job->error == TB_PREFETCH_OK && !tb_prefetch_cancelled(job) &&
        job->has_lines) {
        (void)tb_prefetch_publish_before(job, job->last_band + 1U);
    }

    if (tb_prefetch_cancelled(job)) {
        tb_prefetch_set_error(job, TB_PREFETCH_ECANCELLED);
        TB_PREFETCH_RELEASE_I32(&job->status, TB_PREFETCH_CANCELLED);
        return job->error;
    }
    if (job->error != TB_PREFETCH_OK) {
        TB_PREFETCH_RELEASE_I32(&job->status, TB_PREFETCH_ERROR);
        return job->error;
    }

    /* Pixel scrolling uses the end of the last published band, not the next
     * empty layout baseline. This also keeps the range exactly cache-backed. */
    if (job->has_lines) {
        job->document_height =
            (job->last_band + 1U) * job->cache->band_height;
    } else {
        job->document_height =
            (uint32_t)TB_FP_TO_INT(job->layout.baseline_y);
    }
    TB_PREFETCH_RELEASE_I32(&job->status, TB_PREFETCH_DONE);
    return TB_PREFETCH_OK;
}

/* floor(value * 1000 / total), value <= total, without a 64-bit product.
 * Consume the ten bits of 1000. quotient/remainder represent the numerator
 * processed so far; doubling and optional addition are overflow-safe because
 * remainder < total and value <= total. */
static uint32_t tb_prefetch_ratio1000(uint32_t value, uint32_t total)
{
    uint32_t quotient = 0;
    uint32_t remainder = 0;
    int bit_index;

    for (bit_index = 9; bit_index >= 0; --bit_index) {
        uint32_t carry = 0;
        if (remainder >= total - remainder) {
            remainder -= total - remainder;
            carry = 1;
        } else {
            remainder += remainder;
        }
        if (((1000U >> bit_index) & 1U) != 0) {
            if (remainder >= total - value) {
                remainder -= total - value;
                ++carry;
            } else {
                remainder += value;
            }
        }
        quotient = quotient * 2U + carry;
    }
    return quotient;
}

uint32_t tb_prefetch_permille(const TbPrefetch *job)
{
    uint32_t value;

    if (job == NULL) {
        return 0;
    }
    if (job->status == TB_PREFETCH_DONE) {
        return 1000;
    }
    if (job->total_units == 0 || job->status == TB_PREFETCH_IDLE) {
        return 0;
    }
    value = job->units_done;
    if (value > job->total_units) {
        value = job->total_units;
    }
    value = tb_prefetch_ratio1000(value, job->total_units);
    if (value > 999U) {
        value = 999U;
    }
    return value;
}

#ifdef _WIN32
static void __cdecl tb_prefetch_thread_main(void *user)
{
    (void)tb_prefetch_run((TbPrefetch *)user);
}
#endif

int tb_prefetch_start(TbPrefetch *job)
{
#ifdef _WIN32
    uintptr_t thread;
    if (job == NULL) {
        return TB_PREFETCH_EINVAL;
    }
    if (job->status != TB_PREFETCH_IDLE || job->thread != 0) {
        return TB_PREFETCH_EBUSY;
    }
    job->active_epoch = job->epoch + 1U;
    TB_PREFETCH_RELEASE_U32(&job->epoch, job->active_epoch);
    TB_PREFETCH_RELEASE_I32(&job->status, TB_PREFETCH_RUNNING);
    thread = _beginthread(tb_prefetch_thread_main, 0, job);
    if (thread == (uintptr_t)-1 || thread == 0) {
        job->thread = 0;
        tb_prefetch_set_error(job, TB_PREFETCH_ETHREAD);
        TB_PREFETCH_RELEASE_I32(&job->status, TB_PREFETCH_ERROR);
        return TB_PREFETCH_ETHREAD;
    }
    job->thread = thread;
    return TB_PREFETCH_OK;
#else
    if (job != NULL) {
        tb_prefetch_set_error(job, TB_PREFETCH_ETHREAD);
    }
    return TB_PREFETCH_ETHREAD;
#endif
}

void tb_prefetch_request_cancel(TbPrefetch *job)
{
    if (job == NULL) {
        return;
    }
    job->cancel_requested = 1;
    (void)TB_PREFETCH_FETCH_ADD_U32(&job->epoch);
}

int tb_prefetch_wait(TbPrefetch *job, uint32_t timeout_ms)
{
#ifdef _WIN32
    DWORD result;
    if (job == NULL || job->thread == 0) {
        return TB_PREFETCH_EINVAL;
    }
    result = WaitForSingleObject((HANDLE)job->thread, (DWORD)timeout_ms);
    if (result == WAIT_TIMEOUT) {
        return 0;
    }
    if (result != WAIT_OBJECT_0) {
        return TB_PREFETCH_ETHREAD;
    }
    CloseHandle((HANDLE)job->thread);
    job->thread = 0;
    return 1;
#else
    (void)job;
    (void)timeout_ms;
    return TB_PREFETCH_ETHREAD;
#endif
}
