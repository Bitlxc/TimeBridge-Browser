#include "websocket.h"
#include "../tls-code/src/net.h"
#include "mbedtls/base64.h"
#include "mbedtls/sha1.h"
#include <windows.h>
#include <string.h>
#include <stdio.h>

typedef struct {
    net_conn *conn;
    unsigned char buf[2048];
    size_t pos,end;
    DWORD began;
    int headers;
    int (*stop)(void *);
} Input;

/* Leftover bytes after the upgrade (or a frame) belong to the next frame. */
static int take(Input *s,unsigned char *dest,unsigned n)
{
    while (n && !s->stop(NULL)) {
        if (s->pos==s->end) {
            DWORD elapsed=GetTickCount()-s->began;
            if (s->headers && elapsed>=15000) return 0;
            net_err e=net_read(s->conn,s->buf,sizeof(s->buf),&s->end,s->headers?15000-elapsed:60000);
            s->pos=0;
            if (e==NET_E_TIMEOUT && !s->headers) continue;
            if (e!=NET_OK || !s->end) return 0;
        }
        unsigned count=(unsigned)(s->end-s->pos);
        if (count>n) count=n;
        memcpy(dest,s->buf+s->pos,count); s->pos+=count; dest+=count; n-=count;
    }
    return !n;
}
static int line(Input *s,char *out,unsigned cap)
{
    unsigned char c;
    while (take(s,&c,1)) {
        if (c=='\r') { *out=0; return take(s,&c,1) && c=='\n'; }
        if (cap<=1 || (c<32 && c!='\t') || c==127) return 0;
        *out++=(char)c; --cap;
    }
    return 0;
}
static int token(const char *s,const char *name)
{
    while (*s) {
        s+=strspn(s," \t,"); size_t n=strcspn(s,",\t ");
        if (n==strlen(name) && !_strnicmp(s,name,n)) return 1;
        s+=n; s+=strcspn(s,",");
    }
    return 0;
}
static int upgrade(Input *s,const TbUrl *u,const char *origin)
{
    unsigned char nonce[16],key[25],hash[20],accept[29]; size_t len;
    char request[TB_ADDRESS_LIMIT+1024],header[1024]; int flags=0;
    if (!net_random_bytes(nonce,sizeof(nonce)) || mbedtls_base64_encode(key,sizeof(key),&len,nonce,sizeof(nonce))) return 0;
    sprintf(request,"%s258EAFA5-E914-47DA-95CA-C5AB0DC85B11",key);
    if (mbedtls_sha1((unsigned char *)request,strlen(request),hash) || mbedtls_base64_encode(accept,sizeof(accept),&len,hash,sizeof(hash))) return 0;
    sprintf(request,"GET %s HTTP/1.1\r\nHost: %s\r\nOrigin: %s\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Version: 13\r\nSec-WebSocket-Key: %s\r\n\r\n",u->path,u->authority,origin,key);
    if (net_write(s->conn,request,strlen(request))!=NET_OK || !line(s,header,sizeof(header)) || strncmp(header,"HTTP/1.1 101 ",13)) return 0;
    for (unsigned i=0;i<48 && line(s,header,sizeof(header));++i) {
        char *v=strchr(header,':');
        if (!*header) return flags==7;
        if (!v) return 0;
        *v++=0; v+=strspn(v," \t"); size_t n=strlen(v); while (n && (v[n-1]==' ' || v[n-1]=='\t')) v[--n]=0;
        if (!_stricmp(header,"Upgrade") && token(v,"websocket")) flags|=1;
        else if (!_stricmp(header,"Connection") && token(v,"upgrade")) flags|=2;
        else if (!_stricmp(header,"Sec-WebSocket-Accept")) {
            if ((flags&4) || strcmp(v,(char *)accept)) return 0;
            flags|=4;
        } else if (!_stricmp(header,"Sec-WebSocket-Extensions") || !_stricmp(header,"Sec-WebSocket-Protocol")) return 0;
    }
    return 0;
}
static int reply(Input *s,unsigned op,const unsigned char *data,unsigned n)
{
    unsigned char buf[131]; buf[0]=(unsigned char)(128|op); buf[1]=(unsigned char)(128|n);
    if (!net_random_bytes(buf+2,4)) return 0;
    for (unsigned i=0;i<n;++i) buf[6+i]=data[i]^buf[2+(i&3)];
    return net_write(s->conn,buf,6+n)==NET_OK;
}
static int utf8(const unsigned char *p,unsigned n)
{
    while (n) {
        unsigned c=*p++, k, v, min; --n;
        if (c<128) continue;
        if (c<0xc2 || c>0xf4) return 0;
        if (c<0xe0) { k=1; v=c&31; min=128; }
        else if (c<0xf0) { k=2; v=c&15; min=2048; }
        else { k=3; v=c&7; min=65536; }
        if (n<k) return 0;
        n-=k;
        while (k--) { c=*p++; if ((c&192)!=128) return 0; v=(v<<6)|(c&63); }
        if (v<min || (v>=0xd800 && v<=0xdfff) || v>0x10ffff) return 0;
    }
    return 1;
}
static int fail_frame(Input *s,unsigned code)
{
    unsigned char status[2]={(unsigned char)(code>>8),(unsigned char)code};
    reply(s,8,status,2); return 0;
}
static int frames(Input *s,TbWsEvent emit)
{
    TbWsBatch batch; unsigned char ctrl[125],h[2]; unsigned used=0; int fragmented=0;
    while (take(s,h,2)) {
        unsigned op=h[0]&15,fin=h[0]&128,n=h[1]&127;
        if ((h[0]&112) || (h[1]&128) || (op>=8 && (!fin || n>125))) return fail_frame(s,1002);
        if (n==127) return fail_frame(s,1009);
        if (n==126) { if (!take(s,h,2)) return 0; n=h[0]*256u+h[1]; if (n<126) return fail_frame(s,1002); }
        if (op==8 || op==9 || op==10) {
            if (!take(s,ctrl,n)) return 0;
            if (op==8) {
                if (n==1) return fail_frame(s,1002);
                if (n>=2) {
                    unsigned code=ctrl[0]*256u+ctrl[1];
                    if (code<1000 || code>=5000 || (code>=1016 && code<3000) || code==1004 || code==1005 || code==1006 || code==1015) return fail_frame(s,1002);
                    if (!utf8(ctrl+2,n-2)) return fail_frame(s,1007);
                }
                return reply(s,8,ctrl,n);
            }
            if (op==9 && !reply(s,10,ctrl,n)) return 0;
            continue;
        }
        if (op==2) return fail_frame(s,1003);
        if ((!fragmented && op!=1) || (fragmented && op!=0)) return fail_frame(s,1002);
        if (n>TB_WS_BYTES-used) return fail_frame(s,1009);
        if (!take(s,batch.text+used,n)) return 0;
        used+=n; fragmented=!fin;
        if (fin) {
            if (!utf8(batch.text,used)) return fail_frame(s,1007);
            batch.count=1; batch.end[0]=used;
            /* Never wait to fill a batch: borrow only COMPLETE short text
             * frames already in the TCP/TLS read buffer. Leave control frames
             * and incomplete/invalid headers to the ordinary parser. */
            while (batch.count<TB_WS_BATCH && s->end-s->pos>=2) {
                const unsigned char *f=s->buf+s->pos;
                unsigned len=f[1];
                if (f[0]!=0x81 || len>125 || len+2>s->end-s->pos || len>TB_WS_BYTES-used || !utf8(f+2,len)) break;
                memcpy(batch.text+used,f+2,len); used+=len;
                s->pos+=2+len; batch.end[batch.count++]=used;
            }
            if (!emit(TB_WS_TEXT,&batch)) return 0;
            used=0;
        }
    }
    return 0;
}
int tb_ws_receive(const TbUrl *u,const char *origin,int (*stop)(void *),TbWsEvent emit)
{
    Input s={0}; net_err err; int clean=0;
    net_set_cancel_check(stop,NULL);
    s.conn=u->tls?net_connect_tls(u->host,u->port,15000,&err):net_connect_tcp(u->host,u->port,15000,&err);
    if (!s.conn) return 0;
    s.headers=1; s.began=GetTickCount(); s.stop=stop;
    if (upgrade(&s,u,origin) && emit(TB_WS_OPEN,NULL)) { s.headers=0; clean=frames(&s,emit); }
    net_close(s.conn); return clean;
}
