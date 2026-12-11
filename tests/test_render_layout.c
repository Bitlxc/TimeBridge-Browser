#include "../src/render_layout.h"

#include <limits.h>
#include <stdio.h>
#include <string.h>

#define GUARD_COUNT 8u
#define MAX_PIXELS  8192u
#define LONG_COUNT  1500u
#define GUARD_A UINT32_C(0x13579BDF)
#define GUARD_B UINT32_C(0x2468ACE0)
#define BACKGROUND UINT32_C(0x7F808080)

#define CHECK(condition)                                                     \
    do {                                                                     \
        if (!(condition)) {                                                  \
            fprintf(stderr, "CHECK failed at %s:%d: %s\n",                 \
                    __FILE__, __LINE__, #condition);                         \
            return 0;                                                        \
        }                                                                    \
    } while (0)

static uint8_t g_a[4] = { 0, 64, 128, 255 };
static uint8_t g_b[3] = { 32, 128, 255 };
static uint8_t g_c[3] = { 255, 128, 1 };
static uint32_t g_storage[GUARD_COUNT + MAX_PIXELS + GUARD_COUNT];
static uint32_t g_reference[MAX_PIXELS];
static uint32_t g_font_lookups[256];
static TbFixed g_widths[256];
static char g_long_word[LONG_COUNT];

uint8_t *get_glyph_bitmap(char c, int *out_w, int *out_h)
{
    unsigned char ch = (unsigned char)c;

    ++g_font_lookups[ch];
    *out_w = 0;
    *out_h = 0;
    switch (ch) {
    case 'A':
        *out_w = 2;
        *out_h = 2;
        return g_a;
    case 'B':
        *out_w = 1;
        *out_h = 3;
        return g_b;
    case 'C':
        *out_w = 3;
        *out_h = 1;
        return g_c;
    case 'Z':
        *out_h = 2;
        return g_a; /* Invalid non-NULL bitmap with zero width. */
#if SIZE_MAX <= UINT32_MAX
    case 'O':
        *out_w = 65536;
        *out_h = 65536;
        return g_a; /* w*h overflows 32-bit size_t; must not be read. */
#endif
    default:
        return NULL; /* Missing glyphs consume advance but draw nothing. */
    }
}

static uint32_t *prepare_canvas(size_t count)
{
    size_t i;

    for (i = 0; i < GUARD_COUNT; ++i) {
        g_storage[i] = GUARD_A;
        g_storage[GUARD_COUNT + count + i] = GUARD_B;
    }
    for (i = 0; i < count; ++i) {
        g_storage[GUARD_COUNT + i] = BACKGROUND;
        g_reference[i] = BACKGROUND;
    }
    return g_storage + GUARD_COUNT;
}

static int compare_canvas(const uint32_t *canvas, size_t count)
{
    size_t i;

    for (i = 0; i < GUARD_COUNT; ++i) {
        CHECK(g_storage[i] == GUARD_A);
        CHECK(g_storage[GUARD_COUNT + count + i] == GUARD_B);
    }
    for (i = 0; i < count; ++i) {
        if (canvas[i] != g_reference[i]) {
            fprintf(stderr, "pixel %u: got=%08X expected=%08X\n",
                    (unsigned)i, (unsigned)canvas[i],
                    (unsigned)g_reference[i]);
            return 0;
        }
    }
    return 1;
}

static uint32_t reference_blend(uint32_t dest, uint8_t alpha)
{
    uint32_t inverse = 255U - alpha;
    uint32_t color = TB_RENDER_TEXT_COLOR;
    uint32_t r = (((color >> 16) & 255U) * alpha +
                  ((dest >> 16) & 255U) * inverse + 127U) / 255U;
    uint32_t g = (((color >> 8) & 255U) * alpha +
                  ((dest >> 8) & 255U) * inverse + 127U) / 255U;
    uint32_t b = ((color & 255U) * alpha +
                  (dest & 255U) * inverse + 127U) / 255U;

    return (dest & UINT32_C(0xFF000000)) |
           (r << 16) | (g << 8) | b;
}

static void reference_draw(int stride, int baseline, int x,
                           const uint8_t *src, int width, int height)
{
    int glyph_y;
    int glyph_x;

    for (glyph_y = 0; glyph_y < height; ++glyph_y) {
        int canvas_y = baseline - height + glyph_y;
        if (canvas_y < 0) {
            continue;
        }
        for (glyph_x = 0; glyph_x < width; ++glyph_x) {
            int canvas_x = x + glyph_x;
            size_t index;
            if (canvas_x >= stride) {
                break;
            }
            index = (size_t)canvas_y * (size_t)stride + (size_t)canvas_x;
            g_reference[index] = reference_blend(
                g_reference[index], src[glyph_y * width + glyph_x]);
        }
    }
}

static void reset_fixture(void)
{
    memset(g_font_lookups, 0, sizeof(g_font_lookups));
    memset(g_widths, 0, sizeof(g_widths));
    g_widths[(unsigned char)'A'] = TB_FP_FROM_INT(2);
    g_widths[(unsigned char)'B'] = TB_FP_FROM_INT(1);
    g_widths[(unsigned char)'C'] = TB_FP_FROM_INT(1);
    g_widths[(unsigned char)'M'] = TB_FP_FROM_INT(1);
    g_widths[(unsigned char)'Z'] = TB_FP_FROM_INT(1);
    g_widths[(unsigned char)'O'] = TB_FP_FROM_INT(1);
    g_widths[(unsigned char)' '] = TB_FP_FROM_INT(1);
}

static int setup_target(TbLayoutCtx *ctx, TbRenderTarget *target,
                        uint32_t *canvas, int stride, TbFixed max_width,
                        TbFixed line_height, TbFixed first_baseline)
{
    target->layout = ctx;
    target->canvas = canvas;
    target->stride = stride;
    target->error = TB_RENDER_OK;
    return tb_layout_init(ctx, max_width, line_height, first_baseline,
                          g_widths, tb_render_target_write, target) ==
           TB_LAYOUT_OK;
}

static int test_basic_pixels_and_font_cache(void)
{
    TbLayoutCtx ctx;
    TbRenderTarget target;
    uint32_t *canvas = prepare_canvas(8 * 6);

    reset_fixture();
    CHECK(setup_target(&ctx, &target, canvas, 8, TB_FP_FROM_INT(10),
                       TB_FP_FROM_INT(4), TB_FP_FROM_INT(5)));
    CHECK(tb_layout_feed(&ctx, "AB C", 4) == TB_LAYOUT_OK);
    CHECK(tb_layout_finish(&ctx) == TB_LAYOUT_OK);
    CHECK(target.error == TB_RENDER_OK);
    CHECK(ctx.active_event == NULL);

    reference_draw(8, 5, 0, g_a, 2, 2);
    reference_draw(8, 5, 2, g_b, 1, 3);
    reference_draw(8, 5, 4, g_c, 3, 1);
    CHECK(compare_canvas(canvas, 8 * 6));

    /* One lookup per glyph, not one lookup per glyph scanline. */
    CHECK(g_font_lookups[(unsigned char)'A'] == 1);
    CHECK(g_font_lookups[(unsigned char)'B'] == 1);
    CHECK(g_font_lookups[(unsigned char)'C'] == 1);
    CHECK(g_font_lookups[(unsigned char)' '] == 0);
    CHECK(tb_render_layout(&ctx, canvas, 8) == TB_RENDER_ESTATE);
    return 1;
}

static int test_fractional_pen_and_baseline(void)
{
    TbLayoutCtx ctx;
    TbRenderTarget target;
    uint32_t *canvas = prepare_canvas(8 * 3);
    int i;

    reset_fixture();
    g_widths[(unsigned char)'A'] = (TbFixed)98304; /* 1.5 pixels. */
    CHECK(setup_target(&ctx, &target, canvas, 8, (TbFixed)294912,
                       TB_FP_FROM_INT(4), (TbFixed)229376)); /* 3.5 -> 3. */
    CHECK(tb_layout_feed(&ctx, "AAA", 3) == TB_LAYOUT_OK);
    CHECK(tb_layout_finish(&ctx) == TB_LAYOUT_OK);
    CHECK(target.error == TB_RENDER_OK);

    for (i = 0; i < 3; ++i) {
        reference_draw(8, 3, (int)(((uint32_t)i * 98304U) >> 16),
                       g_a, 2, 2);
    }
    CHECK(compare_canvas(canvas, 8 * 3));
    return 1;
}

static int test_wrap_and_right_clip(void)
{
    TbLayoutCtx ctx;
    TbRenderTarget target;
    uint32_t *canvas = prepare_canvas(9);

    reset_fixture();
    CHECK(setup_target(&ctx, &target, canvas, 1, TB_FP_FROM_INT(2),
                       TB_FP_FROM_INT(4), TB_FP_FROM_INT(5)));
    CHECK(tb_layout_feed(&ctx, "A B", 3) == TB_LAYOUT_OK);
    CHECK(tb_layout_finish(&ctx) == TB_LAYOUT_OK);
    CHECK(target.error == TB_RENDER_OK);

    reference_draw(1, 5, 0, g_a, 2, 2); /* Second A column is clipped. */
    reference_draw(1, 9, 0, g_b, 1, 3); /* Wrapped word shares next baseline. */
    CHECK(compare_canvas(canvas, 9));
    return 1;
}

static int test_top_clip_and_missing_glyph(void)
{
    TbLayoutCtx ctx;
    TbRenderTarget target;
    uint32_t *canvas = prepare_canvas(2);

    reset_fixture();
    CHECK(setup_target(&ctx, &target, canvas, 2, TB_FP_FROM_INT(10),
                       TB_FP_FROM_INT(4), TB_FP_FROM_INT(1)));
    CHECK(tb_layout_feed(&ctx, "MA", 2) == TB_LAYOUT_OK);
    CHECK(tb_layout_finish(&ctx) == TB_LAYOUT_OK);
    CHECK(target.error == TB_RENDER_OK);

    /* M is invisible; A starts at x=1, loses its top row and right column. */
    reference_draw(2, 1, 1, g_a, 2, 2);
    CHECK(compare_canvas(canvas, 2));
    CHECK(g_font_lookups[(unsigned char)'M'] == 1);
    CHECK(g_font_lookups[(unsigned char)'A'] == 1);
    return 1;
}

static int test_overflow_fragments_keep_pen(void)
{
    TbLayoutCtx ctx;
    TbRenderTarget target;
    uint32_t *canvas = prepare_canvas(LONG_COUNT * 3);
    size_t i;

    reset_fixture();
    memset(g_long_word, 'B', sizeof(g_long_word));
    CHECK(setup_target(&ctx, &target, canvas, LONG_COUNT,
                       TB_FP_FROM_INT(1), TB_FP_FROM_INT(4),
                       TB_FP_FROM_INT(3)));

    /* Forces BEGIN/current/chunk fragments and a 1024+475 renderer batch. */
    CHECK(tb_layout_feed(&ctx, g_long_word, 1) == TB_LAYOUT_OK);
    CHECK(tb_layout_feed(&ctx, g_long_word + 1, 700) == TB_LAYOUT_OK);
    CHECK(tb_layout_feed(&ctx, g_long_word + 701, 799) == TB_LAYOUT_OK);
    CHECK(tb_layout_finish(&ctx) == TB_LAYOUT_OK);
    CHECK(target.error == TB_RENDER_OK);

    for (i = 0; i < LONG_COUNT; ++i) {
        reference_draw(LONG_COUNT, 3, (int)i, g_b, 1, 3);
    }
    CHECK(compare_canvas(canvas, LONG_COUNT * 3));
    CHECK(g_font_lookups[(unsigned char)'B'] == LONG_COUNT);
    return 1;
}

static int test_errors_and_guards(void)
{
    TbLayoutCtx ctx;
    TbRenderTarget target;
    TbLineEvent event;
    uint32_t *canvas = prepare_canvas(4 * 3);

    CHECK(tb_render_layout(NULL, canvas, 4) == TB_RENDER_EINVAL);
    tb_render_target_write(NULL, NULL); /* Must be a harmless no-op. */

    reset_fixture();
    CHECK(setup_target(&ctx, &target, canvas, 4, TB_FP_FROM_INT(10),
                       TB_FP_FROM_INT(4), TB_FP_FROM_INT(3)));
    CHECK(tb_layout_feed(&ctx, "Z", 1) == TB_LAYOUT_OK);
    CHECK(tb_layout_finish(&ctx) == TB_LAYOUT_OK);
    CHECK(target.error == TB_RENDER_EGLYPH);
    CHECK(ctx.active_event == NULL);
    CHECK(compare_canvas(canvas, 4 * 3));
    CHECK(tb_render_layout(&ctx, canvas, 4) == TB_RENDER_ESTATE);

    memset(&event, 0, sizeof(event));
    event.baseline_y = -1;
    ctx.active_event = &event;
    CHECK(tb_render_layout(&ctx, canvas, 4) == TB_RENDER_EINVAL);
    ctx.active_event = NULL;
    CHECK(tb_render_layout(&ctx, canvas, 0) == TB_RENDER_EINVAL);

#if SIZE_MAX <= UINT32_MAX
    prepare_canvas(4 * 3);
    reset_fixture();
    CHECK(setup_target(&ctx, &target, canvas, 4, TB_FP_FROM_INT(10),
                       TB_FP_FROM_INT(4), TB_FP_FROM_INT(3)));
    CHECK(tb_layout_feed(&ctx, "O", 1) == TB_LAYOUT_OK);
    CHECK(tb_layout_finish(&ctx) == TB_LAYOUT_OK);
    CHECK(target.error == TB_RENDER_EOVERFLOW);
    CHECK(compare_canvas(canvas, 4 * 3));
#endif
    return 1;
}

int main(void)
{
    if (!test_basic_pixels_and_font_cache() ||
        !test_fractional_pen_and_baseline() ||
        !test_wrap_and_right_clip() ||
        !test_top_clip_and_missing_glyph() ||
        !test_overflow_fragments_keep_pen() ||
        !test_errors_and_guards()) {
        return 1;
    }
    puts("render_layout: all tests passed");
    return 0;
}
