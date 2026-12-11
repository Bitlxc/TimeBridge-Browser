#ifndef TB_HTTP_WIRE_H
#define TB_HTTP_WIRE_H
/* Internal shared HTTP wire primitives. No response caching, redirect,
 * media semantics or Win98 compatibility policy in this layer. */
#include "web.h"
#include "../tls-code/src/net.h"
#include <ctype.h>
#include <string.h>
#include <windows.h>

typedef TbUrl Url;
typedef struct {
    net_conn *conn;
    unsigned char buf[4096];
    size_t pos, end;
    DWORD start;
    unsigned read_idle;
    const char *idle_timeout_message;
    unsigned deadline_ms;
    net_err error;
    int received,reusable;
} Reader;

static int parse_url(const char *s, Url *u)
{
    const char *a, *e, *p, *h;
    size_t n;
    unsigned port = 0;
    if (strlen(s) > TB_ADDRESS_LIMIT) return 0;
    if (!_strnicmp(s,"https://",8)) { u->tls=1; a=s+8; }
    else if (!_strnicmp(s,"http://",7)) { u->tls=0; a=s+7; }
    else return 0;
    for (p=a; *p; ++p) if ((unsigned char)*p<=32 || (unsigned char)*p>=127 || *p=='\\') return 0;
    e=a+strcspn(a,"/?#");
    for (h=a; h<e && *h!=':'; ++h) if (!isalnum((unsigned char)*h) && *h!='.' && *h!='-') return 0;
    if (h==a || (size_t)(h-a)>=sizeof(u->host) || (size_t)(e-a)>=sizeof(u->authority)) return 0;
    memcpy(u->host,a,(size_t)(h-a)); u->host[h-a]=0;
    memcpy(u->authority,a,(size_t)(e-a)); u->authority[e-a]=0;
    if (h<e) {
        if (++h==e) return 0;
        while (h<e) {
            if (!isdigit((unsigned char)*h)) return 0;
            port=port*10u+(unsigned)(*h++-'0');
            if (port>65535u) return 0;
        }
        if (!port) return 0;
    }
    u->port=port?(int)port:(u->tls?443:80);
    n=strcspn(e,"#"); u->path[0]=0;
    if (*e!='/') strcpy(u->path,"/");
    strncat(u->path,e,n);
    return 1;
}
static size_t available(Reader *r)
{
    DWORD elapsed, deadline=60000u;
    if (r->deadline_ms) deadline=r->deadline_ms;
    if (r->pos < r->end) return r->end-r->pos;
    elapsed=GetTickCount()-r->start;
    if (elapsed>=deadline) { r->error=NET_E_TIMEOUT; return 0; }
    DWORD wait=deadline-elapsed;
    if(r->read_idle && wait>r->read_idle)wait=r->read_idle;
    r->pos=r->end=0;
    r->error=net_read(r->conn,r->buf,sizeof(r->buf),&r->end,wait);
    if(r->error!=NET_OK)return 0;
    if(r->end)r->received=1;
    return r->end;
}
static int read_line(Reader *r,char *line,size_t cap)
{
    size_t n=0;
    while (available(r)) {
        int c=r->buf[r->pos++];
        if (c=='\r') {
            if (!available(r) || r->buf[r->pos++]!='\n') return 0;
            line[n]=0; return 1;
        }
        if (n+1>=cap || (c<32 && c!='\t')) return 0;
        line[n++]=(char)c;
    }
    return 0;
}
#endif
