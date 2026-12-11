#include "reading_font.h"
#include "../src/render_layout.h"
#include "../src/glyph_swar.h"

#include <stddef.h>
#include "reading_font_data.inc"

static unsigned glyph_index(unsigned char c)
{
    if (c < 32 || c > 126) {
        c = '?';
    }
    return (unsigned)c - 32U;
}

int tb_reading_advance(unsigned char c)
{
    return tb_advances[glyph_index(c)];
}

uint8_t *get_glyph_bitmap(char c, int *out_w, int *out_h)
{
    unsigned index = glyph_index((unsigned char)c);
    *out_w = tb_advances[index];
    *out_h = TB_READING_GLYPH_H;
    /* Legacy interface returns mutable pointers; renderers only read them. */
    return index != 0 ? (uint8_t *)(tb_body_alpha + tb_offsets[index]) : NULL;
}

void tb_reading_draw_title(uint32_t *dest, int stride, uint32_t color)
{
    int y;
    for (y = 0; y < TB_READING_TITLE_H; ++y) {
        tb_blend_scanline(dest + y * stride,
                              tb_title_alpha + y * TB_READING_TITLE_W,
                              TB_READING_TITLE_W, color);
    }
}

void tb_reading_draw_label(uint32_t *dest, int stride, uint32_t color)
{
    int y;
    for (y = 0; y < TB_READING_LABEL_H; ++y) {
        tb_blend_scanline(dest + y * stride,
                              tb_label_alpha + y * TB_READING_LABEL_W,
                              TB_READING_LABEL_W, color);
    }
}
