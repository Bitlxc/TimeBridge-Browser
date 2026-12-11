#ifndef TB_DEMO_FONT8X8_H
#define TB_DEMO_FONT8X8_H

#include <stdint.h>

/* Integer bilinear filtering turns the 8x8 source into 12x24 gray alpha. */
#define DEMO_FONT_WIDTH  12
#define DEMO_FONT_HEIGHT 24
#define DEMO_FONT_ADVANCE 14

void demo_font_init(void);
uint8_t *get_glyph_bitmap(char c, int *out_w, int *out_h);

#endif
