#include <stdio.h>
#include <string.h>

#include "../demo/font8x8.h"
#include "../src/render_layout.h"

#define WIDTH 64
#define HEIGHT 256
#define BAND_HEIGHT 16
#define BAND_COUNT (HEIGHT / BAND_HEIGHT)
#define BACKGROUND 0xFFF0F0F0U

static uint32_t reference[WIDTH * HEIGHT];
static uint32_t actual[WIDTH * HEIGHT];
static TbFixed widths[256];

static const char text[] =
    "aa bb cc extraordinarilylongword dd ee ff";

typedef struct BandTarget {
    TbLayoutCtx *layout;
    int band;
    int error;
} BandTarget;

static void fill(uint32_t *pixels)
{
    size_t i;
    for (i = 0; i < WIDTH * HEIGHT; ++i) {
        pixels[i] = BACKGROUND;
    }
}

static void band_write(void *user, const TbLineEvent *event)
{
    BandTarget *target = (BandTarget *)user;
    (void)event;
    if (target->error == TB_RENDER_OK) {
        target->error = tb_render_layout_band(
            target->layout,
            actual + (size_t)target->band * WIDTH * BAND_HEIGHT,
            WIDTH, target->band * BAND_HEIGHT, BAND_HEIGHT);
    }
}

int main(void)
{
    TbRenderTarget full;
    TbLayoutCtx full_layout;
    int c;
    int band;
    int result;

    demo_font_init();
    for (c = 0; c < 256; ++c) {
        widths[c] = TB_FP_FROM_INT((c >= 0x20 && c <= 0x7e)
                                   ? DEMO_FONT_ADVANCE : 0);
    }

    fill(reference);
    full.layout = &full_layout;
    full.canvas = reference;
    full.stride = WIDTH;
    full.error = TB_RENDER_OK;
    result = tb_layout_init(&full_layout, TB_FP_FROM_INT(48),
                            TB_FP_FROM_INT(32), TB_FP_FROM_INT(28),
                            widths, tb_render_target_write, &full);
    if (result != 0) {
        return 1;
    }
    result = tb_layout_feed(&full_layout, text, sizeof(text) - 1U);
    if (result == 0) {
        result = tb_layout_finish(&full_layout);
    }
    if (result != 0 || full.error != TB_RENDER_OK) {
        return 2;
    }

    for (band = 0; band < BAND_COUNT; ++band) {
        BandTarget target;
        size_t i;
        target.layout = NULL;
        target.band = band;
        target.error = TB_RENDER_OK;
        fill(actual);
        {
            TbLayoutCtx layout;
            target.layout = &layout;
            result = tb_layout_init(&layout, TB_FP_FROM_INT(48),
                                    TB_FP_FROM_INT(32), TB_FP_FROM_INT(28),
                                    widths, band_write, &target);
            if (result == 0) {
                for (i = 0; i < sizeof(text) - 1U; ++i) {
                    result = tb_layout_feed(&layout, text + i, 1);
                    if (result != 0) {
                        break;
                    }
                }
            }
            if (result == 0) {
                result = tb_layout_finish(&layout);
            }
            if (result != 0 || target.error != TB_RENDER_OK) {
                printf("band %d render failed: layout=%d render=%d\n",
                       band, result, target.error);
                return 3;
            }
            if (tb_render_layout_band(&layout, actual, WIDTH,
                                      0, BAND_HEIGHT) != TB_RENDER_ESTATE ||
                tb_render_layout_band(&layout, actual, WIDTH,
                                      -1, BAND_HEIGHT) != TB_RENDER_EINVAL) {
                return 4;
            }
        }
        for (i = 0; i < WIDTH * HEIGHT; ++i) {
            size_t first = (size_t)band * WIDTH * BAND_HEIGHT;
            size_t end = first + WIDTH * BAND_HEIGHT;
            uint32_t expected = (i >= first && i < end)
                                ? reference[i] : BACKGROUND;
            if (actual[i] != expected) {
                printf("band=%d pixel=%llu got=%08X expected=%08X\n",
                       band, (unsigned long long)i, actual[i], expected);
                return 5;
            }
        }
    }

    puts("render band: offsets, long fragments, clipping and guards passed");
    return 0;
}
