#ifndef TB_WEB_H
#define TB_WEB_H
#include "browser_state.h"
#define TB_WEB_CAP (256u * 1024u)
#define TB_WEB_CSP_CAP 8192u
typedef struct {
    char url[TB_ADDRESS_LIMIT+1], error[300];
    char body[TB_WEB_CAP+1];
    unsigned length, charset, refresh_seconds;
    char etag[67], css_policy[TB_WEB_CSP_CAP];
    unsigned css_policy_length;
    int large_text, markdown, image, html, package, script_policy, block_linked_css, no_history;
} TbWebPage;
int tb_web_resolve(const char *base,const char *ref,char *result);
typedef struct { char host[256], authority[262], path[TB_ADDRESS_LIMIT+1]; int port, tls; } TbUrl;
/* Conservative equality for alias fragment links; never used to authorize
 * network resources. Queries and escapes are compared as written. */
int tb_web_document_address(const char *page,TbUrl *doc);
int tb_web_document_alias(const TbUrl *doc,const char *ref);
int tb_ws_endpoint(const char *page,const char *ref,TbUrl *endpoint,char *origin);
enum { TB_SEARCH_DEFAULT, TB_SEARCH_HOME, TB_SEARCH_DIRECT };
int tb_web_local_search_route(const char *url);
/* 1 for existing home paths, 2 for query-free dedicated search paths. */
int tb_web_home_path(const char *url);
int tb_web_allows_search_form(const TbWebPage *page);
unsigned tb_web_profile(const char *url);
int tb_web_url(const char *url);
int tb_web_convert(TbWebPage *page,const char *source,const char *version,int (*cancel)(void *));
const unsigned char *tb_web_image_bytes(void);
char *tb_web_text(TbWebPage *page);
int tb_web_same_origin(const char *page,const char *url);
int tb_web_allows_article_image(const TbWebPage *page,const char *url);
#ifdef TB_NETWORK_VIDEO
int tb_web_allows_article_video(const TbWebPage *page,const char *url);
#endif
int tb_web_css_url(const TbWebPage *page,const char *parent,const char *ref,char *out,int *local);
/* Storage holds cap response bytes and one terminating NUL. */
int tb_web_css_fetch(TbWebPage *p,const TbWebPage *page,int anonymous,int (*cancel)(void *),char *storage,unsigned cap);
/* Release the serial worker's one passive connection at each batch end. */
void tb_web_resource_end(void);
int tb_web_image_fetch(TbWebPage *p,const char *page,int (*cancel)(void *));
int tb_web_article_image(TbWebPage *p,const TbWebPage *doc,int (*cancel)(void *));
#define TB_SMALL_IMAGE_BYTES (32u*1024u)
int tb_web_article_image_small(TbWebPage *p,const TbWebPage *doc,int (*cancel)(void *));
int tb_web_asset(TbWebPage *page, int (*cancel)(void *), void *context);
typedef void (*TbDownloadProgress)(void *context,unsigned received,unsigned total);
int tb_web_fetch(TbWebPage *page, int (*cancel)(void *), void *context,
                 TbDownloadProgress progress,int same_origin_only);
#endif
