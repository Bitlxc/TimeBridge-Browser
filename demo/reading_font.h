#ifndef TB_READING_FONT_H
#define TB_READING_FONT_H

#include <stdint.h>
#include "reading_font_data.h"

int tb_reading_advance(unsigned char c);
void tb_reading_draw_title(uint32_t *dest, int stride, uint32_t color);
void tb_reading_draw_label(uint32_t *dest, int stride, uint32_t color);

#endif
