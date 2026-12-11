#ifndef TB_MEDIA_PLAYER_H
#define TB_MEDIA_PLAYER_H
#include <windows.h>

#define TB_PLAYER_OPEN_FILE 0x7B01u
#define TB_PLAYER_NO_AUDIO 0x7B02u

/* UI-thread entry points, one owned player per browser. */
void tb_player_choose(HWND browser);
int tb_player_open(HWND browser, const char *path);
#ifdef TB_NETWORK_VIDEO
/* Caller has exclusive browser network ownership; returned when popup closes. */
int tb_player_open_url(HWND browser, const char *url, void (*give_network_back)(void));
#ifdef TB_AUTO_DEBUG
HWND tb_player_debug_window(HWND browser);
int tb_player_debug_draw(HWND popup, HDC target, const RECT *client);
int tb_player_debug_wait(HWND browser, const char *name);
int tb_player_debug_control(HWND browser, const char *name);
#endif
#endif
/* If a player is live, defer WM_CLOSE until its worker owns no device buffers. */
int tb_player_defer_browser_close(HWND browser);
#endif
