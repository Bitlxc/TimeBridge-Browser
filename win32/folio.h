#ifndef TB_FOLIO_H
#define TB_FOLIO_H
#include "browser_state.h"
#include <stdint.h>
#include <windows.h>

typedef struct { uint16_t x, y, w, h, row, role; } FolioSprite;
typedef struct { uint16_t x, y, role; const char *text; } FolioWord;
typedef struct {
    int height, left, right, sprite_count, word_count;
    const FolioSprite *sprites;
    const FolioWord *words;
    const uint32_t *rows;
    const uint8_t *raster;
} TbFolioScene;
void tb_folio_select(const TbFolioScene *scene);

/* The generated resource is read-only. The existing viewport DIB owns pixels. */
void tb_folio_init(uint32_t background, uint32_t ink, uint32_t muted, uint32_t accent);
int tb_folio_limit(void);
int tb_folio_link(int x, int document_y, TbPage *target);
/* old_y < 0 forces a full reconstruction. Returns the number of rows decoded. */
void tb_folio_patch(uint32_t *view,int origin,const FolioSprite *bounds,HWND window);
int tb_folio_draw(uint32_t *view, int old_y, int new_y);
void tb_folio_columns(int *left, int *right);
#endif
