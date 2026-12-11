#ifndef TB_MEDIA_HTTP_H
#define TB_MEDIA_HTTP_H
#include "web.h"
#include "../src/media_file.h"
#include "../tls-code/src/net.h"

#define TB_MEDIA_HTTP_WINDOW (32u * 1024u)

typedef enum {
    TB_MEDIA_HTTP_OK, TB_MEDIA_HTTP_URL, TB_MEDIA_HTTP_NETWORK,
    TB_MEDIA_HTTP_RESPONSE, TB_MEDIA_HTTP_CHANGED, TB_MEDIA_HTTP_CANCELLED, TB_MEDIA_HTTP_CERT
} TbMediaHttpResult;

typedef struct {
    TbUrl url;
    net_conn *connection;
    uint32_t length, first, cached;
    unsigned gets, connects;
    int (*cancel)(void *);
    void *context;
    TbMediaHttpResult error;
    char etag[128]; /* required for subsequent range requests */
    uint8_t cache[TB_MEDIA_HTTP_WINDOW];
} TbMediaHttp;

/* Owned by the network worker, serialized with other uses of net_*'s
 * process-wide cancel predicate. Open a zeroed/closed object. No redirects,
 * credentials, compressed responses or unbounded whole-object downloads. */
int tb_media_http_open(TbMediaHttp *, const char *url, int (*cancel)(void *), void *, TbMediaSource *);
void tb_media_http_close(TbMediaHttp *);
#endif
