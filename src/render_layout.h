#ifndef TB_RENDER_LAYOUT_H
#define TB_RENDER_LAYOUT_H

#include "layout.h"

#ifdef __cplusplus
extern "C" {
#endif

#ifndef TB_RENDER_TEXT_COLOR
#define TB_RENDER_TEXT_COLOR UINT32_C(0xFF202020)
#endif

enum TbRenderError {
    TB_RENDER_OK = 0,
    TB_RENDER_EINVAL = -1,
    TB_RENDER_ESTATE = -2,
    TB_RENDER_EGLYPH = -3,
    TB_RENDER_EOVERFLOW = -4
};

/*
 * Supplied by the font module. The returned bitmap is a tightly packed,
 * row-major 8-bit alpha array of (*out_w) * (*out_h) bytes. It must remain
 * valid and unchanged for the duration of the layout callback. Returning NULL
 * means an invisible glyph; the layout advance is still applied.
 */
uint8_t *get_glyph_bitmap(char c, int *out_w, int *out_h);

/*
 * Render the line fragment currently being emitted by layout.
 *
 * Call this from the TbLineWrite callback, after passing the same layout
 * pointer to tb_layout_init(). No document/line array is retained. The 16.16
 * pen and baseline are truncated to integer pixels. baseline_y is the bottom
 * (exclusive) of a glyph; varying glyph heights therefore share a baseline.
 *
 * stride is measured in uint32_t pixels, not bytes, and is also the writable
 * right edge. The caller must provide enough rows for baseline_y; there is no
 * canvas-height argument. Top and right clipping are handled here.
 *
 * Drawing is Y-major within each fixed-size fragment: for each scanline,
 * glyphs are visited left-to-right and blend_glyph_swar() receives height == 1.
 */
int tb_render_layout(TbLayoutCtx *ctx, uint32_t *canvas, int stride);

/*
 * Band form used by prefetching. document_y is the global row represented by
 * canvas[0], and height is the writable band height. Global line coordinates
 * are translated once; rows outside the band are clipped before blending.
 * Rendering the same stream into adjacent bands is pixel-identical to one
 * full-canvas render. The callback/pen rules are the same as above.
 */
int tb_render_layout_band(TbLayoutCtx *ctx, uint32_t *canvas, int stride,
                          int document_y, int height);

/* Explicit left margin inside each destination row. */
int tb_render_layout_band_at(TbLayoutCtx *ctx, uint32_t *canvas, int stride,
                             int origin_x, int document_y, int height);

/* Optional adapter: use tb_render_target_write as TbLineWrite. */
typedef struct TbRenderTarget {
    TbLayoutCtx *layout;
    uint32_t *canvas;
    int stride;
    int error; /* Sticky renderer error; layout parsing itself can continue. */
} TbRenderTarget;

void tb_render_target_write(void *user, const TbLineEvent *event);

#ifdef __cplusplus
}
#endif

#endif
