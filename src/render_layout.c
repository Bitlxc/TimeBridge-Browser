#include "render_layout.h"

#include <limits.h>
#include <stddef.h>
#include <stdint.h>

/* Test builds can substitute a probe; production inlines the SWAR scanline. */
#ifndef TB_RENDER_BLEND
#include "glyph_swar.h"
static TB_INLINE void tb_render_blend_swar(uint32_t *dest,
                                           const uint8_t *src_alpha,
                                           int width, int height,
                                           uint32_t color)
{
    if (height == 1) {
        tb_blend_scanline(dest, src_alpha, width, color);
    } else {
        blend_glyph_swar(dest, src_alpha, width, height, color);
    }
}
#define TB_RENDER_BLEND tb_render_blend_swar
#else
void TB_RENDER_BLEND(uint32_t *dest,
                     const uint8_t *src_alpha,
                     int width,
                     int height,
                     uint32_t color);
#endif

typedef struct TbRenderGlyphRef {
    const uint8_t *pixels;
    int width;
    int height;
} TbRenderGlyphRef;

static TbFixed tb_render_add_sat(TbFixed a, TbFixed b)
{
    if (a > INT32_MAX - b) {
        return INT32_MAX;
    }
    return a + b;
}

int tb_render_layout(TbLayoutCtx *ctx, uint32_t *canvas, int stride)
{
    return tb_render_layout_band(ctx, canvas, stride, 0, INT_MAX);
}

int tb_render_layout_band(TbLayoutCtx *ctx, uint32_t *canvas, int stride,
                          int document_y, int height)
{
    return tb_render_layout_band_at(ctx, canvas, stride, 0, document_y, height);
}

int tb_render_layout_band_at(TbLayoutCtx *ctx, uint32_t *canvas, int stride,
                             int origin_x, int document_y, int height)
{
    const TbLineEvent *event;
    size_t offset = 0;
    int baseline;

    if (ctx == NULL || canvas == NULL || stride <= 0 ||
        origin_x < 0 || origin_x >= stride || document_y < 0 || height <= 0) {
        return TB_RENDER_EINVAL;
    }
    event = ctx->active_event;
    if (event == NULL) {
        return TB_RENDER_ESTATE;
    }
    if ((event->length != 0 && event->data == NULL) ||
        event->baseline_y < 0 || ctx->glyph_width == NULL) {
        return TB_RENDER_EINVAL;
    }

    if ((event->flags & TB_LINE_BEGIN) != 0) {
        ctx->render_pen_x = 0;
    }
    baseline = TB_FP_TO_INT(event->baseline_y) - document_y;

    /* Check the lowest row after clipping, before forming any pixel pointer. */
    if (baseline > 0) {
        int lowest = baseline - 1;
        if (lowest >= height) {
            lowest = height - 1;
        }
        if ((size_t)lowest >
            (SIZE_MAX - (size_t)(stride - 1)) / (size_t)stride) {
            return TB_RENDER_EOVERFLOW;
        }
    }

    while (offset < event->length) {
        /*
         * 1024 entries are 12 KiB on 32-bit x86. They avoid repeated font
         * lookups and let the Y-major loop cover a whole ordinary line.
         */
        TbRenderGlyphRef glyphs[TB_LAYOUT_LINE_CAP];
        size_t count = event->length - offset;
        size_t i;
        int max_height = 0;
        int scanline;
        TbFixed batch_start = ctx->render_pen_x;
        TbFixed batch_end = batch_start;

        if (count > TB_LAYOUT_LINE_CAP) {
            count = TB_LAYOUT_LINE_CAP;
        }

        /* Cache font results and compute this batch's final fixed-point pen. */
        for (i = 0; i < count; ++i) {
            unsigned char c = (unsigned char)event->data[offset + i];
            TbFixed advance = ctx->glyph_width[c];

            glyphs[i].pixels = NULL;
            glyphs[i].width = 0;
            glyphs[i].height = 0;
            batch_end = tb_render_add_sat(batch_end, advance);

            if (c != (unsigned char)' ') {
                int width = 0;
                int height = 0;
                uint8_t *pixels = get_glyph_bitmap((char)c, &width, &height);

                if (pixels != NULL) {
                    if (width <= 0 || height <= 0) {
                        return TB_RENDER_EGLYPH;
                    }
                    if ((size_t)width > SIZE_MAX / (size_t)height) {
                        return TB_RENDER_EOVERFLOW;
                    }
                    glyphs[i].pixels = pixels;
                    glyphs[i].width = width;
                    glyphs[i].height = height;
                    if (height > max_height) {
                        max_height = height;
                    }
                }
            }
        }

        /*
         * Clip whole scanlines before entering the X loop. baseline <= 0 means
         * the exclusive glyph bottom is above this band. When baseline > 0,
         * baseline - max_height cannot underflow int on the supported range.
         */
        if (baseline > 0 && max_height > 0) {
            int band_top = baseline - max_height;
            int first_scanline = 0;
            int end_scanline = max_height;

            if (band_top < 0) {
                first_scanline = -band_top;
            }
            if (baseline > height) {
                end_scanline = height - band_top;
            }

            /*
             * Y is outer and X is inner: canvas rows are walked left-to-right.
             * The clipped range is loop-invariant, not rechecked per glyph.
             */
            for (scanline = first_scanline;
                 scanline < end_scanline; ++scanline) {
                TbFixed scan_x = batch_start;
                int canvas_y = band_top + scanline;

                for (i = 0; i < count; ++i) {
                    unsigned char c = (unsigned char)event->data[offset + i];
                    int x = TB_FP_TO_INT(scan_x);
                    const TbRenderGlyphRef *glyph = &glyphs[i];

                    if (x >= stride - origin_x) {
                        break;
                    }
                    x += origin_x;

                    if (glyph->pixels != NULL) {
                        int glyph_y = canvas_y - (baseline - glyph->height);

                        if (glyph_y >= 0 && glyph_y < glyph->height) {
                            int visible_width = glyph->width;
                            uint32_t *dest;
                            const uint8_t *src;

                            if (visible_width > stride - x) {
                                visible_width = stride - x;
                            }
                            dest = canvas + (size_t)canvas_y * (size_t)stride +
                                   (size_t)x;
                            src = glyph->pixels +
                                  (size_t)glyph_y * (size_t)glyph->width;
                            TB_RENDER_BLEND(dest, src, visible_width, 1,
                                            TB_RENDER_TEXT_COLOR);
                        }
                    }
                    scan_x = tb_render_add_sat(scan_x, ctx->glyph_width[c]);
                }
            }
        }

        ctx->render_pen_x = batch_end;
        offset += count;
    }

    return TB_RENDER_OK;
}

void tb_render_target_write(void *user, const TbLineEvent *event)
{
    TbRenderTarget *target = (TbRenderTarget *)user;

    (void)event; /* tb_render_layout consumes layout->active_event. */
    if (target == NULL || target->error != TB_RENDER_OK) {
        return;
    }
    if (target->layout == NULL) {
        target->error = TB_RENDER_EINVAL;
        return;
    }
    target->error = tb_render_layout(target->layout,
                                     target->canvas, target->stride);
}
