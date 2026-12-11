#ifndef TB_GLYPH_SWAR_H
#define TB_GLYPH_SWAR_H

#include <stdint.h>

/* Portable 32-bit SWAR: numeric pixels are 0xAARRGGBB, destination X/A is
 * preserved, RGB is rounded to nearest. No SSE/SSE2/MMX or integer division. */
#define TB_RB_MASK UINT32_C(0x00FF00FF)
#define TB_AG_MASK UINT32_C(0xFF00FF00)
#define TB_ROUND   UINT32_C(0x00800080)

#ifndef TB_INLINE
#if defined(_MSC_VER)
#define TB_INLINE __inline
#elif defined(__GNUC__)
#define TB_INLINE __inline__
#elif defined(__STDC_VERSION__) && (__STDC_VERSION__ >= 199901L)
#define TB_INLINE inline
#else
#define TB_INLINE
#endif
#endif

static TB_INLINE uint32_t tb_div255_round(uint32_t x)
{
    x += TB_ROUND;
    return ((x + ((x >> 8) & TB_RB_MASK)) >> 8) & TB_RB_MASK;
}

static TB_INLINE uint32_t tb_blend_one_swar(uint32_t dest,
                                            uint32_t alpha,
                                            uint32_t color)
{
    uint32_t inverse;
    uint32_t rb;
    uint32_t ag;
    if (alpha == 0U) {
        return dest;
    }
    if (alpha == 255U) {
        return (dest & UINT32_C(0xFF000000)) |
               (color & UINT32_C(0x00FFFFFF));
    }
    inverse = 255U - alpha;
    /* Scalar alpha is essential: packed different alphas would cross-multiply
     * the two 16-bit lanes. Each color pair has a private 16-bit product. */
    rb = tb_div255_round((color & TB_RB_MASK) * alpha +
                         (dest & TB_RB_MASK) * inverse);
    ag = tb_div255_round(((color & TB_AG_MASK) >> 8) * alpha +
                         ((dest & TB_AG_MASK) >> 8) * inverse) << 8;
    return rb | (ag & UINT32_C(0x0000FF00)) |
           (dest & UINT32_C(0xFF000000));
}

static TB_INLINE void tb_blend_pair_swar(uint32_t *dest,
                                         const uint8_t *alpha,
                                         uint32_t color)
{
    uint32_t a0 = alpha[0];
    uint32_t a1 = alpha[1];
    if ((a0 | a1) == 0U) {
        return;
    }
    dest[0] = tb_blend_one_swar(dest[0], a0, color);
    dest[1] = tb_blend_one_swar(dest[1], a1, color);
}

/* Inline hot row used by the layout compositor: one external-function call
 * per glyph row would cost more than the loop control on a Pentium III. */
static TB_INLINE void tb_blend_scanline_swar(uint32_t *dest,
                                             const uint8_t *src_alpha,
                                             int width,
                                             uint32_t color)
{
    int remaining = width;
    while (remaining >= 4) {
        tb_blend_pair_swar(dest, src_alpha, color);
        tb_blend_pair_swar(dest + 2, src_alpha + 2, color);
        dest += 4;
        src_alpha += 4;
        remaining -= 4;
    }
    if (remaining >= 2) {
        tb_blend_pair_swar(dest, src_alpha, color);
        dest += 2;
        src_alpha += 2;
        remaining -= 2;
    }
    if (remaining != 0) {
        *dest = tb_blend_one_swar(*dest, *src_alpha, color);
    }
}

/* The experimental backend keeps short and clipped spans on the C path. */
#ifdef TB_USE_MMX
#include "pixel_x86.h"
#endif

static TB_INLINE void tb_blend_scanline(uint32_t *dest, const uint8_t *src_alpha,
                                       int width, uint32_t color)
{
#ifdef TB_USE_MMX
    if (width >= 8 && tb_mmx_available) {
        tb_mmx_blend_scanline(dest, src_alpha, width, color);
        return;
    }
#endif
    tb_blend_scanline_swar(dest, src_alpha, width, color);
}

void blend_glyph_swar(uint32_t *dest, const uint8_t *src_alpha,
                      int width, int height, uint32_t color);

#endif
