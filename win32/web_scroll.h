#ifndef TB_WEB_SCROLL_H
#define TB_WEB_SCROLL_H
#include <windows.h>
#include "../src/image.h"
#include "article.h"
#define TB_GRID_WRAPPED 0x8000u
typedef struct { unsigned short at,width,header,end,divider,shade,tracks,cover,edges; } TbGridRow;
typedef struct { unsigned short x[TB_TABLE_COLS+1], used; } TbGridTracks;
void tb_scroll_grid(const TbGridRow *rows,unsigned count,const TbGridTracks *tracks);
void tb_scroll_runs(const TbTextRun *runs,unsigned count,const uint32_t *colors,unsigned nc,unsigned disclosures);
void tb_scroll_column(HWND edit,const RECT *rect);
void tb_scroll_widen(HWND edit);
void tb_scroll_place_image(void);
unsigned tb_scroll_add_image(const TbImageView *image,unsigned index,unsigned invisible);
void tb_scroll_bind_image(unsigned ordinal,unsigned link);
unsigned tb_scroll_image(const TbThumb *image,unsigned index);
void tb_scroll_attach(HWND edit, HWND owner);
void tb_scroll_detach(void);
void tb_scroll_sync(void);
void tb_scroll_extend(void);
void tb_scroll_menu(int open);
int tb_scroll_key(WPARAM key);
unsigned tb_scroll_disclosure_focus(void);
int tb_scroll_disclosure_row(unsigned action);
void tb_scroll_focus_disclosure(unsigned action);
void tb_scroll_step(int lines);
int tb_scroll_at_end(void);
#endif
