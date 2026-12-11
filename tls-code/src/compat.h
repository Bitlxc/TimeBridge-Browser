#ifndef TB_NET_COMPAT_H
#define TB_NET_COMPAT_H
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
/* Only explicitly configured CA files may supplement the embedded roots. */
#define APP_CA_FILE ""
#define compat_tick_ms GetTickCount
#define compat_snprintf _snprintf
#endif
