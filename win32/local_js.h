#ifndef TB_LOCAL_JS_H
#define TB_LOCAL_JS_H
#include <windows.h>
/* Source ranges are collected before the ordinary reader strips markup. */
int tb_js_prepare(char *html);
void tb_js_measure_edit(HWND edit);
int tb_js_boundary(unsigned input, unsigned output, int opening);
int tb_js_map(const char *plain, unsigned bytes, unsigned charset, unsigned display_bytes);
#include "websocket.h"
int tb_js_start(HWND edit,const char *page,TbUrl *endpoint,char *origin);
/* Returns 0 on failure, 1 for normal delivery, 2 if the timer queue changed. */
int tb_js_ws_event(int type,const TbWsBatch *batch);
DWORD tb_js_tick(HWND edit);
DWORD tb_js_delay(HWND edit);
void tb_js_close(void);
#endif
