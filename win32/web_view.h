#ifndef TB_WEB_VIEW_H
#define TB_WEB_VIEW_H
#include <windows.h>
#include <stdint.h>
#define TB_WEB_TIMER 3
/* Actual URL/section bindings are 1..64; local disclosure actions follow. */
#define TB_WEB_DISCLOSURE_ACTION 64u
#define TB_WS_NOTIFY (WM_APP+9)
void tb_web_ws_notify(HWND window,WPARAM generation,LPARAM finished);
enum { TB_LOAD_FETCH, TB_LOAD_LAYOUT, TB_LOAD_BYTES, TB_LOAD_ASSETS };
typedef struct { unsigned phase, ready, total, motion, bar_only; uint32_t eta; } TbLoadProgress;
int tb_web_progress(TbLoadProgress *out);
/* Returns zero if no status belongs in the footer. */
int tb_web_layout_status(unsigned *percent,uint32_t *eta);
const char *tb_web_download_status(void);
int tb_web_loading(void);
int tb_web_take_patch(void);
int tb_web_live_state(void);
int tb_web_packaged(void);
void tb_web_leave(void);
void tb_web_show(HWND window,const char *url,int scroll,unsigned document_id,int reuse_source,
                 unsigned range_at,unsigned range_stamp,int same_origin_search);
int tb_web_next_range(unsigned *at,unsigned *stamp);
int tb_web_take_range_reset(void);
#define TB_WEB_CONTINUE (WM_APP+11)
const char *tb_web_tick(HWND window);
#ifdef TB_NETWORK_VIDEO
int tb_web_claim_network(void);
void tb_web_return_network(void);
#endif
enum { TB_WEB_FOLLOW=1, TB_WEB_SECTION, TB_WEB_PLAY_VIDEO, TB_WEB_LATE_SECTION, TB_WEB_SEARCH };
int tb_web_selected(HWND control,unsigned pressed,char *url);
void tb_web_menu(int open);
int tb_web_scroll(void);
void tb_web_picture_scrolled(int top);
void tb_web_finish_layout(void);
#ifdef TB_AUTO_DEBUG
int tb_web_debug_complete(void);
int tb_web_debug_height(int pixels);
#include "auto_debug.h"
int tb_web_debug_text(const char *utf8,TbDebugAction action);
#endif
#endif
