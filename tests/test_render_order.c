#include "../src/render_layout.h"

#include <stdio.h>
#include <string.h>

#define CHECK(condition)                                                     \
    do {                                                                     \
        if (!(condition)) {                                                  \
            fprintf(stderr, "CHECK failed at %s:%d: %s\n",                 \
                    __FILE__, __LINE__, #condition);                         \
            return 0;                                                        \
        }                                                                    \
    } while (0)

typedef struct ProbeCall {
    size_t dest_index;
    const uint8_t *src;
    int width;
    int height;
} ProbeCall;

static uint8_t g_a[4] = { 1, 2, 3, 4 };
static uint8_t g_b[3] = { 5, 6, 7 };
static uint32_t g_canvas[8 * 6];
static TbFixed g_widths[256];
static ProbeCall g_calls[16];
static size_t g_call_count;
static int g_probe_failed;
static int g_a_lookups;
static int g_b_lookups;

/* render_layout.c is compiled with TB_RENDER_BLEND=probe_blend_glyph_swar. */
void probe_blend_glyph_swar(uint32_t *dest, const uint8_t *src_alpha,
                            int width, int height, uint32_t color)
{
    if (g_call_count >= sizeof(g_calls) / sizeof(g_calls[0]) ||
        color != TB_RENDER_TEXT_COLOR) {
        g_probe_failed = 1;
        return;
    }
    g_calls[g_call_count].dest_index = (size_t)(dest - g_canvas);
    g_calls[g_call_count].src = src_alpha;
    g_calls[g_call_count].width = width;
    g_calls[g_call_count].height = height;
    ++g_call_count;
}

uint8_t *get_glyph_bitmap(char c, int *out_w, int *out_h)
{
    if (c == 'A') {
        ++g_a_lookups;
        *out_w = 2;
        *out_h = 2;
        return g_a;
    }
    if (c == 'B') {
        ++g_b_lookups;
        *out_w = 1;
        *out_h = 3;
        return g_b;
    }
    *out_w = 0;
    *out_h = 0;
    return NULL;
}

static int test_global_y_major_order(void)
{
    static const ProbeCall expected[5] = {
        { 18, g_b,     1, 1 }, /* canvas y=2: B row 0. */
        { 24, g_a,     2, 1 }, /* canvas y=3: A row 0, then B row 1. */
        { 26, g_b + 1, 1, 1 },
        { 32, g_a + 2, 2, 1 }, /* canvas y=4: A row 1, then B row 2. */
        { 34, g_b + 2, 1, 1 }
    };
    TbLayoutCtx ctx;
    TbRenderTarget target;
    size_t i;

    memset(g_widths, 0, sizeof(g_widths));
    g_widths[(unsigned char)'A'] = TB_FP_FROM_INT(2);
    g_widths[(unsigned char)'B'] = TB_FP_FROM_INT(1);
    g_widths[(unsigned char)' '] = TB_FP_FROM_INT(1);

    target.layout = &ctx;
    target.canvas = g_canvas;
    target.stride = 8;
    target.error = TB_RENDER_OK;
    CHECK(tb_layout_init(&ctx, TB_FP_FROM_INT(10), TB_FP_FROM_INT(4),
                         TB_FP_FROM_INT(5), g_widths,
                         tb_render_target_write, &target) == TB_LAYOUT_OK);
    CHECK(tb_layout_feed(&ctx, "AB", 2) == TB_LAYOUT_OK);
    CHECK(tb_layout_finish(&ctx) == TB_LAYOUT_OK);
    CHECK(target.error == TB_RENDER_OK);

    CHECK(!g_probe_failed);
    CHECK(g_call_count == 5);
    for (i = 0; i < 5; ++i) {
        CHECK(g_calls[i].dest_index == expected[i].dest_index);
        CHECK(g_calls[i].src == expected[i].src);
        CHECK(g_calls[i].width == expected[i].width);
        CHECK(g_calls[i].height == 1);
    }
    CHECK(g_a_lookups == 1);
    CHECK(g_b_lookups == 1);
    return 1;
}

int main(void)
{
    if (!test_global_y_major_order()) {
        return 1;
    }
    puts("render_order: global Y-major calls passed");
    return 0;
}
