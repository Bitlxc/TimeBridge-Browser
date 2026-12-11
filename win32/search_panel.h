#ifndef TB_SEARCH_PANEL_H
#define TB_SEARCH_PANEL_H
#include "search_home.h"
#include "../src/image.h"
#include <windows.h>
HWND tb_home_panel(HWND parent,const TbHome *model,const TbThumb *logo);
enum { TB_HOME_LINK=1, TB_HOME_SUBMIT };
int tb_home_target(HWND control,char out[TB_ADDRESS_LIMIT+1]);
int tb_reader_query(HWND owner,const char *initial,char utf8[TB_ADDRESS_LIMIT+1]);
#ifdef TB_AUTO_DEBUG
int tb_home_debug_choice(unsigned index);
int tb_home_debug_submit(const char *utf8,int click);
int tb_reader_query_debug(const char *utf8,int accept);
#endif
#endif
