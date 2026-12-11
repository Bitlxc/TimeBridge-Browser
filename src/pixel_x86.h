#ifndef TB_PIXEL_X86_H
#define TB_PIXEL_X86_H

#include <stddef.h>
#include <stdint.h>

/* Pointers address uint32_t pixels. Ranges may overlap. */
void tb_x86_move_words(uint32_t *dst, const uint32_t *src, size_t count);

#ifdef TB_USE_MMX
/* Probe on the UI thread before any rendering or worker creation. */
void tb_mmx_init(void);
extern int tb_mmx_available;
/* Caller must have verified CPU support. */
void tb_mmx_blend_scanline(uint32_t *dst, const uint8_t *alpha, int width, uint32_t color);
#endif

#endif
