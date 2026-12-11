#include <stdio.h>
#include <string.h>

#include "../demo/font8x8.h"
#include "../src/band_cache.h"
#include "../src/prefetch.h"
#include "../src/render_layout.h"
#include "../src/scroll_view.h"

#define BENCH_WIDTH 1024
#define BENCH_HEIGHT 2048
#define BENCH_BAND_HEIGHT 256
#define BENCH_BAND_COUNT 8
#define BENCH_VIEW_HEIGHT 768
#define BENCH_REPEATS 8
#define BENCH_ITERATIONS 15

static uint32_t g_full[BENCH_WIDTH * BENCH_HEIGHT];
static uint32_t g_bands[BENCH_WIDTH * BENCH_HEIGHT];
static uint32_t g_view_a[BENCH_WIDTH * BENCH_VIEW_HEIGHT];
static uint32_t g_view_b[BENCH_WIDTH * BENCH_VIEW_HEIGHT];
static TbFixed g_widths[256];
static TbPrefetch *g_active_job;
static uint64_t g_bench_start;
static uint64_t g_first_screen_elapsed;

static const char g_text[] =
    "TimeBridge: Fixed-point inline flow, streaming chunks, "
    "and SWAR alpha blending on vintage hardware. "
    "An extraordinarily long word will overflow its own line without breaking. "
    "This document is laid out once; scrolling only moves pixels.";

typedef struct BenchSource {
    size_t position;
    int repeat;
} BenchSource;

static uint64_t rdtsc(void)
{
    uint32_t low;
    uint32_t high;
    __asm__ __volatile__("rdtsc" : "=a"(low), "=d"(high) : : "memory");
    return ((uint64_t)high << 32) | low;
}

static void note_first_screen(void)
{
    if (g_active_job != NULL && g_first_screen_elapsed == 0 &&
        g_active_job->frontier_band * BENCH_BAND_HEIGHT >=
            BENCH_VIEW_HEIGHT) {
        g_first_screen_elapsed = rdtsc() - g_bench_start;
    }
}

static int feed_layout(BenchSource *source, TbLayoutCtx *layout,
                       volatile uint32_t *units_done)
{
    size_t text_length = sizeof(g_text) - 1U;
    while (source->repeat < BENCH_REPEATS) {
        size_t remaining = text_length - source->position;
        size_t amount = remaining < 17U ? remaining : 17U;
        int result;
        if (amount != 0) {
            result = tb_layout_feed(layout, g_text + source->position, amount);
            if (result != 0) {
                return result;
            }
            source->position += amount;
            if (units_done != NULL) {
                *units_done += (uint32_t)amount;
            }
            note_first_screen();
            continue;
        }
        source->position = 0;
        ++source->repeat;
        if (source->repeat < BENCH_REPEATS) {
            result = tb_layout_feed(layout, " ", 1);
            if (result != 0) {
                return result;
            }
            if (units_done != NULL) {
                ++*units_done;
            }
            note_first_screen();
        }
    }
    return 0;
}

static int prefetch_feed(TbPrefetch *job, TbLayoutCtx *layout)
{
    int result;
    g_active_job = job;
    result = feed_layout((BenchSource *)job->user, layout, &job->units_done);
    g_active_job = NULL;
    return result;
}

static int render_full(void)
{
    TbLayoutCtx layout;
    TbRenderTarget target;
    BenchSource source;
    size_t i;
    int result;

    for (i = 0; i < BENCH_WIDTH * BENCH_HEIGHT; ++i) {
        g_full[i] = 0xFFF0F0F0U;
    }
    source.position = 0;
    source.repeat = 0;
    target.layout = &layout;
    target.canvas = g_full;
    target.stride = BENCH_WIDTH;
    target.error = TB_RENDER_OK;
    result = tb_layout_init(&layout, TB_FP_FROM_INT(600), TB_FP_FROM_INT(32),
                            TB_FP_FROM_INT(88), g_widths,
                            tb_render_target_write, &target);
    if (result != 0) {
        return result;
    }
    result = feed_layout(&source, &layout, NULL);
    if (result == 0) {
        result = tb_layout_finish(&layout);
    }
    if (target.error != TB_RENDER_OK) {
        return target.error;
    }
    return result;
}

static int render_banded(TbBandCache *cache, TbPrefetch *job,
                         BenchSource *source)
{
    int result;
    if (!tb_band_cache_init(cache, g_bands, BENCH_WIDTH,
                            BENCH_BAND_HEIGHT, BENCH_BAND_COUNT)) {
        return -100;
    }
    source->position = 0;
    source->repeat = 0;
    result = tb_prefetch_init(job, cache, g_widths, TB_FP_FROM_INT(600),
                              TB_FP_FROM_INT(32), TB_FP_FROM_INT(88),
                              prefetch_feed, source,
                              (uint32_t)((sizeof(g_text) - 1U) *
                                         BENCH_REPEATS + BENCH_REPEATS - 1));
    if (result != 0) {
        return result;
    }
    job->background = 0xFFF0F0F0U;
    g_first_screen_elapsed = 0;
    g_bench_start = rdtsc();
    return tb_prefetch_run(job);
}

static int compare_documents(TbBandCache *cache, uint32_t height)
{
    (void)cache;
    /* Eight slots are contiguous and this document never wraps the ring. */
    return height <= BENCH_HEIGHT &&
           memcmp(g_bands, g_full,
                  sizeof(uint32_t) * BENCH_WIDTH * (size_t)height) == 0;
}

static void bench_render(void)
{
    TbBandCache cache;
    TbPrefetch job;
    BenchSource source;
    uint64_t full_min = ~(uint64_t)0;
    uint64_t band_min = ~(uint64_t)0;
    uint64_t first_min = ~(uint64_t)0;
    uint64_t start;
    uint64_t elapsed;
    int i;

    if (render_full() != 0) {
        printf("full render failed\n");
        return;
    }
    if (render_banded(&cache, &job, &source) != 0 ||
        !compare_documents(&cache, job.document_height)) {
        printf("banded render/equality failed: %d\n", job.error);
        return;
    }

    for (i = 0; i < BENCH_ITERATIONS; ++i) {
        start = rdtsc();
        if (render_full() != 0) {
            printf("full benchmark iteration failed\n");
            return;
        }
        elapsed = rdtsc() - start;
        if (elapsed < full_min) {
            full_min = elapsed;
        }

        start = rdtsc();
        if (render_banded(&cache, &job, &source) != 0) {
            printf("banded benchmark iteration failed: %d\n", job.error);
            return;
        }
        elapsed = rdtsc() - start;
        if (elapsed < band_min) {
            band_min = elapsed;
        }
        if (g_first_screen_elapsed == 0) {
            printf("first-screen frontier was not observed\n");
            return;
        }
        if (g_first_screen_elapsed < first_min) {
            first_min = g_first_screen_elapsed;
        }
    }
    if (band_min == 0) {
        band_min = 1;
    }
    printf("render min cycles: full=%llu banded=%llu full/banded x100=%llu\n",
           (unsigned long long)full_min, (unsigned long long)band_min,
           (unsigned long long)(full_min * 100U / band_min));
    if (first_min == 0) {
        first_min = 1;
    }
    printf("first-screen ready cycles: full-document=%llu banded-frontier=%llu "
           "full/banded x100=%llu\n",
           (unsigned long long)full_min, (unsigned long long)first_min,
           (unsigned long long)(full_min * 100U / first_min));

    /* Small scroll: retained memmove plus one exposed strip. */
    {
        uint64_t old_min = ~(uint64_t)0;
        uint64_t new_min = ~(uint64_t)0;
        int old_offset = 0;
        int new_offset = 48;
        (void)tb_scroll_view(g_view_a, BENCH_WIDTH, BENCH_VIEW_HEIGHT,
                             g_full, old_offset, new_offset);
        if (!tb_band_cache_scroll(&cache, g_view_b, BENCH_VIEW_HEIGHT,
                                  old_offset, new_offset) ||
            memcmp(g_view_a, g_view_b,
                   sizeof(g_view_a)) != 0) {
            printf("scroll equality failed\n");
            return;
        }
        for (i = 0; i < 100; ++i) {
            int from = (i & 1) ? 48 : 0;
            int to = (i & 1) ? 0 : 48;
            start = rdtsc();
            tb_scroll_view(g_view_a, BENCH_WIDTH, BENCH_VIEW_HEIGHT,
                           g_full, from, to);
            elapsed = rdtsc() - start;
            if (elapsed < old_min) {
                old_min = elapsed;
            }
            start = rdtsc();
            if (!tb_band_cache_scroll(&cache, g_view_b, BENCH_VIEW_HEIGHT,
                                      from, to)) {
                printf("band scroll benchmark failed\n");
                return;
            }
            elapsed = rdtsc() - start;
            if (elapsed < new_min) {
                new_min = elapsed;
            }
        }
        if (new_min == 0) {
            new_min = 1;
        }
        printf("scroll 48px min cycles: full-cache=%llu band-cache=%llu "
               "old/new x100=%llu\n",
               (unsigned long long)old_min, (unsigned long long)new_min,
               (unsigned long long)(old_min * 100U / new_min));
    }
}

int main(void)
{
    int c;
    demo_font_init();
    for (c = 0; c < 256; ++c) {
        g_widths[c] = TB_FP_FROM_INT((c >= 0x20 && c <= 0x7e)
                                     ? DEMO_FONT_ADVANCE : 0);
    }
    bench_render();
    return 0;
}
