#ifndef TB_SCROLL_VIEW_H
#define TB_SCROLL_VIEW_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Scroll a tightly packed, top-down viewport without laying out text again.
 * document is a taller pixel cache with the same width. old_offset and
 * new_offset are document rows, and both complete viewport ranges must be
 * valid. Only the uncovered band is copied from the document cache.
 */
void tb_scroll_view(uint32_t *view,
                    int width,
                    int height,
                    const uint32_t *document,
                    int old_offset,
                    int new_offset);

#ifdef __cplusplus
}
#endif

#endif
