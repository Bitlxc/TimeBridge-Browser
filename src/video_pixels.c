#include "video_pixels.h"

/* Q14 Y gain, V-to-R, U-to-G, V-to-G, U-to-B, black level. */
static const int coefficients[4][6] = {
    {19077,26149,-6419,-13320,33050,16},
    {16384,22970,-5638,-11700,29032,0},
    {19077,29372,-3494, -8731,34610,16},
    {16384,25802,-3069, -7670,30402,0}
};

int tb_video_plan(TbVideoPlan *p, unsigned sw, unsigned sh, unsigned left,
                  unsigned top, unsigned cw, unsigned ch, unsigned dw,
                  unsigned dh, TbVideoColor color)
{
    unsigned i;
    if (!p) return 0;
    p->width = p->height = 0;
    if (!sw || sw > TB_VIDEO_WIDTH_MAX || !sh || sh > TB_VIDEO_HEIGHT_MAX ||
        left > sw || top > sh || !cw || cw > sw - left || !ch || ch > sh - top ||
        !dw || dw > TB_VIDEO_WIDTH_MAX || !dh || dh > TB_VIDEO_HEIGHT_MAX ||
        (unsigned)color >= 4u) return 0;
    for (i = 0; i < dw; ++i) p->x[i] = (uint16_t)(left + ((2u*i+1u)*cw)/(2u*dw));
    for (i = 0; i < dh; ++i) p->y[i] = (uint16_t)(top + ((2u*i+1u)*ch)/(2u*dh));
    p->source_width = (uint16_t)sw; p->source_height = (uint16_t)sh;
    p->width = (uint16_t)dw; p->height = (uint16_t)dh; p->color = color;
    return 1;
}

static int span_ok(uint32_t width, uint32_t rows, uint32_t pitch, uint32_t size)
{
    return width && rows && pitch >= width && size >= width &&
           rows - 1u <= (size - width) / pitch;
}

static unsigned q14_channel(int fixed)
{
    if (fixed <= 0) return 0;
    if (fixed >= 255 * 16384) return 255;
    return (unsigned)fixed >> 14;
}

int tb_video_bgra(const TbVideoPlan *p, const TbVideoPlane src[3],
                  uint32_t *dst, uint32_t pitch, uint32_t bytes)
{
    const int *m;
    unsigned cw, ch, row, x;
    if (!p || !src || !dst || ((uintptr_t)dst & 3u) || (pitch & 3u) ||
        p->width > TB_VIDEO_WIDTH_MAX || p->height > TB_VIDEO_HEIGHT_MAX ||
        p->source_width > TB_VIDEO_WIDTH_MAX || p->source_height > TB_VIDEO_HEIGHT_MAX ||
        (unsigned)p->color >= 4u || !span_ok(p->width * 4u, p->height, pitch, bytes)) return 0;
    cw = (p->source_width + 1u) >> 1; ch = (p->source_height + 1u) >> 1;
    if (!src[0].data || !src[1].data || !src[2].data ||
        !span_ok(p->source_width, p->source_height, src[0].pitch, src[0].bytes) ||
        !span_ok(cw, ch, src[1].pitch, src[1].bytes) ||
        !span_ok(cw, ch, src[2].pitch, src[2].bytes)) return 0;
    m = coefficients[p->color];
    for (row = 0; row < p->height; ++row) {
        unsigned sy = p->y[row];
        const uint8_t *y = src[0].data + sy * src[0].pitch;
        const uint8_t *u = src[1].data + (sy >> 1) * src[1].pitch;
        const uint8_t *v = src[2].data + (sy >> 1) * src[2].pitch;
        uint32_t *out = dst + row * (pitch >> 2);
        unsigned prev_cx = TB_VIDEO_WIDTH_MAX;
        int r = 0, g = 0, b = 0;
        for (x = 0; x < p->width; ++x) {
            unsigned sx = p->x[x], cx = sx >> 1;
            int luma = ((int)y[sx] - m[5]) * m[0] + 8192;
            if (cx != prev_cx) {
                int cb = (int)u[cx] - 128, cr = (int)v[cx] - 128;
                r = cr * m[1]; g = cb * m[2] + cr * m[3]; b = cb * m[4];
                prev_cx = cx;
            }
            out[x] = UINT32_C(0xff000000) | (q14_channel(luma + r) << 16) |
                     (q14_channel(luma + g) << 8) | q14_channel(luma + b);
        }
    }
    return 1;
}
