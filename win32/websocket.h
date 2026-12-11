#ifndef TB_WEBSOCKET_H
#define TB_WEBSOCKET_H
#include "web.h"
#define TB_WS_BYTES 4096u
enum { TB_WS_OPEN=1, TB_WS_TEXT, TB_WS_ERROR, TB_WS_CLOSE, TB_WS_ABORT };
/* ABORT delivers onerror followed by onclose in one UI handoff. */
#define TB_WS_BATCH 4u
typedef struct {
    unsigned count, end[TB_WS_BATCH];
    unsigned char text[TB_WS_BYTES];
} TbWsBatch;
typedef int (*TbWsEvent)(int,const TbWsBatch *);
/* Called exclusively by the existing transport worker. */
int tb_ws_receive(const TbUrl *,const char *origin,int (*stop)(void *),TbWsEvent);
#endif
