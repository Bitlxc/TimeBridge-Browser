/*
 * Tests for the TimeBridge progress UI module.
 *
 * Strategy: every painting routine is checked against an independent scalar
 * reference implemented below (ref_fill), plus hard-coded glyph bitmaps for
 * the font itself, so the tests do not simply mirror the implementation.
 * Each canvas lives inside a guard band; every test asserts the guards are
 * intact, which catches off-by-one clipping bugs that would otherwise be
 * invisible on a 1024x768 surface.
 */

#include "../src/progress_bar.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define TEST_W 24
#define TEST_H 12
#define TEST_STRIDE 28 /* deliberately wider than TEST_W: padding must stay put */
#define TEST_PIXELS ((size_t)TEST_STRIDE * (size_t)TEST_H)
#define GUARD 8
#define GUARD_VALUE UINT32_C(0xA5A5A5A5)

#define BG UINT32_C(0xFF101010)
#define FG UINT32_C(0xFF00FF00)
#define TRACK UINT32_C(0xFF404040)

static uint32_t g_area[GUARD + TEST_PIXELS + GUARD];
static uint32_t g_ref[TEST_PIXELS];

static int g_failures = 0;

#define CHECK(cond)                                                          \
    do {                                                                     \
        if (!(cond)) {                                                       \
            printf("  CHECK failed at %s:%d: %s\n",                          \
                   __FILE__, __LINE__, #cond);                               \
            return 0;                                                        \
        }                                                                    \
    } while (0)

/* ------------------------------------------------------------------------- */
/* Harness                                                                   */
/* ------------------------------------------------------------------------- */

static void harness_reset(void)
{
    size_t i;

    for (i = 0; i < GUARD; ++i) {
        g_area[i] = GUARD_VALUE;
        g_area[GUARD + TEST_PIXELS + i] = GUARD_VALUE;
    }
    for (i = 0; i < TEST_PIXELS; ++i) {
        g_area[GUARD + i] = BG;
        g_ref[i] = BG;
    }
}

static int guards_ok(void)
{
    size_t i;

    for (i = 0; i < GUARD; ++i) {
        if (g_area[i] != GUARD_VALUE) {
            printf("  guard #%lu clobbered\n", (unsigned long)i);
            return 0;
        }
        if (g_area[GUARD + TEST_PIXELS + i] != GUARD_VALUE) {
            printf("  trailing guard #%lu clobbered\n", (unsigned long)i);
            return 0;
        }
    }
    return 1;
}

static uint32_t *canvas_base(void)
{
    return g_area + GUARD;
}

static int canvas_setup(TbCanvas *canvas)
{
    return tb_canvas_init(canvas, canvas_base(), TEST_W, TEST_H, TEST_STRIDE);
}

/* Independent reference: paint an unclipped-argument rectangle. */
static void ref_fill(int x, int y, int w, int h, uint32_t color)
{
    int row;
    int col;

    for (row = 0; row < h; ++row) {
        int py = y + row;
        if (py < 0 || py >= TEST_H) {
            continue;
        }
        for (col = 0; col < w; ++col) {
            int px = x + col;
            if (px < 0 || px >= TEST_W) {
                continue;
            }
            g_ref[(size_t)py * TEST_STRIDE + (size_t)px] = color;
        }
    }
}

static int compare_with_ref(void)
{
    int y;
    int x;

    for (y = 0; y < TEST_H; ++y) {
        const uint32_t *got = canvas_base() + (size_t)y * TEST_STRIDE;
        const uint32_t *expect = g_ref + (size_t)y * TEST_STRIDE;
        for (x = 0; x < TEST_STRIDE; ++x) {
            if (got[x] != expect[x]) {
                printf("  pixel (%d,%d): got %08lX expected %08lX\n",
                       x, y, (unsigned long)got[x], (unsigned long)expect[x]);
                return 0;
            }
        }
    }
    return guards_ok();
}

static uint32_t pixel_at(int x, int y)
{
    return canvas_base()[(size_t)y * TEST_STRIDE + (size_t)x];
}

static int count_color(uint32_t color)
{
    size_t i;
    int n = 0;

    for (i = 0; i < TEST_PIXELS; ++i) {
        if (g_area[GUARD + i] == color) {
            ++n;
        }
    }
    return n;
}

/* ------------------------------------------------------------------------- */
/* Canvas                                                                    */
/* ------------------------------------------------------------------------- */

static int test_canvas_init(void)
{
    TbCanvas canvas;
    uint32_t buf[4];

    CHECK(tb_canvas_init(NULL, buf, 2, 2, 2) == TB_PROGRESS_EINVAL);

    CHECK(tb_canvas_init(&canvas, NULL, 2, 2, 2) == TB_PROGRESS_EINVAL);
    CHECK(canvas.pixels == NULL && canvas.width == 0 && canvas.height == 0);

    CHECK(tb_canvas_init(&canvas, buf, 0, 2, 2) == TB_PROGRESS_EINVAL);
    CHECK(tb_canvas_init(&canvas, buf, -1, 2, 2) == TB_PROGRESS_EINVAL);
    CHECK(tb_canvas_init(&canvas, buf, 2, 0, 2) == TB_PROGRESS_EINVAL);
    CHECK(tb_canvas_init(&canvas, buf, 2, -3, 2) == TB_PROGRESS_EINVAL);
    CHECK(tb_canvas_init(&canvas, buf, 2, 2, 1) == TB_PROGRESS_EINVAL);

    CHECK(tb_canvas_init(&canvas, buf, 2, 2, 4) == TB_PROGRESS_OK);
    CHECK(canvas.pixels == buf);
    CHECK(canvas.width == 2 && canvas.height == 2 && canvas.stride == 4);

    /* Dimensions above TB_CANVAS_MAX_DIM are rejected, not wrapped. */
    CHECK(tb_canvas_init(&canvas, buf, 1, TB_CANVAS_MAX_DIM + 1, 1) ==
          TB_PROGRESS_EINVAL);
    CHECK(tb_canvas_init(&canvas, buf, 1, 1, TB_CANVAS_MAX_DIM + 1) ==
          TB_PROGRESS_EINVAL);
    return 1;
}

/* ------------------------------------------------------------------------- */
/* Rectangles and clipping                                                   */
/* ------------------------------------------------------------------------- */

static int test_fill_rect_clipping(void)
{
    TbCanvas canvas;

    harness_reset();
    CHECK(canvas_setup(&canvas) == TB_PROGRESS_OK);

    /* Inside. */
    tb_fill_rect(&canvas, 3, 2, 5, 4, FG);
    ref_fill(3, 2, 5, 4, FG);

    /* Off every edge by more than the rectangle size, then partially. */
    tb_fill_rect(&canvas, -80, 1, 4, 2, TRACK);
    ref_fill(-80, 1, 4, 2, TRACK);

    tb_fill_rect(&canvas, -3, 5, 8, 2, TRACK);
    ref_fill(-3, 5, 8, 2, TRACK);

    tb_fill_rect(&canvas, TEST_W - 2, 0, 9, 3, TRACK);
    ref_fill(TEST_W - 2, 0, 9, 3, TRACK);

    tb_fill_rect(&canvas, 0, -4, 3, 7, TRACK);
    ref_fill(0, -4, 3, 7, TRACK);

    tb_fill_rect(&canvas, 2, TEST_H - 3, 4, 10, TRACK);
    ref_fill(2, TEST_H - 3, 4, 10, TRACK);

    /* Huge rectangles must behave like "cover everything". */
    tb_fill_rect(&canvas, -1000, -1000, 4000, 4000, BG);
    ref_fill(-1000, -1000, 4000, 4000, BG);

    /* Degenerate and fully outside: no writes at all. */
    tb_fill_rect(&canvas, 0, 0, 0, 5, FG);
    tb_fill_rect(&canvas, 0, 0, 5, 0, FG);
    tb_fill_rect(&canvas, 0, 0, -4, -4, FG);
    tb_fill_rect(&canvas, TEST_W + 5, 0, 4, 4, FG);
    tb_fill_rect(&canvas, 0, TEST_H + 5, 4, 4, FG);

    /* NULL canvas is a no-op, not a crash. */
    tb_fill_rect(NULL, 0, 0, 2, 2, FG);

    CHECK(compare_with_ref());
    return 1;
}

/* ------------------------------------------------------------------------- */
/* Bar                                                                       */
/* ------------------------------------------------------------------------- */

static int test_bar_width(void)
{
    CHECK(tb_bar_fill_width(10, 0) == 0);
    CHECK(tb_bar_fill_width(10, 500) == 5);
    CHECK(tb_bar_fill_width(10, 999) == 10);
    CHECK(tb_bar_fill_width(10, 1000) == 10);
    CHECK(tb_bar_fill_width(10, 5000) == 10);
    CHECK(tb_bar_fill_width(7, 500) == 4); /* round(3.5) */
    CHECK(tb_bar_fill_width(1, 499) == 0); /* round(0.499) */
    CHECK(tb_bar_fill_width(1, 500) == 1); /* round(0.5) */
    CHECK(tb_bar_fill_width(0, 500) == 0);
    CHECK(tb_bar_fill_width(-5, 500) == 0);
    CHECK(tb_bar_fill_width(3, 1) == 0); /* round(0.003) */
    return 1;
}

static int test_bar_pixels(void)
{
    TbCanvas canvas;

    harness_reset();
    CHECK(canvas_setup(&canvas) == TB_PROGRESS_OK);

    tb_draw_bar(&canvas, 2, 3, 10, 2, 500, TRACK, FG);
    ref_fill(2, 3, 10, 2, TRACK);
    ref_fill(2, 3, 5, 2, FG);
    CHECK(compare_with_ref());

    /* Complete bar covers the whole track. */
    harness_reset();
    CHECK(canvas_setup(&canvas) == TB_PROGRESS_OK);
    tb_draw_bar(&canvas, 1, 1, 6, 1, 1000, TRACK, FG);
    ref_fill(1, 1, 6, 1, TRACK);
    ref_fill(1, 1, 6, 1, FG);
    CHECK(compare_with_ref());

    /* Zero progress paints only the track. */
    harness_reset();
    CHECK(canvas_setup(&canvas) == TB_PROGRESS_OK);
    tb_draw_bar(&canvas, 1, 1, 6, 1, 0, TRACK, FG);
    ref_fill(1, 1, 6, 1, TRACK);
    CHECK(compare_with_ref());

    /* Partially off-screen: the visible part must still be positioned right. */
    harness_reset();
    CHECK(canvas_setup(&canvas) == TB_PROGRESS_OK);
    tb_draw_bar(&canvas, -3, -1, 12, 3, 500, TRACK, FG);
    ref_fill(-3, -1, 12, 3, TRACK);
    ref_fill(-3, -1, 6, 3, FG);
    CHECK(compare_with_ref());

    /* Entirely off-screen: nothing painted. */
    harness_reset();
    CHECK(canvas_setup(&canvas) == TB_PROGRESS_OK);
    tb_draw_bar(&canvas, TEST_W + 4, 2, 8, 2, 500, TRACK, FG);
    tb_draw_bar(&canvas, 2, -8, 8, 2, 500, TRACK, FG);
    tb_draw_bar(&canvas, 2, 2, 0, 2, 500, TRACK, FG);
    tb_draw_bar(NULL, 0, 0, 8, 2, 500, TRACK, FG);
    CHECK(count_color(TRACK) == 0);
    CHECK(count_color(FG) == 0);
    CHECK(guards_ok());
    return 1;
}

/* ------------------------------------------------------------------------- */
/* Glyphs and text                                                           */
/* ------------------------------------------------------------------------- */

static int test_glyph_pixels(void)
{
    TbCanvas canvas;

    /*
     * '1' at scale 1, origin (2,1). Independent expectation for the classic
     * 5x7 bitmap:
     *   row 0  0x04  -> col 2
     *   row 1  0x0C  -> cols 1,2
     *   row 2  0x04  -> col 2
     *   row 3  0x04  -> col 2
     *   row 4  0x04  -> col 2
     *   row 5  0x04  -> col 2
     *   row 6  0x0E  -> cols 1,2,3
     * Total lit dots: 1 + 2 + 4*1 + 3 = 10.
     */
    harness_reset();
    CHECK(canvas_setup(&canvas) == TB_PROGRESS_OK);
    tb_draw_text(&canvas, 2, 1, 1, "1", 1, FG);

    CHECK(count_color(FG) == 10);
    CHECK(pixel_at(2 + 2, 1 + 0) == FG);
    CHECK(pixel_at(2 + 1, 1 + 1) == FG);
    CHECK(pixel_at(2 + 2, 1 + 1) == FG);
    CHECK(pixel_at(2 + 2, 1 + 5) == FG);
    CHECK(pixel_at(2 + 1, 1 + 6) == FG);
    CHECK(pixel_at(2 + 2, 1 + 6) == FG);
    CHECK(pixel_at(2 + 3, 1 + 6) == FG);
    CHECK(pixel_at(2 + 0, 1 + 0) == BG);
    CHECK(pixel_at(2 + 4, 1 + 3) == BG);
    CHECK(pixel_at(2 + 2, 1 + 7) == BG);
    CHECK(guards_ok());

    /*
     * '0' at scale 2, origin (0,0): 16 lit dots, each a 2x2 block -> 64 pixels.
     * Row 0 of '0' is 0x0E (cols 1,2,3), so (0,0) and (1,1) stay background
     * while (2,0) and (3,1) are lit.
     */
    harness_reset();
    CHECK(canvas_setup(&canvas) == TB_PROGRESS_OK);
    tb_draw_text(&canvas, 0, 0, 2, "0", 1, FG);

    CHECK(count_color(FG) == 64);
    CHECK(pixel_at(0, 0) == BG);
    CHECK(pixel_at(1, 1) == BG);
    CHECK(pixel_at(2, 0) == FG);
    CHECK(pixel_at(3, 1) == FG);
    CHECK(pixel_at(0, 2) == FG); /* row 1 of '0' is 0x11: cols 0 and 4 */
    CHECK(pixel_at(8, 2) == FG);
    CHECK(guards_ok());
    return 1;
}

static int test_text_clipping_consistency(void)
{
    TbCanvas reference_canvas;
    TbCanvas clipped_canvas;
    uint32_t reference_copy[TEST_PIXELS];
    int shift_x = 3;
    int shift_y = 2;
    int y;
    int x;

    /* Draw fully inside ("42%" is 17 px wide, so x <= 7 keeps it on canvas). */
    harness_reset();
    CHECK(canvas_setup(&reference_canvas) == TB_PROGRESS_OK);
    tb_draw_text(&reference_canvas, 5, 4, 1, "42%", 3, FG);
    CHECK(guards_ok());
    memcpy(reference_copy, canvas_base(), sizeof(reference_copy));

    /* Same text shifted so its top-left corner leaves the canvas. */
    harness_reset();
    CHECK(canvas_setup(&clipped_canvas) == TB_PROGRESS_OK);
    tb_draw_text(&clipped_canvas, 5 - shift_x, 4 - shift_y, 1, "42%", 3, FG);
    CHECK(guards_ok());

    for (y = 0; y < TEST_H; ++y) {
        for (x = 0; x < TEST_W; ++x) {
            int ref_x = x + shift_x;
            int ref_y = y + shift_y;
            uint32_t expect;

            if (ref_x >= TEST_W || ref_y >= TEST_H) {
                expect = BG;
            } else {
                expect = reference_copy[(size_t)ref_y * TEST_STRIDE +
                                        (size_t)ref_x];
            }
            CHECK(pixel_at(x, y) == expect);
        }
    }

    /* Wildly off-canvas origins must not write or crash. */
    harness_reset();
    CHECK(canvas_setup(&clipped_canvas) == TB_PROGRESS_OK);
    tb_draw_text(&clipped_canvas, -100, -100, 1, "99", 2, FG);
    tb_draw_text(&clipped_canvas, TEST_W + 50, 2, 1, "99", 2, FG);
    tb_draw_text(&clipped_canvas, 2, TEST_H + 50, 1, "99", 2, FG);
    tb_draw_text(NULL, 0, 0, 1, "9", 1, FG);
    tb_draw_text(&clipped_canvas, 0, 0, 0, "9", 1, FG);
    tb_draw_text(&clipped_canvas, 0, 0, 1, NULL, 1, FG);
    CHECK(count_color(FG) == 0);
    CHECK(guards_ok());
    return 1;
}

static int test_text_advance_and_width(void)
{
    TbCanvas canvas;

    /* Unsupported bytes still advance by 6*scale, keeping layout stable. */
    harness_reset();
    CHECK(canvas_setup(&canvas) == TB_PROGRESS_OK);
    tb_draw_text(&canvas, 1, 1, 1, "x1", 2, FG);
    CHECK(pixel_at(1 + 2, 1) == BG);      /* 'x' painted nothing */
    CHECK(pixel_at(1 + 6 + 2, 1) == FG);  /* '1' sat one advance later */
    CHECK(guards_ok());

    CHECK(tb_text_width(1, "12s", 3) == 17); /* 3*6 - 1 */
    CHECK(tb_text_width(2, "12s", 3) == 34); /* 3*12 - 2 */
    CHECK(tb_text_width(1, "", 0) == 0);
    CHECK(tb_text_width(0, "12", 2) == 0);
    CHECK(tb_text_width(-1, "12", 2) == 0);
    CHECK(tb_text_width(1, NULL, 2) == 0);
    CHECK(tb_text_width(1, "1", 1) == 5);
    return 1;
}

/*
 * Every printable byte must map exactly as documented: the glyph set is
 * 0-9 . : s m % - ?, and everything else (plus space) must paint nothing but
 * still advance. This is the test that catches an abbreviated index table
 * being silently zero-filled, which would map 'm'/'s' onto glyph 0 = '0'.
 */
static int test_glyph_coverage(void)
{
    static const char defined[] = "0123456789.:sm%-?";
    TbCanvas canvas;
    int ch;

    for (ch = 0x20; ch <= 0x7E; ++ch) {
        char text[2];
        int painted;

        text[0] = (char)ch;
        text[1] = '\0';
        harness_reset();
        CHECK(canvas_setup(&canvas) == TB_PROGRESS_OK);
        tb_draw_text(&canvas, 0, 0, 1, text, 1, FG);
        CHECK(guards_ok());
        painted = count_color(FG);

        if (ch != ' ' && strchr(defined, ch) != NULL) {
            if (painted == 0) {
                printf("  char 0x%02X (%c) should paint but did not\n",
                       ch, ch);
                return 0;
            }
        } else if (painted != 0) {
            printf("  char 0x%02X should paint nothing, painted %d px\n",
                   ch, painted);
            return 0;
        }
    }

    /* 's' and 'm' are not '0': distinct dot counts prove distinct glyphs. */
    harness_reset();
    CHECK(canvas_setup(&canvas) == TB_PROGRESS_OK);
    tb_draw_text(&canvas, 0, 0, 1, "s", 1, FG);
    CHECK(count_color(FG) == 12);

    harness_reset();
    CHECK(canvas_setup(&canvas) == TB_PROGRESS_OK);
    tb_draw_text(&canvas, 0, 0, 1, "m", 1, FG);
    CHECK(count_color(FG) == 15);

    harness_reset();
    CHECK(canvas_setup(&canvas) == TB_PROGRESS_OK);
    tb_draw_text(&canvas, 0, 0, 1, "0", 1, FG);
    CHECK(count_color(FG) == 19);
    return 1;
}

/* ------------------------------------------------------------------------- */
/* ETA sampling and smoothing                                                */
/* ------------------------------------------------------------------------- */

static int test_eta_sample(void)
{
    CHECK(tb_eta_sample(0, 500) == 0);
    CHECK(tb_eta_sample(1000, 500) == 1000);
    CHECK(tb_eta_sample(2000, 250) == 6000);
    CHECK(tb_eta_sample(2, 3) == 665);    /* 665.33 rounds up from 664.66 */
    CHECK(tb_eta_sample(1000, 999) == 1); /* 1.001 -> 1 */
    CHECK(tb_eta_sample(1, 2) == 499);    /* exact 499 */

    /* No progress: ETA undefined, never a division by zero. */
    CHECK(tb_eta_sample(12345, 0) == TB_ETA_UNKNOWN);
    CHECK(tb_eta_sample(0, 0) == TB_ETA_UNKNOWN);

    /* Complete: no time left, permille above 1000 clamped. */
    CHECK(tb_eta_sample(12345, 1000) == 0);
    CHECK(tb_eta_sample(12345, 5000) == 0);

    /* Saturation instead of wrap, including the extreme elapsed value. */
    CHECK(tb_eta_sample(TB_ETA_MAX_MS, 1) == TB_ETA_MAX_MS);
    CHECK(tb_eta_sample(0xFFFFFFFFU, 1) == TB_ETA_MAX_MS);

    /*
     * permille 999 leaves span = 1, so the estimate stays finite:
     *   0xFFFFFFFF * 1 / 999 = 4299266 + 561/999 -> round up -> 4299267.
     */
    CHECK(tb_eta_sample(0xFFFFFFFFU, 999) == 4299267U);
    return 1;
}

static int test_eta_update(void)
{
    TbEtaState state;

    tb_eta_reset(&state);
    CHECK(state.valid == 0);
    CHECK(state.smoothed_ms == 0);

    /* First sample is adopted unchanged (no decay from an implicit zero). */
    CHECK(tb_eta_update(&state, 1000, 500) == 1000);
    CHECK(state.valid == 1);

    /* (3*1000 + 2000 + 2) / 4 = 1250 */
    CHECK(tb_eta_update(&state, 2000, 500) == 1250);
    /* (3*1250 + 2000 + 2) / 4 = 1438 */
    CHECK(tb_eta_update(&state, 2000, 500) == 1438);
    CHECK(state.smoothed_ms == 1438);
    CHECK(state.elapsed_ms == 2000);
    CHECK(state.permille == 500);

    /* Unknown progress invalidates the state. */
    CHECK(tb_eta_update(&state, 3000, 0) == TB_ETA_UNKNOWN);
    CHECK(state.valid == 0);
    CHECK(state.smoothed_ms == 0);

    /* After invalidation the next real sample is adopted directly. */
    CHECK(tb_eta_update(&state, 4000, 500) == 4000);
    CHECK(state.valid == 1);

    /* Completion pins the estimate to zero. */
    CHECK(tb_eta_update(&state, 4000, 1000) == 0);
    CHECK(state.smoothed_ms == 0);

    /* Saturating corner: previous and sample both at the maximum. */
    tb_eta_reset(&state);
    CHECK(tb_eta_update(&state, 0xFFFFFFFFU, 1) == TB_ETA_MAX_MS);
    CHECK(tb_eta_update(&state, 0xFFFFFFFFU, 1) == TB_ETA_MAX_MS);

    /* NULL state is safe. */
    CHECK(tb_eta_update(NULL, 1000, 500) == TB_ETA_UNKNOWN);
    tb_eta_reset(NULL);
    return 1;
}

static int test_eta_update_limited(void)
{
    TbEtaState state;

    tb_eta_reset(&state);
    /* No previous value: the rise limit does not apply to the first sample. */
    CHECK(tb_eta_update_limited(&state, 1000, 500, 100) == 1000);

    /*
     * sample = round(100000 * 100 / 900) = 11111
     * raw EMA = (3*1000 + 11111 + 2)/4 = 3528
     * rise 2528 > 100, so the result is clamped to 1000 + 100.
     */
    CHECK(tb_eta_update_limited(&state, 100000, 900, 100) == 1100);
    CHECK(state.smoothed_ms == 1100);

    /* Clamping repeatedly keeps the climb at exactly max_rise per update. */
    CHECK(tb_eta_update_limited(&state, 100000, 900, 100) == 1200);
    CHECK(tb_eta_update_limited(&state, 100000, 900, 100) == 1300);

    /* A sudden speed-up may lower the ETA immediately. */
    CHECK(tb_eta_update_limited(&state, 10, 900, 100) < 1300);

    /* max_rise_ms == 0 freezes any increase but still allows decreases. */
    tb_eta_reset(&state);
    CHECK(tb_eta_update_limited(&state, 1000, 500, 0) == 1000);
    CHECK(tb_eta_update_limited(&state, 100000, 900, 0) == 1000);

    /* The cap saturates instead of wrapping near the maximum. */
    tb_eta_reset(&state);
    CHECK(tb_eta_update_limited(&state, 0xFFFFFFFFU, 1, 0xFFFFFFFFU) ==
          TB_ETA_MAX_MS);

    CHECK(tb_eta_update_limited(NULL, 1000, 500, 100) == TB_ETA_UNKNOWN);
    return 1;
}

/* ------------------------------------------------------------------------- */
/* Formatting                                                                */
/* ------------------------------------------------------------------------- */

static int expect_format(const char *label, size_t got, const char *text,
                         const char *expected)
{
    if (strcmp(text, expected) != 0) {
        printf("  %s: got \"%s\" expected \"%s\"\n", label, text, expected);
        (void)got;
        return 0;
    }
    if (got != strlen(expected)) {
        printf("  %s: length %lu expected %lu\n", label,
               (unsigned long)got, (unsigned long)strlen(expected));
        return 0;
    }
    return 1;
}

static int test_format_eta(void)
{
    char buf[24];
    size_t n;

    n = tb_format_eta(buf, sizeof(buf), 0);
    CHECK(expect_format("eta 0", n, buf, "0.0s"));

    n = tb_format_eta(buf, sizeof(buf), 3200);
    CHECK(expect_format("eta 3200", n, buf, "3.2s"));

    n = tb_format_eta(buf, sizeof(buf), 1000);
    CHECK(expect_format("eta 1000", n, buf, "1.0s"));

    n = tb_format_eta(buf, sizeof(buf), 50); /* half-up to 0.1s */
    CHECK(expect_format("eta 50", n, buf, "0.1s"));

    n = tb_format_eta(buf, sizeof(buf), 49);
    CHECK(expect_format("eta 49", n, buf, "0.0s"));

    n = tb_format_eta(buf, sizeof(buf), 59949);
    CHECK(expect_format("eta 59949", n, buf, "59.9s"));

    /* Rounds across the minute boundary instead of printing "60.0s". */
    n = tb_format_eta(buf, sizeof(buf), 59960);
    CHECK(expect_format("eta 59960", n, buf, "1m00s"));

    n = tb_format_eta(buf, sizeof(buf), 83000);
    CHECK(expect_format("eta 83000", n, buf, "1m23s"));

    n = tb_format_eta(buf, sizeof(buf), TB_ETA_UNKNOWN);
    CHECK(expect_format("eta unknown", n, buf, "--"));

    /* Buffer handling: exact fit, one byte short, NULL, zero capacity. */
    n = tb_format_eta(buf, 5, 3200);
    CHECK(expect_format("eta exact fit", n, buf, "3.2s"));
    CHECK(tb_format_eta(buf, 4, 3200) == 0);
    CHECK(tb_format_eta(NULL, 8, 3200) == 0);
    CHECK(tb_format_eta(buf, 0, 3200) == 0);
    CHECK(tb_format_eta(buf, 3, 0) == 0); /* "0.0s" needs 5 */
    return 1;
}

static int test_format_percent(void)
{
    char buf[8];
    size_t n;

    n = tb_format_percent(buf, sizeof(buf), 0);
    CHECK(expect_format("pct 0", n, buf, "0%"));

    n = tb_format_percent(buf, sizeof(buf), 620);
    CHECK(expect_format("pct 620", n, buf, "62%"));

    n = tb_format_percent(buf, sizeof(buf), 625); /* half-up */
    CHECK(expect_format("pct 625", n, buf, "63%"));

    n = tb_format_percent(buf, sizeof(buf), 994);
    CHECK(expect_format("pct 994", n, buf, "99%"));

    n = tb_format_percent(buf, sizeof(buf), 995);
    CHECK(expect_format("pct 995", n, buf, "100%"));

    n = tb_format_percent(buf, sizeof(buf), 1000);
    CHECK(expect_format("pct 1000", n, buf, "100%"));

    n = tb_format_percent(buf, sizeof(buf), 1200);
    CHECK(expect_format("pct 1200", n, buf, "100%"));

    CHECK(tb_format_percent(buf, 3, 620) == 0); /* needs 4 with NUL */
    CHECK(tb_format_percent(NULL, 8, 620) == 0);
    return 1;
}

/* ------------------------------------------------------------------------- */
/* Status line integration                                                   */
/* ------------------------------------------------------------------------- */

static int test_draw_status(void)
{
    TbCanvas canvas;
    uint32_t composed[TEST_PIXELS];
    char percent[8];
    char eta[24];
    size_t percent_len;
    size_t eta_len;
    int pen;
    int y;
    int x;

    harness_reset();
    CHECK(canvas_setup(&canvas) == TB_PROGRESS_OK);
    tb_draw_status(&canvas, 1, 2, 1, 3200, 620, FG);
    CHECK(guards_ok());
    memcpy(composed, canvas_base(), sizeof(composed));

    /* Rebuild the expected line from the same public primitives. */
    harness_reset();
    CHECK(canvas_setup(&canvas) == TB_PROGRESS_OK);
    percent_len = tb_format_percent(percent, sizeof(percent), 620);
    eta_len = tb_format_eta(eta, sizeof(eta), 3200);
    CHECK(percent_len == 3 && eta_len == 4);
    tb_draw_text(&canvas, 1, 2, 1, percent, percent_len, FG);
    pen = 1 + tb_text_width(1, percent, percent_len) +
          TB_PROGRESS_GLYPH_ADVANCE;
    tb_draw_text(&canvas, pen, 2, 1, eta, eta_len, FG);

    for (y = 0; y < TEST_H; ++y) {
        for (x = 0; x < TEST_STRIDE; ++x) {
            size_t index = (size_t)y * TEST_STRIDE + (size_t)x;
            CHECK(canvas_base()[index] == composed[index]);
        }
    }

    /* Unknown ETA renders "--"; unknown progress still shows "0%" and "--". */
    harness_reset();
    CHECK(canvas_setup(&canvas) == TB_PROGRESS_OK);
    tb_draw_status(&canvas, 0, 0, 1, TB_ETA_UNKNOWN, 0, FG);
    CHECK(count_color(FG) > 0);
    CHECK(guards_ok());

    tb_draw_status(NULL, 0, 0, 1, 3200, 620, FG);
    return 1;
}

/* ------------------------------------------------------------------------- */
/* main                                                                      */
/* ------------------------------------------------------------------------- */

typedef struct TestCase {
    const char *name;
    int (*run)(void);
} TestCase;

int main(void)
{
    static const TestCase cases[] = {
        {"canvas init validation", test_canvas_init},
        {"fill_rect clipping", test_fill_rect_clipping},
        {"bar fill width", test_bar_width},
        {"bar pixels", test_bar_pixels},
        {"glyph pixels", test_glyph_pixels},
        {"text clipping consistency", test_text_clipping_consistency},
        {"text advance and width", test_text_advance_and_width},
        {"glyph coverage", test_glyph_coverage},
        {"eta sample", test_eta_sample},
        {"eta update (EMA)", test_eta_update},
        {"eta update (rise limit)", test_eta_update_limited},
        {"format eta", test_format_eta},
        {"format percent", test_format_percent},
        {"draw status", test_draw_status}
    };
    size_t i;
    int failed = 0;

    for (i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        int ok = cases[i].run();
        printf("%s: %s\n", ok ? "PASS" : "FAIL", cases[i].name);
        if (!ok) {
            ++failed;
        }
    }

    g_failures = failed;
    if (failed != 0) {
        printf("%d test(s) failed\n", failed);
        return 1;
    }
    printf("all %lu progress_bar tests passed\n",
           (unsigned long)(sizeof(cases) / sizeof(cases[0])));
    return 0;
}
