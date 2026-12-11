#include "glyph_swar.h"

#ifdef TB_USE_MMX
#include <cpuid.h>

int tb_mmx_available;

void tb_mmx_init(void)
{
    unsigned eax, ebx, ecx, edx;
    tb_mmx_available = __get_cpuid(1, &eax, &ebx, &ecx, &edx) && (edx & bit_MMX) != 0;
}
#endif

/* Public multi-row entry point. The compositor uses tb_blend_scanline_swar
 * directly so its Y-major loop does not pay a call for every glyph row. */
void blend_glyph_swar(uint32_t *dest,
                      const uint8_t *src_alpha,
                      int width,
                      int height,
                      uint32_t color)
{
    int y;
    if (dest == 0 || src_alpha == 0 || width <= 0 || height <= 0) {
        return;
    }
    for (y = 0; y < height; ++y) {
        tb_blend_scanline_swar(dest, src_alpha, width, color);
        dest += width;
        src_alpha += width;
    }
}
