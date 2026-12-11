#ifndef TB_AUTO_DEBUG_H
#define TB_AUTO_DEBUG_H
#include <windows.h>
#define TB_DEBUG_TIMER 19

typedef enum {
    TB_DEBUG_OPEN, TB_DEBUG_BACK, TB_DEBUG_SCROLL, TB_DEBUG_JUMP,
    TB_DEBUG_FIRST, TB_DEBUG_COMPLETE, TB_DEBUG_PAINT, TB_DEBUG_ASSERT,
    TB_DEBUG_UNLAID, TB_DEBUG_VISIBLE, TB_DEBUG_MARK_VIEW, TB_DEBUG_ASSERT_VIEW,
    TB_DEBUG_CLICK_PENDING, TB_DEBUG_ABSENT, TB_DEBUG_LAYOUT_PERCENT, TB_DEBUG_WAIT_TEXT, TB_DEBUG_CLICK_TEXT,
    TB_DEBUG_CLICK_READER, TB_DEBUG_DRAG_READER, TB_DEBUG_SELECTED, TB_DEBUG_READER_KEY, TB_DEBUG_WAIT_ABSENT, TB_DEBUG_READER_HEIGHT, TB_DEBUG_WAIT_VIDEO, TB_DEBUG_VIDEO, TB_DEBUG_READER_INPUT,
    TB_DEBUG_SEARCH_CHOICE, TB_DEBUG_SEARCH_ENTER, TB_DEBUG_SEARCH_CLICK,
    TB_DEBUG_QUERY_ACCEPT, TB_DEBUG_QUERY_CANCEL, TB_DEBUG_WAIT_ERROR
} TbDebugAction;
/* Action results: -1 failed, 0 pending, 1 ready. */
typedef int (*TbDebugDrive)(HWND window,TbDebugAction action,const char *arg,int amount);
typedef int (*TbDebugDraw)(HWND window,HDC target,const RECT *client);
int tb_debug_points(const char *text,int *out,unsigned count);
void tb_debug_start(HWND window,TbDebugDraw draw);
void tb_debug_tick(HWND window,TbDebugDrive drive);
int tb_debug_stop(HWND window);
int tb_debug_enabled(void);
void tb_debug_event(const char *text);
void tb_debug_log(const char *label,const char *format,...);
int tb_debug_shot(const char *label);
#define TB_DEBUG_LOG(label,...) do {if(tb_debug_enabled())tb_debug_log(label,__VA_ARGS__);} while(0)
#define TB_DEBUG_SHOT(label) do {if(tb_debug_enabled())tb_debug_shot(label);} while(0)
#endif
