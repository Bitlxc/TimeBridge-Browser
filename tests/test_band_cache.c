#include "../src/band_cache.h"

#include <limits.h>
#include <stdio.h>
#include <string.h>

/* Diagnostics */
#define CHECK(cond)                                                          \
    do {                                                                     \
        if (!(cond)) {                                                       \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);           \
            return 0;                                                        \
        }                                                                    \
    } while (0)

/* ------------------------------------------------------------------ */
/* Fixture: 4 bands of 5 rows x 7 pixels = 20 document rows.           */
/* Odd width and a band height that does not divide the document make  */
/* stride, band-boundary and tail bugs visible.                        */
/* ------------------------------------------------------------------ */

#define WIDTH       7
#define BAND_HEIGHT 5
#define BAND_COUNT  4
#define DOC_ROWS    (BAND_HEIGHT * BAND_COUNT)
#define VIEW_HEIGHT 6

#define GUARD_WORDS 8
#define GUARD_VALUE UINT32_C(0xA5A5A5A5)

#define BAND_WORDS (GUARD_WORDS + (BAND_COUNT * BAND_HEIGHT * WIDTH) + GUARD_WORDS)
#define VIEW_WORDS (GUARD_WORDS + (VIEW_HEIGHT * WIDTH) + GUARD_WORDS)
#define DEST_WORDS (GUARD_WORDS + (DOC_ROWS * WIDTH) + GUARD_WORDS)

static uint32_t g_band_words[BAND_WORDS];
static uint32_t g_view_words[VIEW_WORDS];
static uint32_t g_dest_words[DEST_WORDS];

static uint32_t *const g_band_pixels = g_band_words + GUARD_WORDS;
static uint32_t *const g_view = g_view_words + GUARD_WORDS;
static uint32_t *const g_dest = g_dest_words + GUARD_WORDS;

static uint32_t g_doc[DOC_ROWS * WIDTH];

static TbBandCache g_cache;

static uint32_t pattern_pixel(uint32_t y, uint32_t x)
{
    return UINT32_C(0xFF000000) | ((y & 0xFFU) << 16) | ((x & 0xFFU) << 8) |
           ((y * 7U + x * 13U + 1U) & 0xFFU);
}

static void fill_expected(uint32_t *dst, uint32_t y0, int rows, int width)
{
    int r;
    int x;

    for (r = 0; r < rows; ++r) {
        for (x = 0; x < width; ++x) {
            dst[(size_t)r * (size_t)width + (size_t)x] =
                pattern_pixel(y0 + (uint32_t)r, (uint32_t)x);
        }
    }
}

static void guard_words(uint32_t *words, int word_count)
{
    int i;

    for (i = 0; i < GUARD_WORDS; ++i) {
        words[i] = GUARD_VALUE;
        words[word_count - 1 - i] = GUARD_VALUE;
    }
}

static int guards_intact(const uint32_t *words, int word_count)
{
    int i;

    for (i = 0; i < GUARD_WORDS; ++i) {
        if (words[i] != GUARD_VALUE) {
            return 0;
        }
        if (words[word_count - 1 - i] != GUARD_VALUE) {
            return 0;
        }
    }
    return 1;
}

static int reset_cache(void)
{
    guard_words(g_band_words, BAND_WORDS);
    guard_words(g_view_words, VIEW_WORDS);
    guard_words(g_dest_words, DEST_WORDS);
    memset(g_band_pixels, 0x00, sizeof(uint32_t) * DOC_ROWS * WIDTH);
    memset(g_view, 0x00, sizeof(uint32_t) * VIEW_HEIGHT * WIDTH);
    memset(g_dest, 0x00, sizeof(uint32_t) * DOC_ROWS * WIDTH);
    fill_expected(g_doc, 0, DOC_ROWS, WIDTH);
    return tb_band_cache_init(&g_cache, g_band_pixels, WIDTH, BAND_HEIGHT,
                              BAND_COUNT);
}

static int fill_band(TbBandCache *cache, uint32_t band)
{
    uint32_t *px;
    uint32_t r;
    uint32_t x;

    px = tb_band_cache_begin(cache, band);
    if (px == NULL) {
        return 0;
    }
    for (r = 0; r < (uint32_t)cache->band_height; ++r) {
        for (x = 0; x < (uint32_t)cache->width; ++x) {
            px[(size_t)r * (size_t)cache->width + (size_t)x] =
                pattern_pixel(band * (uint32_t)cache->band_height + r, x);
        }
    }
    return tb_band_cache_publish(cache, band);
}

static int fill_all_bands(TbBandCache *cache)
{
    int i;

    for (i = 0; i < cache->band_count; ++i) {
        if (!fill_band(cache, (uint32_t)i)) {
            return 0;
        }
    }
    return 1;
}

/* Build a viewport showing [offset, offset + view_height) without using the
 * cache, so the scroll test can start from a known state. */
static void build_view(int offset)
{
    memcpy(g_view, g_doc + (size_t)offset * (size_t)WIDTH,
           sizeof(uint32_t) * (size_t)VIEW_HEIGHT * (size_t)WIDTH);
}

static int view_matches(int offset)
{
    return memcmp(g_view, g_doc + (size_t)offset * (size_t)WIDTH,
                  sizeof(uint32_t) * (size_t)VIEW_HEIGHT * (size_t)WIDTH) == 0;
}

/* ------------------------------------------------------------------ */

static int test_init(void)
{
    int i;

    CHECK(sizeof(uint32_t) == 4u);
    CHECK(TB_BAND_MAX_SLOTS == 16);

    guard_words(g_band_words, BAND_WORDS);

    CHECK(tb_band_cache_init(NULL, g_band_pixels, WIDTH, BAND_HEIGHT,
                             BAND_COUNT) == 0);
    CHECK(tb_band_cache_init(&g_cache, NULL, WIDTH, BAND_HEIGHT,
                             BAND_COUNT) == 0);
    CHECK(tb_band_cache_init(&g_cache, g_band_pixels, 0, BAND_HEIGHT,
                             BAND_COUNT) == 0);
    CHECK(tb_band_cache_init(&g_cache, g_band_pixels, -1, BAND_HEIGHT,
                             BAND_COUNT) == 0);
    CHECK(tb_band_cache_init(&g_cache, g_band_pixels, WIDTH, 0,
                             BAND_COUNT) == 0);
    CHECK(tb_band_cache_init(&g_cache, g_band_pixels, WIDTH, BAND_HEIGHT,
                             0) == 0);
    CHECK(tb_band_cache_init(&g_cache, g_band_pixels, WIDTH, BAND_HEIGHT,
                             TB_BAND_MAX_SLOTS + 1) == 0);

    CHECK(tb_band_cache_init(&g_cache, g_band_pixels, WIDTH, BAND_HEIGHT,
                             BAND_COUNT) == 1);
    CHECK(g_cache.pixels == g_band_pixels);
    CHECK(g_cache.width == WIDTH);
    CHECK(g_cache.band_height == BAND_HEIGHT);
    CHECK(g_cache.band_count == BAND_COUNT);

    for (i = 0; i < TB_BAND_MAX_SLOTS; ++i) {
        CHECK(g_cache.slots[i].state == TB_BAND_EMPTY);
        CHECK(g_cache.slots[i].tag == 0);
    }

    /* A fresh cache answers nothing. */
    CHECK(tb_band_cache_lookup(&g_cache, 0) == NULL);
    CHECK(tb_band_cache_lookup(&g_cache, 3) == NULL);
    CHECK(tb_band_cache_rows_ready(&g_cache, 0, 1) == 0);
    CHECK(tb_band_cache_copy_rows(&g_cache, g_dest, 0, 1) == 0);
    CHECK(guards_intact(g_band_words, BAND_WORDS));
    return 1;
}

static int test_mapping_and_overwrite(void)
{
    uint32_t *slot0;
    uint32_t *slot3;
    uint32_t *slot1;

    CHECK(reset_cache());

    /* band_index % band_count selects the slot. */
    slot0 = tb_band_cache_begin(&g_cache, 0); /* slot 0 */
    CHECK(slot0 == g_band_pixels);
    slot3 = tb_band_cache_begin(&g_cache, 3); /* slot 3 */
    CHECK(slot3 == g_band_pixels + 3 * BAND_HEIGHT * WIDTH);

    /* A band being written is invisible to readers. */
    CHECK(tb_band_cache_lookup(&g_cache, 0) == NULL);
    CHECK(tb_band_cache_rows_ready(&g_cache, 0, 1) == 0);

    /* Starting the same band twice is refused. */
    CHECK(tb_band_cache_begin(&g_cache, 0) == NULL);

    CHECK(tb_band_cache_publish(&g_cache, 0) == 1);
    CHECK(tb_band_cache_lookup(&g_cache, 0) == slot0);
    CHECK(tb_band_cache_lookup(&g_cache, 3) == NULL); /* still WRITING */
    CHECK(tb_band_cache_lookup(&g_cache, 4) == NULL); /* slot 0 tags band 0 */

    /* Band 4 maps onto slot 0, which is READY for band 0: recyclable. */
    CHECK(tb_band_cache_begin(&g_cache, 4) == slot0);
    CHECK(tb_band_cache_lookup(&g_cache, 0) == NULL);
    CHECK(tb_band_cache_publish(&g_cache, 4) == 1);
    CHECK(tb_band_cache_lookup(&g_cache, 4) == slot0);
    CHECK(tb_band_cache_lookup(&g_cache, 0) == NULL);

    /* Slot 1 busy with band 1; band 5 maps onto it and must be refused. */
    slot1 = tb_band_cache_begin(&g_cache, 1);
    CHECK(slot1 == g_band_pixels + 1 * BAND_HEIGHT * WIDTH);
    CHECK(tb_band_cache_begin(&g_cache, 5) == NULL);
    CHECK(tb_band_cache_publish(&g_cache, 1) == 1);
    CHECK(tb_band_cache_begin(&g_cache, 5) == slot1);
    CHECK(tb_band_cache_lookup(&g_cache, 1) == NULL);
    CHECK(tb_band_cache_publish(&g_cache, 5) == 1);
    CHECK(tb_band_cache_lookup(&g_cache, 5) == slot1);

    CHECK(tb_band_cache_publish(&g_cache, 3) == 1);
    CHECK(tb_band_cache_lookup(&g_cache, 3) == slot3);

    CHECK(guards_intact(g_band_words, BAND_WORDS));
    return 1;
}

static int test_publish_cancel_errors(void)
{
    uint32_t *px;

    CHECK(reset_cache());

    /* Publishing something that was never begun fails. */
    CHECK(tb_band_cache_publish(&g_cache, 0) == 0);
    tb_band_cache_cancel(&g_cache, 0); /* harmless no-op */

    px = tb_band_cache_begin(&g_cache, 2);
    CHECK(px == g_band_pixels + 2 * BAND_HEIGHT * WIDTH);

    /* Same slot, different tag: mismatched publish must fail. */
    CHECK(tb_band_cache_publish(&g_cache, 6) == 0);
    tb_band_cache_cancel(&g_cache, 6); /* wrong tag: must not cancel band 2 */
    CHECK(g_cache.slots[2].state == TB_BAND_WRITING);
    CHECK(g_cache.slots[2].tag == 2);

    /* The real owner can still publish. */
    CHECK(tb_band_cache_publish(&g_cache, 2) == 1);
    CHECK(tb_band_cache_lookup(&g_cache, 2) == px);

    /* Cancel only affects an outstanding write. */
    tb_band_cache_cancel(&g_cache, 2);
    CHECK(tb_band_cache_lookup(&g_cache, 2) == px);

    /* Begin again, then cancel: slot goes back to EMPTY. */
    CHECK(tb_band_cache_begin(&g_cache, 6) == px);
    CHECK(tb_band_cache_lookup(&g_cache, 6) == NULL);
    tb_band_cache_cancel(&g_cache, 6);
    CHECK(g_cache.slots[2].state == TB_BAND_EMPTY);
    CHECK(tb_band_cache_lookup(&g_cache, 6) == NULL);
    CHECK(tb_band_cache_publish(&g_cache, 6) == 0);

    /* Invalid cache handles never crash. */
    CHECK(tb_band_cache_begin(NULL, 0) == NULL);
    CHECK(tb_band_cache_publish(NULL, 0) == 0);
    tb_band_cache_cancel(NULL, 0);
    CHECK(tb_band_cache_lookup(NULL, 0) == NULL);
    CHECK(tb_band_cache_rows_ready(NULL, 0, 1) == 0);
    CHECK(tb_band_cache_copy_rows(NULL, g_dest, 0, 1) == 0);
    return 1;
}

static int test_rows_ready(void)
{
    CHECK(reset_cache());
    CHECK(fill_all_bands(&g_cache));

    CHECK(tb_band_cache_rows_ready(&g_cache, 0, 1) == 1);
    CHECK(tb_band_cache_rows_ready(&g_cache, 0, BAND_HEIGHT) == 1);
    CHECK(tb_band_cache_rows_ready(&g_cache, BAND_HEIGHT - 1, 2) == 1); /* 4..5 */
    CHECK(tb_band_cache_rows_ready(&g_cache, DOC_ROWS - 1, 1) == 1);
    CHECK(tb_band_cache_rows_ready(&g_cache, 0, DOC_ROWS) == 1);
    CHECK(tb_band_cache_rows_ready(&g_cache, 3, DOC_ROWS - 3) == 1);

    /* Row DOC_ROWS belongs to band 4, which maps to slot 0 = band 0. */
    CHECK(tb_band_cache_rows_ready(&g_cache, DOC_ROWS - 1, 2) == 0);
    CHECK(tb_band_cache_rows_ready(&g_cache, 0, DOC_ROWS + 1) == 0);

    /* Degenerate arguments. */
    CHECK(tb_band_cache_rows_ready(&g_cache, 0, 0) == 0);
    CHECK(tb_band_cache_rows_ready(&g_cache, 0, -5) == 0);
    CHECK(tb_band_cache_rows_ready(&g_cache, UINT32_C(0x80000000), 1) == 0);
    CHECK(tb_band_cache_rows_ready(&g_cache, UINT32_C(0x7FFFFFFF), 2) == 0);

    /* Make band 2 unavailable: rows 10..14 disappear. */
    CHECK(tb_band_cache_begin(&g_cache, 2) != NULL);
    tb_band_cache_cancel(&g_cache, 2);
    CHECK(tb_band_cache_rows_ready(&g_cache, 10, 1) == 0);
    CHECK(tb_band_cache_rows_ready(&g_cache, 9, 1) == 1);
    CHECK(tb_band_cache_rows_ready(&g_cache, 9, 2) == 0);
    CHECK(tb_band_cache_rows_ready(&g_cache, 0, 10) == 1);
    CHECK(tb_band_cache_rows_ready(&g_cache, 15, 5) == 1);
    CHECK(tb_band_cache_rows_ready(&g_cache, 0, DOC_ROWS) == 0);
    return 1;
}

static int test_copy_rows(void)
{
    static uint32_t snapshot[DOC_ROWS * WIDTH];
    uint32_t sentinel;

    CHECK(reset_cache());
    CHECK(fill_all_bands(&g_cache));

    memset(g_dest, 0xEE, sizeof(uint32_t) * DOC_ROWS * WIDTH);
    guard_words(g_dest_words, DEST_WORDS);

    /* Whole document, band by band. */
    CHECK(tb_band_cache_copy_rows(&g_cache, g_dest, 0, DOC_ROWS) == 1);
    CHECK(memcmp(g_dest, g_doc, sizeof(g_doc)) == 0);
    CHECK(guards_intact(g_dest_words, DEST_WORDS));

    /* Cross-band segment: rows 3..11 span bands 0, 1 and 2. */
    memset(g_dest, 0xEE, sizeof(uint32_t) * DOC_ROWS * WIDTH);
    guard_words(g_dest_words, DEST_WORDS);
    CHECK(tb_band_cache_copy_rows(&g_cache, g_dest, 3, 9) == 1);
    CHECK(memcmp(g_dest, g_doc + 3 * WIDTH,
                 sizeof(uint32_t) * 9 * WIDTH) == 0);
    CHECK(g_dest[9 * WIDTH] == UINT32_C(0xEEEEEEEE)); /* nothing past height */
    CHECK(guards_intact(g_dest_words, DEST_WORDS));

    /* Single row inside one band, and a range starting mid-band. */
    CHECK(tb_band_cache_copy_rows(&g_cache, g_dest, 12, 1) == 1);
    CHECK(memcmp(g_dest, g_doc + 12 * WIDTH, sizeof(uint32_t) * WIDTH) == 0);
    CHECK(tb_band_cache_copy_rows(&g_cache, g_dest, 13, 4) == 1);
    CHECK(memcmp(g_dest, g_doc + 13 * WIDTH,
                 sizeof(uint32_t) * 4 * WIDTH) == 0);

    /* Drop band 2, then verify all-or-nothing behaviour. */
    CHECK(tb_band_cache_begin(&g_cache, 2) != NULL);
    tb_band_cache_cancel(&g_cache, 2);

    memset(g_dest, 0xEE, sizeof(uint32_t) * DOC_ROWS * WIDTH);
    guard_words(g_dest_words, DEST_WORDS);
    memcpy(snapshot, g_dest, sizeof(snapshot));
    CHECK(tb_band_cache_copy_rows(&g_cache, g_dest, 0, DOC_ROWS) == 0);
    CHECK(memcmp(g_dest, snapshot, sizeof(snapshot)) == 0);
    CHECK(guards_intact(g_dest_words, DEST_WORDS));

    /* Range wholly inside a ready band still works. */
    CHECK(tb_band_cache_copy_rows(&g_cache, g_dest, 0, 10) == 1);
    CHECK(memcmp(g_dest, g_doc, sizeof(uint32_t) * 10 * WIDTH) == 0);

    /* Range that only grazes the dead band fails and writes nothing. */
    memcpy(snapshot, g_dest, sizeof(snapshot));
    CHECK(tb_band_cache_copy_rows(&g_cache, g_dest, 14, 2) == 0);
    CHECK(memcmp(g_dest, snapshot, sizeof(snapshot)) == 0);
    CHECK(tb_band_cache_copy_rows(&g_cache, g_dest, 11, 1) == 0);
    CHECK(memcmp(g_dest, snapshot, sizeof(snapshot)) == 0);

    /* Arguments. */
    CHECK(tb_band_cache_copy_rows(&g_cache, NULL, 0, 1) == 0);
    CHECK(tb_band_cache_copy_rows(&g_cache, g_dest, 0, 0) == 0);
    CHECK(tb_band_cache_copy_rows(&g_cache, g_dest, 0, -2) == 0);

    sentinel = g_dest[0];
    CHECK(tb_band_cache_copy_rows(&g_cache, g_dest, UINT32_C(0x80000000), 1) ==
          0);
    CHECK(g_dest[0] == sentinel);
    return 1;
}

static int test_scroll_exhaustive(void)
{
    int old_offset;
    int new_offset;
    int max_offset = DOC_ROWS - VIEW_HEIGHT;

    CHECK(reset_cache());
    CHECK(fill_all_bands(&g_cache));

    for (old_offset = 0; old_offset <= max_offset; ++old_offset) {
        for (new_offset = 0; new_offset <= max_offset; ++new_offset) {
            guard_words(g_view_words, VIEW_WORDS);
            build_view(old_offset);

            CHECK(tb_band_cache_scroll(&g_cache, g_view, VIEW_HEIGHT, old_offset,
                                       new_offset) == 1);
            CHECK(view_matches(new_offset));
            CHECK(guards_intact(g_view_words, VIEW_WORDS));
        }
    }
    return 1;
}

static int test_scroll_failure(void)
{
    static uint32_t snapshot[VIEW_HEIGHT * WIDTH];

    CHECK(reset_cache());
    CHECK(fill_all_bands(&g_cache));

    /* Band 3 (document rows 15..19) becomes unavailable. */
    CHECK(tb_band_cache_begin(&g_cache, 3) != NULL);
    tb_band_cache_cancel(&g_cache, 3);

    guard_words(g_view_words, VIEW_WORDS);
    build_view(0);
    memcpy(snapshot, g_view, sizeof(snapshot));

    /* Big jump that needs the dead band: nothing may be written. */
    CHECK(tb_band_cache_scroll(&g_cache, g_view, VIEW_HEIGHT, 0, 14) == 0);
    CHECK(memcmp(g_view, snapshot, sizeof(snapshot)) == 0);
    CHECK(guards_intact(g_view_words, VIEW_WORDS));

    /* Small scroll down whose exposed strip lands in the dead band. */
    CHECK(tb_band_cache_scroll(&g_cache, g_view, VIEW_HEIGHT, 12, 14) == 0);
    CHECK(memcmp(g_view, snapshot, sizeof(snapshot)) == 0);

    /* Small scroll up whose exposed strip lands in the dead band. */
    CHECK(tb_band_cache_scroll(&g_cache, g_view, VIEW_HEIGHT, 16, 15) == 0);
    CHECK(memcmp(g_view, snapshot, sizeof(snapshot)) == 0);

    /* A small scroll inside ready bands still succeeds. */
    build_view(0);
    CHECK(tb_band_cache_scroll(&g_cache, g_view, VIEW_HEIGHT, 0, 4) == 1);
    CHECK(view_matches(4));

    /* Partial readiness is enough when the exposed strip is ready. */
    build_view(0);
    CHECK(tb_band_cache_scroll(&g_cache, g_view, VIEW_HEIGHT, 0, 1) == 1);
    CHECK(view_matches(1));

    /* A big jump whose whole target range avoids the dead band succeeds. */
    build_view(0);
    CHECK(tb_band_cache_scroll(&g_cache, g_view, VIEW_HEIGHT, 0, 6) == 1);
    CHECK(view_matches(6));

    /* Bad arguments leave the view alone. */
    memcpy(snapshot, g_view, sizeof(snapshot));
    CHECK(tb_band_cache_scroll(&g_cache, g_view, 0, 4, 5) == 0);
    CHECK(tb_band_cache_scroll(&g_cache, g_view, -1, 4, 5) == 0);
    CHECK(tb_band_cache_scroll(&g_cache, g_view, VIEW_HEIGHT, -1, 5) == 0);
    CHECK(tb_band_cache_scroll(&g_cache, g_view, VIEW_HEIGHT, 4, -1) == 0);
    CHECK(tb_band_cache_scroll(NULL, g_view, VIEW_HEIGHT, 4, 5) == 0);
    CHECK(tb_band_cache_scroll(&g_cache, NULL, VIEW_HEIGHT, 4, 5) == 0);
    CHECK(tb_band_cache_scroll(&g_cache, g_view, VIEW_HEIGHT, 4,
                               INT_MAX) == 0);
    CHECK(memcmp(g_view, snapshot, sizeof(snapshot)) == 0);

    /* Same offset is a success no-op, even over dead bands. */
    CHECK(tb_band_cache_scroll(&g_cache, g_view, VIEW_HEIGHT, 15, 15) == 1);
    CHECK(memcmp(g_view, snapshot, sizeof(snapshot)) == 0);
    return 1;
}

static int test_publish_visibility(void)
{
    uint32_t *px;
    uint32_t r;
    uint32_t x;

    CHECK(reset_cache());

    px = tb_band_cache_begin(&g_cache, 1);
    CHECK(px == g_band_pixels + 1 * BAND_HEIGHT * WIDTH);
    for (r = 0; r < BAND_HEIGHT; ++r) {
        for (x = 0; x < WIDTH; ++x) {
            px[(size_t)r * (size_t)WIDTH + (size_t)x] =
                pattern_pixel(BAND_HEIGHT + r, x);
        }
    }

    /* Half-written data must not be observable through the API. */
    CHECK(tb_band_cache_lookup(&g_cache, 1) == NULL);
    CHECK(tb_band_cache_rows_ready(&g_cache, BAND_HEIGHT, 1) == 0);
    CHECK(tb_band_cache_copy_rows(&g_cache, g_dest, BAND_HEIGHT, 1) == 0);

    CHECK(tb_band_cache_publish(&g_cache, 1) == 1);
    CHECK(tb_band_cache_lookup(&g_cache, 1) == px);
    CHECK(tb_band_cache_rows_ready(&g_cache, BAND_HEIGHT, BAND_HEIGHT) == 1);

    memset(g_dest, 0xEE, sizeof(uint32_t) * BAND_HEIGHT * WIDTH);
    CHECK(tb_band_cache_copy_rows(&g_cache, g_dest, BAND_HEIGHT, BAND_HEIGHT) ==
          1);
    for (r = 0; r < BAND_HEIGHT; ++r) {
        for (x = 0; x < WIDTH; ++x) {
            CHECK(g_dest[(size_t)r * (size_t)WIDTH + (size_t)x] ==
                  pattern_pixel(BAND_HEIGHT + r, x));
        }
    }

    /* Cancelling an in-flight band keeps it invisible, its pixels untouched. */
    px = tb_band_cache_begin(&g_cache, 1);
    CHECK(px != NULL);
    px[0] = UINT32_C(0xDEADBEEF);
    tb_band_cache_cancel(&g_cache, 1);
    CHECK(tb_band_cache_lookup(&g_cache, 1) == NULL);
    CHECK(tb_band_cache_rows_ready(&g_cache, BAND_HEIGHT, 1) == 0);
    return 1;
}

static int test_sixteen_slots(void)
{
    static uint32_t pixels[TB_BAND_MAX_SLOTS * 2 * 3];
    static uint32_t dest[TB_BAND_MAX_SLOTS * 2 * 3];
    TbBandCache cache;
    int i;

    memset(pixels, 0, sizeof(pixels));
    CHECK(tb_band_cache_init(&cache, pixels, 3, 2, TB_BAND_MAX_SLOTS) == 1);

    /* With count == MAX_SLOTS every band owns a distinct slot. */
    for (i = 0; i < TB_BAND_MAX_SLOTS; ++i) {
        uint32_t *px = tb_band_cache_begin(&cache, (uint32_t)i);
        uint32_t r;
        uint32_t x;

        CHECK(px == pixels + (size_t)i * 2 * 3);
        for (r = 0; r < 2; ++r) {
            for (x = 0; x < 3; ++x) {
                px[r * 3 + x] = pattern_pixel((uint32_t)i * 2 + r, x);
            }
        }
        CHECK(tb_band_cache_publish(&cache, (uint32_t)i) == 1);
        CHECK(tb_band_cache_lookup(&cache, (uint32_t)i) == px);
    }

    /* Rows across all resident bands copy correctly. */
    CHECK(tb_band_cache_rows_ready(&cache, 0, TB_BAND_MAX_SLOTS * 2) == 1);
    CHECK(tb_band_cache_copy_rows(&cache, dest, 0, TB_BAND_MAX_SLOTS * 2) == 1);
    for (i = 0; i < TB_BAND_MAX_SLOTS * 2; ++i) {
        int x;
        for (x = 0; x < 3; ++x) {
            CHECK(dest[i * 3 + x] == pattern_pixel((uint32_t)i, (uint32_t)x));
        }
    }

    /* Wrap: band 16 reuses slot 0 and evicts band 0. */
    CHECK(tb_band_cache_lookup(&cache, 16) == NULL);
    CHECK(tb_band_cache_begin(&cache, 16) == pixels);
    CHECK(tb_band_cache_publish(&cache, 16) == 1);
    CHECK(tb_band_cache_lookup(&cache, 16) == pixels);
    CHECK(tb_band_cache_lookup(&cache, 0) == NULL);
    CHECK(tb_band_cache_rows_ready(&cache, 0, 2) == 0);
    CHECK(tb_band_cache_rows_ready(&cache, 32, 2) == 1);
    return 1;
}

/* Non power-of-two band_count exercises the real modulo/slot-walk logic. */
static int test_odd_band_count(void)
{
    enum { W = 5, BH = 4, BC = 3, ROWS = BH * BC, VH = 4 };
    static uint32_t pixels[BC * BH * W];
    static uint32_t expected[ROWS * W];
    static uint32_t dest[ROWS * W];
    uint32_t view[VH * W];
    TbBandCache cache;
    int old_offset;
    int new_offset;
    int r;
    int x;

    memset(pixels, 0, sizeof(pixels));
    CHECK(tb_band_cache_init(&cache, pixels, W, BH, BC) == 1);
    CHECK(cache.band_count == BC);

    for (r = 0; r < ROWS; ++r) {
        for (x = 0; x < W; ++x) {
            expected[r * W + x] = pattern_pixel((uint32_t)r, (uint32_t)x);
        }
    }
    for (r = 0; r < BC; ++r) {
        CHECK(fill_band(&cache, (uint32_t)r) == 1);
    }

    CHECK(tb_band_cache_copy_rows(&cache, dest, 0, ROWS) == 1);
    CHECK(memcmp(dest, expected, sizeof(expected)) == 0);

    /* Every scroll pair over the ready document. */
    for (old_offset = 0; old_offset <= ROWS - VH; ++old_offset) {
        for (new_offset = 0; new_offset <= ROWS - VH; ++new_offset) {
            for (r = 0; r < VH; ++r) {
                memcpy(view + r * W, expected + (old_offset + r) * W,
                       sizeof(uint32_t) * W);
            }
            CHECK(tb_band_cache_scroll(&cache, view, VH, old_offset,
                                       new_offset) == 1);
            for (r = 0; r < VH; ++r) {
                CHECK(memcmp(view + r * W, expected + (new_offset + r) * W,
                             sizeof(uint32_t) * W) == 0);
            }
        }
    }

    /* Band 3 = slot 0, so writing it evicts band 0 (rows 0..3). */
    CHECK(tb_band_cache_begin(&cache, 3) == pixels);
    CHECK(tb_band_cache_lookup(&cache, 0) == NULL);
    CHECK(tb_band_cache_rows_ready(&cache, 0, 1) == 0);
    CHECK(tb_band_cache_rows_ready(&cache, 4, ROWS - 4) == 1);
    CHECK(tb_band_cache_publish(&cache, 3) == 1);
    CHECK(tb_band_cache_lookup(&cache, 3) == pixels);
    CHECK(tb_band_cache_lookup(&cache, 0) == NULL);
    CHECK(tb_band_cache_rows_ready(&cache, 0, ROWS) == 0);

    /* Bands 4 and 5 sit in slots 1 and 2. */
    CHECK(tb_band_cache_begin(&cache, 4) == pixels + BH * W);
    CHECK(tb_band_cache_begin(&cache, 5) == pixels + 2 * BH * W);

    /* Re-begin of a band whose slot is already READY is allowed (refresh):
     * the state flips to WRITING first, so a reader that has not yet accepted
     * the tag never observes half-written pixels. */
    CHECK(tb_band_cache_begin(&cache, 3) == pixels);
    CHECK(tb_band_cache_lookup(&cache, 3) == NULL);
    CHECK(tb_band_cache_publish(&cache, 3) == 1);
    CHECK(tb_band_cache_lookup(&cache, 3) == pixels);
    CHECK(tb_band_cache_publish(&cache, 4) == 1);
    CHECK(tb_band_cache_publish(&cache, 5) == 1);
    return 1;
}

static int test_single_slot(void)
{
    uint32_t pixel = 0;
    uint32_t dest[3];
    TbBandCache cache;
    uint32_t *px;

    CHECK(tb_band_cache_init(&cache, &pixel, 1, 1, 1) == 1);

    px = tb_band_cache_begin(&cache, 0);
    CHECK(px == &pixel);
    *px = UINT32_C(0xFF102030);
    CHECK(tb_band_cache_lookup(&cache, 0) == NULL);
    CHECK(tb_band_cache_publish(&cache, 0) == 1);
    CHECK(tb_band_cache_lookup(&cache, 0) == &pixel);

    dest[0] = dest[1] = dest[2] = 0;
    CHECK(tb_band_cache_copy_rows(&cache, dest, 0, 1) == 1);
    CHECK(dest[0] == UINT32_C(0xFF102030));
    CHECK(dest[1] == 0);

    /* Row 1 is band 1, which is never ready in a one-slot cache. */
    CHECK(tb_band_cache_rows_ready(&cache, 1, 1) == 0);
    CHECK(tb_band_cache_copy_rows(&cache, dest, 0, 2) == 0);

    /* Overwriting band 0 with band 1 evicts it. */
    CHECK(tb_band_cache_begin(&cache, 1) == &pixel);
    CHECK(tb_band_cache_lookup(&cache, 0) == NULL);
    CHECK(tb_band_cache_publish(&cache, 1) == 1);
    CHECK(tb_band_cache_lookup(&cache, 1) == &pixel);
    CHECK(tb_band_cache_lookup(&cache, 0) == NULL);

    /* Protected begin in the degenerate one-slot cache: the same band is
     * refused, an unprotected different band evicts, a protected one does not. */
    CHECK(tb_band_cache_begin_protected(&cache, 1, NULL, 0) == NULL);
    CHECK(tb_band_cache_lookup(&cache, 1) == &pixel);
    CHECK(tb_band_cache_begin_protected(&cache, 2, NULL, 0) == &pixel);
    CHECK(tb_band_cache_lookup(&cache, 1) == NULL);
    CHECK(tb_band_cache_publish(&cache, 2) == 1);
    {
        static const uint32_t keep_band[] = { 2 };
        CHECK(tb_band_cache_begin_protected(&cache, 3, keep_band, 1) == NULL);
        CHECK(tb_band_cache_lookup(&cache, 2) == &pixel);
    }
    return 1;
}

/* ------------------------------------------------------------------ */

static int test_begin_protected(void)
{
    static const uint32_t empty_set[] = { 0 };
    static const size_t BAND_PIXELS = (size_t)BAND_HEIGHT * (size_t)WIDTH;
    uint32_t protect[4];
    uint32_t snapshot[BAND_HEIGHT * WIDTH];
    uint32_t *px;
    TbBandCache bogus;

    /* --- EMPTY slots are writable even when the band index is listed. --- */
    CHECK(reset_cache() == 1);
    protect[0] = 2;
    px = tb_band_cache_begin_protected(&g_cache, 2, protect, 1);
    CHECK(px == g_band_pixels + 2 * BAND_PIXELS);
    CHECK(g_cache.slots[2].tag == 2);
    CHECK(tb_band_cache_publish(&g_cache, 2) == 1);

    /* --- WRITING is refused, sync or not. --- */
    px = tb_band_cache_begin_protected(&g_cache, 6, NULL, 0); /* 6 % 4 == 2 */
    CHECK(px == g_band_pixels + 2 * BAND_PIXELS);
    CHECK(g_cache.slots[2].tag == 6);
    CHECK(tb_band_cache_begin_protected(&g_cache, 6, NULL, 0) == NULL);
    CHECK(tb_band_cache_begin_protected(&g_cache, 2, protect, 1) == NULL);
    CHECK(g_cache.slots[2].tag == 6);
    CHECK(tb_band_cache_publish(&g_cache, 6) == 1);
    CHECK(tb_band_cache_lookup(&g_cache, 6) == g_band_pixels + 2 * BAND_PIXELS);
    CHECK(tb_band_cache_lookup(&g_cache, 2) == NULL);

    /* --- publish/cancel semantics of a protected begin. --- */
    CHECK(tb_band_cache_publish(&g_cache, 6) == 0); /* not WRITING any more */
    CHECK(tb_band_cache_publish(&g_cache, 10) == 0); /* wrong band for slot 2 */
    px = tb_band_cache_begin_protected(&g_cache, 10, NULL, 0);
    CHECK(px == g_band_pixels + 2 * BAND_PIXELS);
    tb_band_cache_cancel(&g_cache, 10);
    CHECK(g_cache.slots[2].state == TB_BAND_EMPTY);
    CHECK(tb_band_cache_lookup(&g_cache, 10) == NULL);
    CHECK(tb_band_cache_publish(&g_cache, 10) == 0); /* cancelled: nothing to publish */
    tb_band_cache_cancel(&g_cache, 10);              /* repeated no-op */
    /* the same band can now be started again, despite being listed */
    CHECK(tb_band_cache_begin_protected(&g_cache, 10, protect, 1) ==
          g_band_pixels + 2 * BAND_PIXELS);
    CHECK(tb_band_cache_publish(&g_cache, 10) == 1);
    tb_band_cache_cancel(&g_cache, 10); /* READY: no-op, band stays visible */
    CHECK(tb_band_cache_lookup(&g_cache, 10) == g_band_pixels + 2 * BAND_PIXELS);

    /* --- Full cache: slots 0..3 hold bands 0..3. --- */
    CHECK(reset_cache() == 1);
    CHECK(fill_all_bands(&g_cache) == 1);
    memcpy(snapshot, g_band_pixels + 1 * BAND_PIXELS, sizeof(snapshot));

    /* same band already READY: refused, nothing changes */
    CHECK(tb_band_cache_begin_protected(&g_cache, 1, NULL, 0) == NULL);
    protect[0] = 1;
    CHECK(tb_band_cache_begin_protected(&g_cache, 1, protect, 1) == NULL);
    CHECK(g_cache.slots[1].tag == 1);
    CHECK(g_cache.slots[1].state == TB_BAND_READY);
    CHECK(memcmp(snapshot, g_band_pixels + 1 * BAND_PIXELS, sizeof(snapshot)) == 0);
    CHECK(tb_band_cache_lookup(&g_cache, 1) == g_band_pixels + 1 * BAND_PIXELS);

    /* collision: band 5 maps to slot 1, which holds protected band 1 */
    protect[0] = 1;
    protect[1] = 2;
    CHECK(tb_band_cache_begin_protected(&g_cache, 5, protect, 2) == NULL);
    CHECK(g_cache.slots[1].tag == 1);
    CHECK(g_cache.slots[1].state == TB_BAND_READY);
    CHECK(memcmp(snapshot, g_band_pixels + 1 * BAND_PIXELS, sizeof(snapshot)) == 0);
    CHECK(tb_band_cache_lookup(&g_cache, 1) == g_band_pixels + 1 * BAND_PIXELS);

    /* a protection set that lists the resident band blocks its eviction */
    protect[0] = 0;
    CHECK(tb_band_cache_begin_protected(&g_cache, 4, protect, 1) == NULL);
    CHECK(g_cache.slots[0].tag == 0);
    CHECK(tb_band_cache_lookup(&g_cache, 0) == g_band_pixels);

    /* (NULL, 0) is "protect nothing": band 4 may evict band 0. */
    CHECK(tb_band_cache_begin_protected(&g_cache, 4, NULL, 0) == g_band_pixels);
    CHECK(tb_band_cache_lookup(&g_cache, 0) == NULL);
    CHECK(tb_band_cache_publish(&g_cache, 4) == 1);
    CHECK(tb_band_cache_lookup(&g_cache, 4) == g_band_pixels);

    /* an unprotected resident band may be evicted: slot 1 holds band 1,
     * whose tag is not in {2, 3}. */
    protect[0] = 2;
    protect[1] = 3;
    CHECK(tb_band_cache_begin_protected(&g_cache, 5, protect, 2) ==
          g_band_pixels + 1 * BAND_PIXELS);
    CHECK(g_cache.slots[1].tag == 5);
    CHECK(tb_band_cache_lookup(&g_cache, 1) == NULL);
    CHECK(tb_band_cache_publish(&g_cache, 5) == 1);
    CHECK(tb_band_cache_lookup(&g_cache, 5) == g_band_pixels + 1 * BAND_PIXELS);

    /* slot 0 holds band 4, so {4, 8} refuses band 8 ... */
    protect[0] = 4;
    protect[1] = 8;
    CHECK(tb_band_cache_begin_protected(&g_cache, 8, protect, 2) == NULL);
    CHECK(g_cache.slots[0].tag == 4);
    /* ... while {8} alone does not protect the resident band 4. */
    protect[0] = 8;
    CHECK(tb_band_cache_begin_protected(&g_cache, 8, protect, 1) == g_band_pixels);
    CHECK(g_cache.slots[0].tag == 8);
    CHECK(tb_band_cache_lookup(&g_cache, 4) == NULL);
    CHECK(tb_band_cache_publish(&g_cache, 8) == 1);
    CHECK(tb_band_cache_lookup(&g_cache, 8) == g_band_pixels);

    /* --- Illegal arguments. --- */
    CHECK(tb_band_cache_begin_protected(NULL, 0, NULL, 0) == NULL);
    CHECK(tb_band_cache_begin_protected(NULL, 0, protect, 1) == NULL);
    CHECK(tb_band_cache_begin_protected(&g_cache, 12, NULL, 1) == NULL);
    CHECK(tb_band_cache_begin_protected(&g_cache, 12, NULL, (size_t)-1) == NULL);
    CHECK(g_cache.slots[0].tag == 8); /* refusals never relabel the slot */
    CHECK(tb_band_cache_lookup(&g_cache, 8) == g_band_pixels);

    memset(&bogus, 0, sizeof(bogus));
    CHECK(tb_band_cache_begin_protected(&bogus, 0, NULL, 0) == NULL);
    bogus.pixels = g_band_pixels;
    bogus.width = WIDTH;
    bogus.band_height = BAND_HEIGHT;
    bogus.band_count = 0;
    CHECK(tb_band_cache_begin_protected(&bogus, 0, NULL, 0) == NULL);

    /* --- Plain begin() keeps its original refresh behaviour. --- */
    CHECK(tb_band_cache_begin(&g_cache, 8) == g_band_pixels);
    CHECK(tb_band_cache_lookup(&g_cache, 8) == NULL); /* now WRITING */
    CHECK(tb_band_cache_publish(&g_cache, 8) == 1);
    CHECK(tb_band_cache_lookup(&g_cache, 8) == g_band_pixels);

    /* --- Protected begin and the row helpers agree. --- */
    CHECK(tb_band_cache_rows_ready(&g_cache, 40, BAND_HEIGHT) == 1); /* band 8 */
    CHECK(tb_band_cache_rows_ready(&g_cache, 0, BAND_HEIGHT) == 0);  /* band 0 gone */
    CHECK(tb_band_cache_begin_protected(&g_cache, 12, empty_set, 0) ==
          g_band_pixels);
    CHECK(tb_band_cache_rows_ready(&g_cache, 0, BAND_HEIGHT) == 0);
    CHECK(tb_band_cache_publish(&g_cache, 12) == 1);
    CHECK(tb_band_cache_rows_ready(&g_cache, 60, BAND_HEIGHT) == 1); /* band 12 */

    CHECK(guards_intact(g_band_words, BAND_WORDS) == 1);
    return 1;
}

int main(void)
{
    struct {
        const char *name;
        int (*fn)(void);
    } tests[] = {
        { "init", test_init },
        { "mapping_and_overwrite", test_mapping_and_overwrite },
        { "publish_cancel_errors", test_publish_cancel_errors },
        { "rows_ready", test_rows_ready },
        { "copy_rows", test_copy_rows },
        { "scroll_exhaustive", test_scroll_exhaustive },
        { "scroll_failure", test_scroll_failure },
        { "publish_visibility", test_publish_visibility },
        { "sixteen_slots", test_sixteen_slots },
        { "begin_protected", test_begin_protected },
        { "odd_band_count", test_odd_band_count },
        { "single_slot", test_single_slot },
    };
    int count = (int)(sizeof(tests) / sizeof(tests[0]));
    int i;

    for (i = 0; i < count; ++i) {
        if (!tests[i].fn()) {
            printf("FAIL %s\n", tests[i].name);
            return 1;
        }
        printf("PASS %s\n", tests[i].name);
    }
    printf("PASS all %d band cache tests\n", count);
    return 0;
}
