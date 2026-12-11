#ifndef TB_DEMO_BMP_WRITER_H
#define TB_DEMO_BMP_WRITER_H

#include <stdint.h>

/* Save 0xAARRGGBB pixels as an uncompressed, bottom-up 24-bit BMP. */
int save_bmp_24(const uint32_t *canvas,
                int width,
                int height,
                const char *filename);

#endif
