#include "bmp_writer.h"
#include "font8x8.h"
#include "../src/render_layout.h"

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#define DEMO_WIDTH  1024
#define DEMO_HEIGHT 768
#define DEMO_MAX_TEXT_WIDTH 600
#define DEMO_MARGIN_X 48
#define DEMO_FIRST_BASELINE 88
#define DEMO_LINE_HEIGHT 32
#define DEMO_CHUNK_SIZE 17
#define DEMO_OUTPUT_FILE "output_aa.bmp"

/* 3 MiB in BSS: no heap allocation and nothing to free at shutdown. */
static uint32_t g_canvas[DEMO_WIDTH * DEMO_HEIGHT];
static TbFixed g_widths[256];
static TbLayoutCtx g_layout;
static TbRenderTarget g_target;

static const char g_text[] =
    "Hello World! This is TimeBridge-Browser. "
    "Supercalifragilisticexpialidocious is a very long word "
    "that needs to wrap properly.";

int main(void)
{
    size_t i;
    size_t offset = 0;
    size_t text_length = sizeof(g_text) - 1U;
    int result;

    for (i = 0; i < sizeof(g_canvas) / sizeof(g_canvas[0]); ++i) {
        g_canvas[i] = UINT32_C(0xFFF0F0F0);
    }
    for (i = 0; i < 256U; ++i) {
        g_widths[i] = TB_FP_FROM_INT(DEMO_FONT_ADVANCE);
    }
    demo_font_init();

    /*
     * Offsetting the base pointer supplies a left margin while preserving the
     * original 1024-pixel row stride. The 600-pixel layout limit stays well
     * inside the allocated canvas for this demo.
     */
    g_target.layout = &g_layout;
    g_target.canvas = g_canvas + DEMO_MARGIN_X;
    g_target.stride = DEMO_WIDTH;
    g_target.error = TB_RENDER_OK;

    result = tb_layout_init(&g_layout,
                            TB_FP_FROM_INT(DEMO_MAX_TEXT_WIDTH),
                            TB_FP_FROM_INT(DEMO_LINE_HEIGHT),
                            TB_FP_FROM_INT(DEMO_FIRST_BASELINE),
                            g_widths,
                            tb_render_target_write,
                            &g_target);
    if (result != TB_LAYOUT_OK) {
        fprintf(stderr, "tb_layout_init failed: %d\n", result);
        return 1;
    }

    /* Deliberately split words across chunks to exercise streaming state. */
    while (offset < text_length) {
        size_t count = text_length - offset;
        if (count > DEMO_CHUNK_SIZE) {
            count = DEMO_CHUNK_SIZE;
        }
        result = tb_layout_feed(&g_layout, g_text + offset, count);
        if (result != TB_LAYOUT_OK || g_target.error != TB_RENDER_OK) {
            fprintf(stderr, "layout/render failed: layout=%d render=%d\n",
                    result, g_target.error);
            return 1;
        }
        offset += count;
    }

    result = tb_layout_finish(&g_layout);
    if (result != TB_LAYOUT_OK || g_target.error != TB_RENDER_OK) {
        fprintf(stderr, "finish failed: layout=%d render=%d\n",
                result, g_target.error);
        return 1;
    }

    if (save_bmp_24(g_canvas, DEMO_WIDTH, DEMO_HEIGHT,
                    DEMO_OUTPUT_FILE) != 0) {
        fputs("could not write " DEMO_OUTPUT_FILE "\n", stderr);
        return 1;
    }

    puts(DEMO_OUTPUT_FILE ": 1024x768, uncompressed 24-bit");
    puts("12x24 gray-alpha glyphs: fixed-point bilinear filtering.");
    puts("Static canvas/font storage: no malloc or free required.");
    return 0;
}
