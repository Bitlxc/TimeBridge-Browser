#ifndef TB_GEOMETRIC_UI_H
#define TB_GEOMETRIC_UI_H

#include <stdint.h>
#include <windows.h>
#include "browser_state.h"
#include "web_view.h"

#define TB_UI_WIDTH TB_VIEWPORT_WIDTH
#define TB_UI_HEIGHT 768
#define TB_UI_TOP_HEIGHT 48
#define TB_UI_TAB_HEIGHT 40
#define TB_UI_BODY_Y (TB_UI_TOP_HEIGHT + TB_UI_TAB_HEIGHT)
#define TB_UI_STATUS_HEIGHT 32
#define TB_UI_READING_X 208
#define TB_UI_READING_W 608
#define TB_UI_PAGE_X 32
#define TB_UI_PAGE_W (TB_UI_WIDTH-2*TB_UI_PAGE_X)
#define TB_UI_ARTICLE_BASELINE 178
#define TB_UI_ARTICLE_FOOT 28
#define TB_UI_STATUS_Y (TB_UI_HEIGHT - TB_UI_STATUS_HEIGHT)

#define TB_THEME_ELEGANT_GRAY 1
#define TB_THEME_PINK_GREEN 2
#ifndef TB_UI_THEME
#define TB_UI_THEME TB_THEME_ELEGANT_GRAY
#endif

#define TB_UI_ADDRESS_X 312
#define TB_UI_ADDRESS_W 634
#define TB_UI_EDIT_X 343
#define TB_UI_EDIT_Y 15
#define TB_UI_EDIT_W 595
#define TB_UI_EDIT_H 20

#define TB_UI_MENU_BUTTON_X 962
#define TB_UI_MENU_BUTTON_RIGHT 1008
#define TB_UI_MENU_BUTTON_Y 8
#define TB_UI_MENU_BUTTON_BOTTOM 40
#define TB_UI_MENU_X (TB_UI_MENU_BUTTON_RIGHT - TB_UI_MENU_W)
#define TB_UI_MENU_Y (TB_UI_MENU_BUTTON_BOTTOM + 2)
#define TB_UI_MENU_W 224
#define TB_UI_MENU_H 176

typedef enum {
    TB_MENU_NONE = -1, TB_MENU_NEW, TB_MENU_CLOSE, TB_MENU_READING,
    TB_MENU_HELP, TB_MENU_EXIT, TB_MENU_COUNT
} TbMenuItem;

int tb_ui_menu_enabled(TbMenuItem item, int tab_count);
TbMenuItem tb_ui_menu_hit(int x, int y);
void tb_ui_draw_menu(HDC dc, uint32_t *pixels, int tab_count,
                     TbMenuItem hot, TbMenuItem pressed,
                     HDC view_dc, uint32_t *view_pixels);

enum {
    TB_HIT_NONE, TB_HIT_BACK, TB_HIT_FORWARD, TB_HIT_REFRESH,
    TB_HIT_ADDRESS, TB_HIT_MENU, TB_HIT_NEW, TB_HIT_FOLIO_READING, TB_HIT_FOLIO_HELP,
    TB_HIT_TAB = 16, TB_HIT_CLOSE = TB_HIT_TAB + TB_MAX_TABS
};

/* Keep the update region in sync with the track and first status row. */
#define TB_UI_SPLASH_X 380
#define TB_UI_SPLASH_WIDTH 264
#define TB_UI_SPLASH_UPDATE_TOP 375
#define TB_UI_SPLASH_UPDATE_BOTTOM 495

void tb_ui_draw_splash(HDC dc, uint32_t *pixels);
void tb_ui_update_splash(HDC dc, uint32_t *pixels, uint32_t permille, uint32_t eta_ms);

int tb_ui_hit(const TbBrowser *browser, int x, int y);
uint32_t tb_ui_background(void);
HFONT tb_ui_font(void);
HFONT tb_ui_reader_font(void);
HFONT tb_ui_reader_font_size(unsigned size);
uint32_t tb_ui_ink(void);
uint32_t tb_ui_code_bg(void);
uint32_t tb_ui_grid_line(void);
void tb_ui_draw_scroll(HDC dc, int width, int height, int top, int size, int pressed);
void tb_ui_selection_colors(HDC dc);
COLORREF tb_ui_edit_colors(HDC dc);
int tb_ui_init(HDC dc, uint32_t *pixels);
void tb_ui_shutdown(void);
void tb_ui_draw_chrome(HDC dc, uint32_t *pixels, const TbBrowser *browser,
                       int hot, int pressed, int editing, int menu_open);
const char *tb_ui_localized(const char *english, const char *simplified);
void tb_ui_draw_reading_intro(HDC dc, uint32_t *pixels, int scroll);
void tb_ui_draw_loading(HDC dc, uint32_t *pixels, const TbLoadProgress *progress);
void tb_ui_draw_local(HDC dc, uint32_t *pixels, TbPage page);
#define TB_UI_RAM_X 624
#define TB_UI_RAM_RIGHT 760
#define TB_UI_LAYOUT_X 772
#define TB_UI_LAYOUT_RIGHT 1008
void tb_ui_draw_layout_status(HDC dc,uint32_t *pixels,int percent,uint32_t eta);
void tb_ui_draw_ram(HDC dc, uint32_t *pixels, int load);
void tb_ui_draw_status(HDC dc, uint32_t *pixels, unsigned int percent,
                       int ready, int failed, TbPage page, const char *notice);

#ifdef TB_WIN32_SMOKE_TEST
int tb_ui_test_font(HDC dc, uint32_t *pixels);
#endif

#endif
