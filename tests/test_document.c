#include <stdio.h>
#include <string.h>

#include "../demo/font8x8.h"
#include "../src/document.h"
#include "../src/render_layout.h"

#define CHECK(x) do { if (!(x)) { \
    printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #x); return 1; \
} } while (0)

#define WIDTH 128
#define BAND_HEIGHT 64
#define BAND_COUNT 4
#define VIEW_HEIGHT 96
#define LINE_HEIGHT 32
#define SOURCE_CAP 4000
#define MAX_LINES 1024
#define MAX_REF_LINES 768
#define MAX_CHECKPOINTS 128

static char g_source[SOURCE_CAP];
static size_t g_source_length;
static TbFixed g_widths[256];
static uint32_t g_cache_pixels[WIDTH * BAND_HEIGHT * BAND_COUNT];
static uint32_t g_view[WIDTH * VIEW_HEIGHT];
static uint32_t g_reference[WIDTH * (MAX_REF_LINES * LINE_HEIGHT + 64)];
static int g_reference_height;
static TbLineRecord g_lines[MAX_LINES];
static TbLayoutCheckpoint g_checkpoints[MAX_CHECKPOINTS];

static size_t append_text(char *dest, size_t position,
                          const char *text, size_t capacity)
{
    size_t length = strlen(text);
    size_t i;
    for (i = 0; i < length && position < capacity; ++i) {
        dest[position++] = text[i];
    }
    return position;
}

static void make_source(void)
{
    static const char *const words[] = {
        "alpha ", "beta  ", "stream ", "checkpoint ", "pixel ",
        "deterministic ", "band ", "restore ",
        "abcdefghijklmnopqrstuvwxyz0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ "
    };
    size_t position = 0;
    unsigned state = 7;
    while (position < SOURCE_CAP) {
        state = state * 1103515245U + 12345U;
        position = append_text(g_source, position,
                               words[(state >> 16) %
                                     (sizeof(words) / sizeof(words[0]))],
                               SOURCE_CAP);
    }
    g_source_length = position;
}

static int build_reference(size_t line_count)
{
    TbLayoutCtx layout;
    TbRenderTarget target;
    size_t count;
    size_t i;
    CHECK(line_count > BAND_COUNT * 2U);
    CHECK(line_count <= MAX_REF_LINES);
    g_reference_height = (int)line_count * LINE_HEIGHT + 64;
    count = (size_t)WIDTH * (size_t)g_reference_height;
    for (i = 0; i < count; ++i) {
        g_reference[i] = UINT32_C(0xFFF0F0F0);
    }
    target.canvas = g_reference;
    target.stride = WIDTH;
    target.layout = &layout;
    target.error = 0;
    CHECK(tb_layout_init(&layout, TB_FP_FROM_INT(WIDTH),
                         TB_FP_FROM_INT(LINE_HEIGHT), TB_FP_FROM_INT(32),
                         g_widths, tb_render_target_write, &target) ==
          TB_LAYOUT_OK);
    CHECK(tb_layout_feed(&layout, g_source, g_source_length) == TB_LAYOUT_OK);
    CHECK(tb_layout_finish(&layout) == TB_LAYOUT_OK);
    CHECK(target.error == TB_RENDER_OK);
    CHECK(layout.line_index == line_count);
    return 0;
}

static int init_document(TbDocument *document, TbBandCache *cache,
                         size_t checkpoint_capacity)
{
    CHECK(tb_band_cache_init(cache, g_cache_pixels, WIDTH,
                             BAND_HEIGHT, BAND_COUNT) != 0);
    CHECK(tb_document_init(document, g_source, g_source_length, g_widths,
                           TB_FP_FROM_INT(WIDTH), TB_FP_FROM_INT(LINE_HEIGHT),
                           TB_FP_FROM_INT(32), cache, g_lines, MAX_LINES,
                           g_checkpoints, checkpoint_capacity, 7) ==
          TB_DOCUMENT_OK);
    return 0;
}

static int compare_view(int offset)
{
    size_t i;
    size_t count = (size_t)WIDTH * VIEW_HEIGHT;
    const uint32_t *expected = g_reference + (size_t)offset * WIDTH;
    for (i = 0; i < count; ++i) {
        if (g_view[i] != expected[i]) {
            printf("first pixel mismatch offset=%d x=%lu y=%lu got=%08lX expected=%08lX\n",
                   offset, (unsigned long)(i % WIDTH),
                   (unsigned long)(i / WIDTH),
                   (unsigned long)g_view[i], (unsigned long)expected[i]);
            return 0;
        }
    }
    return 1;
}

static size_t collect_protected(int offset, uint32_t *bands)
{
    size_t count = 0;
    uint32_t first = (uint32_t)offset / BAND_HEIGHT;
    uint32_t last = (uint32_t)(offset + VIEW_HEIGHT - 1) / BAND_HEIGHT;
    uint32_t band;
    for (band = first; band <= last; ++band) {
        bands[count++] = band;
    }
    return count;
}

static int test_random_revisits(TbDocument *document, TbBandCache *cache,
                                int iterations)
{
    uint32_t state = UINT32_C(0x12345678);
    int old_offset = 0;
    int i;
    size_t line_count = document->lines.count;
    size_t checkpoint_count = document->checkpoint_count;
    int max_offset = (int)line_count * LINE_HEIGHT - VIEW_HEIGHT;

    CHECK(max_offset > WIDTH);
    CHECK(tb_document_ensure_range(document, 0, VIEW_HEIGHT, NULL, 0) ==
          TB_DOCUMENT_OK);
    CHECK(tb_band_cache_copy_rows(cache, g_view, 0, VIEW_HEIGHT) != 0);
    CHECK(compare_view(0));

    for (i = 0; i < iterations; ++i) {
        uint32_t protected_bands[TB_BAND_MAX_SLOTS];
        size_t protected_count;
        int new_offset;
        if (i == 1) {
            new_offset = max_offset;
        } else if (i == 2) {
            new_offset = 0;
        } else if (i == 3) {
            new_offset = max_offset / 2;
        } else {
            state = state * 1664525U + 1013904223U;
            new_offset = (int)(state % (uint32_t)(max_offset + 1));
        }
        int ensure_result;
        protected_count = collect_protected(old_offset, protected_bands);
        ensure_result = tb_document_ensure_range(
            document, (uint32_t)new_offset, VIEW_HEIGHT,
            protected_bands, protected_count);
        if (ensure_result == TB_DOCUMENT_ECACHE) {
            /* g_view owns the old pixels; old cache bands may now be evicted. */
            ensure_result = tb_document_ensure_range(
                document, (uint32_t)new_offset, VIEW_HEIGHT, NULL, 0);
        }
        CHECK(ensure_result == TB_DOCUMENT_OK);
        CHECK(tb_band_cache_scroll(cache, g_view, VIEW_HEIGHT,
                                   old_offset, new_offset) != 0);
        if (!compare_view(new_offset)) {
            printf("pixel mismatch iteration=%d old=%d new=%d\n",
                   i, old_offset, new_offset);
            return 1;
        }
        CHECK(document->lines.count == line_count);
        CHECK(document->checkpoint_count == checkpoint_count);
        old_offset = new_offset;
    }
    return 0;
}

static int test_long_document(void)
{
    TbDocument document;
    TbBandCache cache;
    CHECK(init_document(&document, &cache, MAX_CHECKPOINTS) == 0);
    CHECK(tb_document_build(&document, 17) == TB_DOCUMENT_OK);
    CHECK(document.finished == 1);
    CHECK(document.position == g_source_length);
    CHECK(document.lines.count > 100);
    CHECK(document.checkpoint_count > 4);
    CHECK(build_reference(document.lines.count) == 0);
    CHECK(test_random_revisits(&document, &cache, 240) == 0);
    printf("long document: %lu lines, %lu checkpoints, 240 random views passed\n",
           (unsigned long)document.lines.count,
           (unsigned long)document.checkpoint_count);
    return 0;
}

static int test_single_checkpoint_and_byte_chunks(void)
{
    TbDocument document;
    TbBandCache cache;
    CHECK(init_document(&document, &cache, 1) == 0);
    CHECK(tb_document_build(&document, 1) == TB_DOCUMENT_OK);
    CHECK(document.checkpoint_count == 1);
    CHECK(test_random_revisits(&document, &cache, 40) == 0);
    printf("single checkpoint with byte chunks: 40 random views passed\n");
    return 0;
}

static int test_protection_and_capacity(void)
{
    TbDocument document;
    TbBandCache cache;
    uint32_t protected_band = 0;
    const uint32_t *pixels;
    CHECK(init_document(&document, &cache, MAX_CHECKPOINTS) == 0);
    CHECK(tb_document_ensure_band(&document, 0, NULL, 0) == TB_DOCUMENT_OK);
    pixels = tb_band_cache_lookup(&cache, 0);
    CHECK(pixels != NULL);
    g_view[0] = pixels[0];
    CHECK(tb_document_ensure_band(&document, BAND_COUNT,
                                  &protected_band, 1) == TB_DOCUMENT_ECACHE);
    CHECK(tb_band_cache_lookup(&cache, 0) == pixels);
    CHECK(pixels[0] == g_view[0]);
    CHECK(tb_document_ensure_band(&document, BAND_COUNT, NULL, 0) ==
          TB_DOCUMENT_OK);
    CHECK(tb_band_cache_lookup(&cache, 0) == NULL);
    CHECK(tb_band_cache_lookup(&cache, BAND_COUNT) != NULL);
    CHECK(tb_document_ensure_range(&document, 0,
                                   BAND_HEIGHT * (BAND_COUNT + 1),
                                   NULL, 0) == TB_DOCUMENT_ECACHE);
    return 0;
}

static int test_cancellation(void)
{
    TbDocument document;
    TbBandCache cache;
    volatile uint32_t cancel = 1;
    CHECK(init_document(&document, &cache, MAX_CHECKPOINTS) == 0);
    tb_document_set_cancel(&document, &cancel);
    CHECK(tb_document_step(&document, 17) == TB_DOCUMENT_ECANCEL);
    CHECK(document.position == 0 && document.error == TB_DOCUMENT_OK);
    cancel = 0;
    CHECK(tb_document_build(&document, 17) == TB_DOCUMENT_OK);
    CHECK(tb_document_ensure_band(&document, 0, NULL, 0) == TB_DOCUMENT_OK);
    cancel = 1;
    CHECK(tb_document_ensure_band(&document, 1, NULL, 0) ==
          TB_DOCUMENT_ECANCEL);
    CHECK(tb_band_cache_lookup(&cache, 1) == NULL);
    CHECK(tb_document_ensure_band(&document, 0, NULL, 0) == TB_DOCUMENT_OK);
    cancel = 0;
    CHECK(tb_document_ensure_band(&document, 1, NULL, 0) == TB_DOCUMENT_OK);
    CHECK(tb_band_cache_copy_rows(&cache, g_view, 0, VIEW_HEIGHT) != 0);
    CHECK(compare_view(0));
    tb_document_set_cancel(&document, NULL);
    return 0;
}

static int test_empty_document(void)
{
    TbDocument document;
    TbBandCache cache;
    size_t i;
    CHECK(tb_band_cache_init(&cache, g_cache_pixels, WIDTH,
                             BAND_HEIGHT, BAND_COUNT) != 0);
    CHECK(tb_document_init(&document, NULL, 0, g_widths,
                           TB_FP_FROM_INT(WIDTH), TB_FP_FROM_INT(LINE_HEIGHT),
                           TB_FP_FROM_INT(32), &cache, g_lines, MAX_LINES,
                           g_checkpoints, MAX_CHECKPOINTS, 7) == TB_DOCUMENT_OK);
    CHECK(tb_document_step(&document, 0) == TB_DOCUMENT_OK);
    CHECK(document.finished == 0);
    CHECK(tb_document_build(&document, 17) == TB_DOCUMENT_OK);
    CHECK(document.finished == 1 && document.lines.count == 0);
    CHECK(tb_document_ensure_range(&document, 0, VIEW_HEIGHT, NULL, 0) ==
          TB_DOCUMENT_OK);
    CHECK(tb_band_cache_copy_rows(&cache, g_view, 0, VIEW_HEIGHT) != 0);
    for (i = 0; i < (size_t)WIDTH * VIEW_HEIGHT; ++i) {
        CHECK(g_view[i] == UINT32_C(0xFFF0F0F0));
    }
    CHECK(tb_document_ensure_band(&document, 100, NULL, 0) == TB_DOCUMENT_OK);
    CHECK(tb_band_cache_lookup(&cache, 100) != NULL);
    return 0;
}

static int test_index_capacity_and_ranges(void)
{
    TbDocument document;
    TbBandCache cache;
    CHECK(tb_band_cache_init(&cache, g_cache_pixels, WIDTH,
                             BAND_HEIGHT, BAND_COUNT) != 0);
    CHECK(tb_document_init(&document, g_source, g_source_length, g_widths,
                           TB_FP_FROM_INT(WIDTH), TB_FP_FROM_INT(LINE_HEIGHT),
                           TB_FP_FROM_INT(32), &cache, g_lines, 1,
                           g_checkpoints, MAX_CHECKPOINTS, 7) == TB_DOCUMENT_OK);
    CHECK(tb_document_build(&document, 17) == TB_DOCUMENT_EINDEX);
    CHECK(document.error == TB_DOCUMENT_EINDEX);
    CHECK(tb_document_ensure_band(&document, 0, NULL, 0) == TB_DOCUMENT_EINDEX);

    CHECK(init_document(&document, &cache, MAX_CHECKPOINTS) == 0);
    CHECK(tb_document_ensure_band(&document, 512, NULL, 0) ==
          TB_DOCUMENT_ERANGE);
    CHECK(tb_document_ensure_range(&document, 32760, 16, NULL, 0) ==
          TB_DOCUMENT_ERANGE);
    CHECK(tb_document_ensure_range(&document, 0, VIEW_HEIGHT, NULL,
                                   TB_BAND_MAX_SLOTS * 2 + 1) ==
          TB_DOCUMENT_EINVAL);
    return 0;
}

static int test_right_clip_with_margin(void)
{
    TbDocument document;
    TbBandCache cache;
    const uint32_t *pixels;
    int row, x;
    CHECK(init_document(&document, &cache, MAX_CHECKPOINTS) == 0);
    document.content_x = WIDTH - 8;
    CHECK(tb_document_ensure_band(&document, 0, NULL, 0) == TB_DOCUMENT_OK);
    pixels = tb_band_cache_lookup(&cache, 0);
    CHECK(pixels != NULL);
    for (row = 0; row < BAND_HEIGHT; ++row) {
        for (x = 0; x < WIDTH - 8; ++x) {
            CHECK(pixels[row * WIDTH + x] == UINT32_C(0xFFF0F0F0));
        }
        CHECK(memcmp(pixels + row * WIDTH + WIDTH - 8,
                     g_reference + row * WIDTH, 8 * sizeof(*pixels)) == 0);
    }
    return 0;
}

int main(void)
{
    int i;
    for (i = 0; i < 256; ++i) {
        g_widths[i] = TB_FP_FROM_INT(DEMO_FONT_ADVANCE);
    }
    make_source();
    CHECK(test_long_document() == 0);
    CHECK(test_single_checkpoint_and_byte_chunks() == 0);
    CHECK(test_protection_and_capacity() == 0);
    CHECK(test_cancellation() == 0);
    CHECK(test_right_clip_with_margin() == 0);
    CHECK(test_empty_document() == 0);
    CHECK(test_index_capacity_and_ranges() == 0);
    printf("All document checkpoint/eviction/rebuild tests passed.\n");
    return 0;
}
