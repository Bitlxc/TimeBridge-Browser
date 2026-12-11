/* Standalone benchmark. Build from the repository root, e.g. with i686 GCC:
 * gcc -std=c99 -O3 -march=pentium3 -Wall -Wextra -Werror tests/bench_document.c
 *     src/document.c src/line_index.c src/band_cache.c src/layout.c
 *     src/render_layout.c src/glyph_swar.c demo/font8x8.c -o bench_document.exe
 * Run on one host and compare intervals within that run. Cold means absent
 * from the document's band cache, not flushed from the CPU's caches.
 */
#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#else
#include <time.h>
#endif

#include "../demo/font8x8.h"
#include "../src/document.h"
#include "../src/render_layout.h"

#define WIDTH 512
#define BAND_HEIGHT 240
#define BAND_PIXELS (WIDTH * BAND_HEIGHT)
#define LINE_HEIGHT 32
#define BUILD_CHUNK 17
#define SOURCE_BYTES 20000
#define MAX_LINES 1020
#define SAMPLES 1024
#define BACKGROUND UINT32_C(0xFFF0F0F0)

#define CHECK(x) do { if (!(x)) { \
    fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #x); return 1; \
} } while (0)

static char g_source[SOURCE_BYTES];
static TbFixed g_widths[256];
static TbDocument g_document;
static TbBandCache g_cache;
static TbLineRecord g_lines[MAX_LINES];
static TbLayoutCheckpoint g_checkpoints[MAX_LINES];
static uint32_t g_pixels[BAND_PIXELS];
static uint32_t g_reference[WIDTH * (MAX_LINES * LINE_HEIGHT + BAND_HEIGHT)];
static uint64_t g_ticks[SAMPLES];

static uint32_t next_random(uint32_t *state)
{
    *state = *state * UINT32_C(1664525) + UINT32_C(1013904223);
    return *state;
}

static void prepare(void)
{
    static const char *const words[] = {
        "alpha ", "beta  ", "stream ", "checkpoint ", "pixel ",
        "deterministic ", "band ", "restore ", "The quick brown fox ",
        "0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ "
    };
    uint32_t state = UINT32_C(0xA701AF12);
    size_t pos = 0;
    size_t i;

    demo_font_init();
    for (i = 0; i < sizeof(g_widths) / sizeof(g_widths[0]); ++i) {
        g_widths[i] = TB_FP_FROM_INT(DEMO_FONT_ADVANCE);
    }
    while (pos < sizeof(g_source)) {
        const char *word = words[(next_random(&state) >> 16) %
                                 (sizeof(words) / sizeof(words[0]))];
        size_t len = strlen(word);
        if (len > sizeof(g_source) - pos) {
            len = sizeof(g_source) - pos;
        }
        memcpy(g_source + pos, word, len);
        pos += len;
    }
}

static int build_reference(size_t *line_count)
{
    TbLayoutCtx layout;
    TbRenderTarget target;
    size_t i;

    for (i = 0; i < sizeof(g_reference) / sizeof(g_reference[0]); ++i) {
        g_reference[i] = BACKGROUND;
    }
    target.layout = &layout;
    target.canvas = g_reference;
    target.stride = WIDTH;
    target.error = TB_RENDER_OK;
    CHECK(tb_layout_init(&layout, TB_FP_FROM_INT(WIDTH),
                         TB_FP_FROM_INT(LINE_HEIGHT), TB_FP_FROM_INT(LINE_HEIGHT),
                         g_widths, tb_render_target_write, &target) == TB_LAYOUT_OK);
    CHECK(tb_layout_feed(&layout, g_source, sizeof(g_source)) == TB_LAYOUT_OK);
    CHECK(tb_layout_finish(&layout) == TB_LAYOUT_OK);
    CHECK(target.error == TB_RENDER_OK);
    *line_count = layout.line_index;
    CHECK(*line_count > 256 && *line_count < MAX_LINES);
    return 0;
}

static int reset_cache(void)
{
    return tb_band_cache_init(&g_cache, g_pixels, WIDTH, BAND_HEIGHT, 1);
}

static int verify_bands(uint32_t band_count, size_t interval)
{
    uint32_t band;
    for (band = 0; band < band_count; ++band) {
        const uint32_t *pixels;
        const uint32_t *expected = g_reference + (size_t)band * BAND_PIXELS;
        size_t i;
        CHECK(tb_band_cache_lookup(&g_cache, band) == NULL);
        CHECK(tb_document_ensure_band(&g_document, band, NULL, 0) == TB_DOCUMENT_OK);
        pixels = tb_band_cache_lookup(&g_cache, band);
        CHECK(pixels != NULL);
        if (memcmp(pixels, expected, sizeof(g_pixels)) == 0) {
            continue;
        }
        for (i = 0; i < BAND_PIXELS; ++i) {
            if (pixels[i] != expected[i]) {
                fprintf(stderr, "interval=%lu band=%lu x=%lu y=%lu: %08lX != %08lX\n",
                        (unsigned long)interval, (unsigned long)band,
                        (unsigned long)(i % WIDTH),
                        (unsigned long)(band * BAND_HEIGHT + i / WIDTH),
                        (unsigned long)pixels[i], (unsigned long)expected[i]);
                return 1;
            }
        }
    }
    return 0;
}

static uint64_t ticks_per_second(void)
{
#ifdef _WIN32
    LARGE_INTEGER freq;
    return QueryPerformanceFrequency(&freq) ? (uint64_t)freq.QuadPart : 0;
#else
    return UINT64_C(1000000000);
#endif
}

static uint64_t now(void)
{
#ifdef _WIN32
    LARGE_INTEGER ticks;
    return QueryPerformanceCounter(&ticks) ? (uint64_t)ticks.QuadPart : 0;
#else
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0) {
        return 0;
    }
    return (uint64_t)ts.tv_sec * UINT64_C(1000000000) + (uint64_t)ts.tv_nsec;
#endif
}

static int compare_ticks(const void *a, const void *b)
{
    uint64_t x = *(const uint64_t *)a;
    uint64_t y = *(const uint64_t *)b;
    return (x > y) - (x < y);
}

static int benchmark(size_t interval, size_t line_count, uint32_t band_count,
                     double us_per_tick)
{
    const size_t checkpoint_capacity = interval == 0 ? 1U : MAX_LINES;
    uint32_t state = UINT32_C(0x12345678);
    uint64_t total = 0;
    size_t i;

    CHECK(reset_cache());
    CHECK(tb_document_init(&g_document, g_source, sizeof(g_source), g_widths,
                           TB_FP_FROM_INT(WIDTH), TB_FP_FROM_INT(LINE_HEIGHT),
                           TB_FP_FROM_INT(LINE_HEIGHT), &g_cache, g_lines,
                           MAX_LINES, g_checkpoints, checkpoint_capacity,
                           interval == 0 ? line_count : interval) == TB_DOCUMENT_OK);
    CHECK(tb_document_build(&g_document, BUILD_CHUNK) == TB_DOCUMENT_OK);
    CHECK(g_document.lines.count == line_count);
    CHECK(interval == 0 ? g_document.checkpoint_count == 1U :
                         g_document.checkpoint_count > 1U);
    CHECK(verify_bands(band_count, interval) == 0);

    for (i = 0; i < SAMPLES; ++i) {
        uint32_t band = (next_random(&state) >> 16) % band_count;
        uint64_t start, end;
        int result;
        /* Exclude cache resets, index construction, and pixel checks. */
        CHECK(reset_cache());
        start = now();
        result = tb_document_ensure_band(&g_document, band, NULL, 0);
        end = now();
        CHECK(result == TB_DOCUMENT_OK);
        CHECK(start != 0 && end >= start);
        g_ticks[i] = end - start;
        total += g_ticks[i];
    }
    qsort(g_ticks, SAMPLES, sizeof(g_ticks[0]), compare_ticks);
    if (interval != 0) {
        printf("%8lu", (unsigned long)interval);
    } else {
        printf("%8s", "start");
    }
    printf(" %11lu %10lu %10.2f %10.2f %10.2f %10.2f\n",
           (unsigned long)g_document.checkpoint_count,
           (unsigned long)(g_document.checkpoint_count * sizeof(g_checkpoints[0])),
           (double)total * us_per_tick / SAMPLES,
           (double)g_ticks[(SAMPLES + 1U) / 2U - 1U] * us_per_tick,
           (double)g_ticks[(SAMPLES * 95U + 99U) / 100U - 1U] * us_per_tick,
           (double)g_ticks[SAMPLES - 1U] * us_per_tick);
    return 0;
}

int main(void)
{
    static const size_t intervals[] = { 8, 16, 32, 64, 128, 256, 0 };
    uint64_t frequency = ticks_per_second();
    size_t line_count;
    uint32_t band_count;
    size_t i;

    CHECK(frequency != 0);
    prepare();
    CHECK(build_reference(&line_count) == 0);
    band_count = (uint32_t)((line_count * LINE_HEIGHT + BAND_HEIGHT - 1U) /
                            BAND_HEIGHT);
    printf("Host (%lu-bit build; not a Pentium III measurement)\n",
           (unsigned long)(sizeof(void *) * 8U));
    printf("%lu source bytes, %lu lines, %lu bands (%dx%d), %d cold requests per interval\n",
           (unsigned long)sizeof(g_source), (unsigned long)line_count,
           (unsigned long)band_count, WIDTH, BAND_HEIGHT, SAMPLES);
    puts("Interval  Checkpoints Live bytes    Mean us     P50 us     P95 us     Max us");
    for (i = 0; i < sizeof(intervals) / sizeof(intervals[0]); ++i) {
        CHECK(benchmark(intervals[i], line_count, band_count,
                        1000000.0 / (double)frequency) == 0);
    }
    puts("All bands at every spacing match the continuous render byte-for-byte.");
    return 0;
}
