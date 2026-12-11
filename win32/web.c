#include "web.h"
#include "article.h"
#include "resource_cache.h"
#include "../third_party/zlib/zlib.h"
#include "../src/image.h"
static unsigned char image_payload[TB_IMAGE_CAP+1];
static unsigned image_payload_offset;
const unsigned char *tb_web_image_bytes(void) { return image_payload+image_payload_offset; }
char *tb_web_text(TbWebPage *page) { return page->large_text?(char *)image_payload:page->body; }
static unsigned image_payload_capacity(void)
{ return image_payload_offset<TB_IMAGE_CAP?TB_IMAGE_CAP-image_payload_offset:0; }
#include "../tls-code/src/net.h"
#if defined(TB_WSS_TEST_CA) && defined(TB_AUTO_DEBUG)
#include TB_WSS_TEST_CA
#else
#include "../tls-code/src/cacert_data.h"
#endif
#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include <windows.h>
#ifdef TB_AUTO_DEBUG
#include "auto_debug.h"
#endif

int tb_asset_sha256(const unsigned char *data,size_t length,unsigned char digest[32]);

#include "http_wire.h"
typedef struct {
    char etag[TB_RESOURCE_TAG_MAX+1];
    unsigned status,type;
    int blocked,has_tag;
} ResourcePolicy;
typedef struct {char *body;unsigned cap;const char *origin;} CssTarget;
/* A single in-memory continuation for sufficiently large identity documents.
 * No tail buffer, persistent partial file, or second resource request budget. */
typedef struct {
    char tag[TB_RESOURCE_TAG_MAX+1];
    unsigned total,type;
    int tagged,blocked;
} PageResume;
#define PAGE_RESUME_MS 55000u
#define PAGE_RESUME_IDLE_MS 8000u
#define DOCUMENT_ACCEPT "text/html, text/plain, text/markdown, image/jpeg, image/png, image/svg+xml, image/gif, application/x-timebridge-page, application/octet-stream"
/* Keep headroom for later author sheets when just one endpoint stalls.
 * The batch still has its own shared wall deadline. Successful reads reset
 * the idle window; this is not a short per-file throughput limit. */
#define CSS_CONNECT_MS 3000u
#define CSS_READ_IDLE_MS 2500u
#define IMAGE_READ_IDLE_MS 5000u
enum { ARTICLE_IMAGE_UNPOOLED=1, ARTICLE_IMAGE_POOLED=2 };
/* One passive connection owned by the serial worker, for CSS or HTTPS
 * article images. No connection is carried across resource batches. */
static struct {
    net_conn *conn;
    char host[256];
    int port,tls,role;
} resource_connection;

void tb_web_resource_end(void)
{
    if(resource_connection.conn)net_close(resource_connection.conn);
    resource_connection.conn=NULL;
}
unsigned tb_web_profile(const char *url) { Url u; return parse_url(url,&u)?tb_article_profile(u.host,u.path):0; }
int tb_web_url(const char *s) { Url u; return parse_url(s,&u); }

/* Route before contacting a converter. Compare parsed authorities and exact
 * paths; a lookalike host or an unrelated Baidu document is not an override. */
int tb_web_local_search_route(const char *url)
{
    Url u;
    if (!parse_url(url,&u) || !u.tls || u.port!=443 ||
        (_stricmp(u.host,"baidu.com") && _stricmp(u.host,"www.baidu.com"))) return TB_SEARCH_DEFAULT;
    if (!strcmp(u.path,"/")) return TB_SEARCH_HOME;
    if (!_stricmp(u.host,"www.baidu.com") && (!strcmp(u.path,"/baidu.html") ||
        !strcmp(u.path,"/s") || !strncmp(u.path,"/s?",3))) return TB_SEARCH_DIRECT;
    return TB_SEARCH_DEFAULT;
}
int tb_web_home_path(const char *url)
{
    Url u;
    if(!parse_url(url,&u))return 0;
    if(!strcmp(u.path,"/") || !strcmp(u.path,"/index.html") ||
       (!_stricmp(u.host,"www.baidu.com") && !strcmp(u.path,"/baidu.html")))return 1;
    if(!strcmp(u.path,"/search") || !strcmp(u.path,"/search/") || !strcmp(u.path,"/search.html"))return 2;
    return 0;
}

int tb_web_allows_search_form(const TbWebPage *page)
{
    if(!page->script_policy)return 1;
    if(page->block_linked_css || !page->css_policy_length)return 0;
    const char *policy=page->css_policy;
    while(*policy){
        const char *end=policy+strcspn(policy,",");
        int seen_form_action=0;
        for(const char *part=policy;part<end;){
            const char *next=memchr(part,';',end-part);
            if(!next)next=end;
            while(part<next && isspace((unsigned char)*part))++part;
            const char *directive=part;
            while(part<next && !isspace((unsigned char)*part))++part;
            size_t n=(size_t)(part-directive);
            if((n==7 && !_strnicmp(directive,"sandbox",n)) ||
               (n==11 && !_strnicmp(directive,"navigate-to",n)) ||
               (n==25 && !_strnicmp(directive,"upgrade-insecure-requests",n)))return 0;
            if(!seen_form_action && n==11 && !_strnicmp(directive,"form-action",n)){
                int self=0;
                seen_form_action=1;
                while(part<next){
                    while(part<next && isspace((unsigned char)*part))++part;
                    const char *token=part;
                    while(part<next && !isspace((unsigned char)*part))++part;
                    if(part-token==6 && !_strnicmp(token,"'self'",6))self=1;
                }
                if(!self)return 0;
            }
            part=next<end?next+1:end;
        }
        policy=*end?end+1:end;
    }
    return 1;
}

static int number(const char *s,unsigned base,unsigned *value)
{
    unsigned n=0, d;
    if (!*s) return 0;
    for (; *s; ++s) {
        if (*s>='0' && *s<='9') d=(unsigned)(*s-'0');
        else if (base==16 && tolower((unsigned char)*s)>='a' && tolower((unsigned char)*s)<='f') d=(unsigned)(tolower((unsigned char)*s)-'a'+10);
        else return 0;
        if (d>=base || n>(TB_IMAGE_CAP-d)/base) return 0;
        n=n*base+d;
    }
    *value=n; return 1;
}
static int fail(TbWebPage *p,const char *msg)
{
    if (!msg || !*msg) msg="Network request failed";
    strncpy(p->error,msg,sizeof(p->error)-1); p->error[sizeof(p->error)-1]=0;
    return 0;
}
static int response_incomplete(Reader *r,TbWebPage *p,const char *message)
{
    if(r->error==NET_E_TIMEOUT)
        return fail(p,r->idle_timeout_message?r->idle_timeout_message:"Download timed out");
    return fail(p,message);
}
static int package_path(const char *url)
{
    size_t end=strcspn(url,"?#");
    return end>=4 && !_strnicmp(url+end-4,".tbp",4);
}
/* Normalize the media type in place. A quoted extension parameter may contain
 * semicolons and escaped quotes; neither starts a new charset parameter. */
static unsigned media_charset(char *type)
{
    char *p=type+strcspn(type,";"),*end=p;
    if(*p)++p;
    while(end>type && (end[-1]==' ' || end[-1]=='\t'))--end;
    *end=0;
    for(char *k=type;*k;++k)*k=(char)tolower((unsigned char)*k);
    while(*p){
        p+=strspn(p," \t;");
        char *name=p; p+=strcspn(p,"=; \t"); size_t n=(size_t)(p-name);
        p+=strspn(p," \t");
        if(*p!='='){p+=strcspn(p,";");continue;}
        ++p;p+=strspn(p," \t");char *value=p,*tail;
        if(*p=='"'){
            value=++p;tail=value;
            while(*p && *p!='"'){if(*p=='\\' && p[1])++p;*tail++=*p++;}
            if(!*p)break;
            ++p;
        }else{p+=strcspn(p,"; \t");tail=p;}
        p+=strspn(p," \t");
        if(*p && *p!=';'){p+=strcspn(p,";");continue;}
        if(n==7 && !_strnicmp(name,"charset",7)){
            *tail=0;
            if(!_stricmp(value,"gbk") || !_stricmp(value,"gb2312") || !_stricmp(value,"cp936"))return 936;
            if(!_stricmp(value,"windows-1252") || !_stricmp(value,"cp1252") || !_stricmp(value,"iso-8859-1"))return 1252;
            break;
        }
    }
    return 65001;
}
static int private_response(const char *value,int include_private)
{
    while(*value){
        value+=strspn(value," ,\t");
        size_t n=strcspn(value,"=, \t");
        if((n==8 && !_strnicmp(value,"no-store",8)) ||
           (include_private && n==7 && !_strnicmp(value,"private",7)))return 1;
        int quoted=0;
        while(*value && (*value!=',' || quoted)){
            if(*value=='\\' && quoted && value[1])++value;
            else if(*value=='"')quoted=!quoted;
            ++value;
        }
    }
    return 0;
}

static int same_origin(const Url *a,const Url *b)
{
    return a->tls==b->tls && a->port==b->port && !_stricmp(a->host,b->host);
}

/* Match only explicit origins. A host with no port selects the scheme's
 * default port. Wildcards, path sources and scheme-only sources are unsupported. */
static int csp_origin_source(const char *token,size_t length,const Url *base,const Url *target)
{
    if(length==6 && !_strnicmp(token,"'self'",6))return same_origin(base,target);
    char source[sizeof(target->authority)+9];
    size_t prefix=0;
    if(!(length>=8 && !_strnicmp(token,"https://",8)) &&
       !(length>=7 && !_strnicmp(token,"http://",7))){
        strcpy(source,base->tls?"https://":"http://");
        prefix=strlen(source);
    }
    if(length+prefix>=sizeof(source))return 0;
    size_t scheme=prefix?0:token[4]=='s' || token[4]=='S'?8:7;
    if(memchr(token+scheme,'/',length-scheme) || memchr(token+scheme,'?',length-scheme) ||
       memchr(token+scheme,'#',length-scheme))return 0;
    memcpy(source+prefix,token,length);
    source[prefix+length]=0;
    Url origin;
    return parse_url(source,&origin) && same_origin(&origin,target);
}

static int image_subdomain(const char *token,size_t n,const Url *base,const Url *target)
{
    if(!base->tls || !target->tls || target->port!=443)return 0;
    if(n>=8 && !_strnicmp(token,"https://",8)){token+=8;n-=8;}
    size_t h=strlen(target->host);
    return n>2 && token[0]=='*' && token[1]=='.' && h>n-1 &&
           !_strnicmp(target->host+h-(n-1),token+1,n-1);
}

enum { CSP_CSS, CSP_IMAGE, CSP_MEDIA };
static int csp_allows_resource(const char *header,const Url *base,const Url *target,unsigned resource)
{
    static const char *const css_names[]={"style-src-elem","style-src","default-src"};
    static const char *const image_names[]={"img-src","default-src"};
    static const char *const media_names[]={"media-src","default-src"};
    const char *const *names=resource==CSP_MEDIA?media_names:resource==CSP_IMAGE?image_names:css_names;
    unsigned name_count=resource==CSP_CSS?3:2;
    const char *policy=header;
    do {
        const char *end=policy+strcspn(policy,",");
        unsigned found=0,allows=0,neutral=0,other=0;
        for(const char *part=policy;part<end;){
            const char *next=memchr(part,';',end-part);
            if(!next)next=end;
            while(part<next && (*part==' ' || *part=='\t'))++part;
            const char *directive=part;
            while(part<next && *part!=' ' && *part!='\t')++part;
            size_t length=(size_t)(part-directive);
            if(length==7 && !_strnicmp(directive,"sandbox",length))return 0;
            int upgrade=length==25 && !_strnicmp(directive,"upgrade-insecure-requests",length);
            if(upgrade && !target->tls)return 0;
            if(resource==CSP_CSS && length){
                /* These restrictions do not select CSS sources. Only a
                 * recognized, unrelated policy can be neutral for same-origin
                 * CSS. Unsupported policies stay closed, as does cross-origin
                 * CSS without an explicit source when a policy is present. */
                if(upgrade || (length==15 && !_strnicmp(directive,"frame-ancestors",length)) ||
                   (length==10 && (!_strnicmp(directive,"script-src",length) ||
                                  !_strnicmp(directive,"object-src",length))) ||
                   (length==8 && !_strnicmp(directive,"base-uri",length)))neutral=1;
                else other=1;
            }
            for(unsigned i=0;i<name_count;++i){
                unsigned bit=1u<<i;
                if(length!=strlen(names[i]) || _strnicmp(directive,names[i],length))continue;
                if(found&bit)break;
                found|=bit;
                while(part<next){
                    while(part<next && (*part==' ' || *part=='\t'))++part;
                    const char *token=part;
                    while(part<next && *part!=' ' && *part!='\t')++part;
                    size_t n=(size_t)(part-token);
                    if(!n)continue;
                    /* A bare wildcard restores same-origin passive images only.
                     * Cross-origin images and redirect destinations still need
                     * an explicit source, and this does not change CSS policy. */
                    if((resource!=CSP_CSS && n==1 && *token=='*')?same_origin(base,target):
                       (csp_origin_source(token,n,base,target) ||
                        (resource!=CSP_CSS && image_subdomain(token,n,base,target)))){
                        allows|=bit;
                        break; /* Keep scanning directives and subsequent policies. */
                    }
                }
                break;
            }
            part=next<end?next+1:end;
        }
        /* The first present directive is the effective one. */
        if(found ? !(allows & (found & (0u-found))) :
           ((resource==CSP_CSS && (!neutral || other || !same_origin(base,target))) ||
            (resource==CSP_MEDIA && !same_origin(base,target))))return 0;
        policy=*end?end+1:end;
    }while(*policy);
    return 1;
}

static void append_css_policy(TbWebPage *p,const char *value)
{
    unsigned used=p->css_policy_length;
    size_t length=strlen(value);
    if(!length || used+length+2>sizeof(p->css_policy)){
        p->block_linked_css=1;
        return;
    }
    if(used)p->css_policy[used++]=',';
    memcpy(p->css_policy+used,value,length+1);
    p->css_policy_length=used+(unsigned)length;
}

static int css_origin_allowed(const TbWebPage *page,const Url *base,const Url *target)
{
    if(page->block_linked_css)return 0;
    if(!same_origin(base,target) && (!base->tls || !target->tls))return 0;
    return !page->css_policy_length || csp_allows_resource(page->css_policy,base,target,CSP_CSS);
}

int tb_web_allows_article_image(const TbWebPage *page,const char *url)
{
    Url base,dest;
    if(page->block_linked_css || !parse_url(page->url,&base) || !parse_url(url,&dest))return 0;
    if(!same_origin(&base,&dest) && (!base.tls || !dest.tls))return 0;
    if(!page->css_policy_length)return !page->script_policy;
    return csp_allows_resource(page->css_policy,&base,&dest,CSP_IMAGE);
}

#ifdef TB_NETWORK_VIDEO
int tb_web_allows_article_video(const TbWebPage *page,const char *url)
{
    Url base,dest;
    if(page->block_linked_css || !parse_url(page->url,&base) || !parse_url(url,&dest))return 0;
    if(base.tls && !dest.tls)return 0;
    if(!same_origin(&base,&dest) && (!base.tls || !dest.tls || !page->css_policy_length))return 0;
    return !page->css_policy_length || csp_allows_resource(page->css_policy,&base,&dest,CSP_MEDIA);
}
#endif

static int connection_close(const char *value)
{
    while(*value){
        value+=strspn(value," ,\t");
        size_t length=strcspn(value," ,\t");
        if(length==5 && !_strnicmp(value,"close",5))return 1;
        value+=length;
    }
    return 0;
}

/* Stream compressed responses from the existing network window. A
 * document can own the image arena; stylesheet output must stay separate. */
static int response_body(Reader *r,TbWebPage *p,char *line,size_t line_cap,
                         char *body,unsigned cap,unsigned length,int sized,int chunked,
                         TbDownloadProgress progress,void *ctx,ResourcePolicy *policy,z_stream *zip,
                         unsigned count,int css)
{
    unsigned chunks=0,part;
    int gzip_end=0;
    for (;;) {
        if (chunked) {
            char *extension;
            if (++chunks>65536 || !read_line(r,line,line_cap))return response_incomplete(r,p,"Incomplete chunk header");
            extension=strchr(line,';'); if (extension) *extension=0;
            if (!number(line,16,&part) || part>cap-p->length) return fail(p,"Invalid or excessive chunk");
            if (!part) {
                do {
                    if(++count>200 || !read_line(r,line,line_cap))return response_incomplete(r,p,"Invalid chunk trailer");
                    if(policy && line[0])policy->blocked=1;
                    if(line[0])p->no_history=1;
                }while(line[0]);
                break;
            }
        } else part=sized?length:cap+1u;
        while (part) {
            size_t n=available(r);
            if (!n) {
                if (!sized && !chunked && r->error==NET_E_CLOSED) break;
                /* Sized document progress counts wire bytes, including gzip.
                 * Don't report missing Content-Length as a total of zero. */
                if(progress && sized && r->error==NET_E_TIMEOUT){
                    snprintf(p->error,sizeof(p->error),"Download timed out (%u/%u bytes)",p->length,length);
                    return 0;
                }
                return response_incomplete(r,p,"Incomplete response body");
            }
            if (n>part) n=part;
            if (n>cap-p->length) return fail(p,"Response exceeds size limit");
            const unsigned char *input=r->buf+r->pos;
            r->pos+=n;part-=(unsigned)n;
            if(zip){
                if(gzip_end)return fail(p,css?"Trailing bytes after gzip stylesheet":"Trailing bytes after gzip document");
                zip->next_in=(Bytef *)input;zip->avail_in=(uInt)n;
                p->length+=(unsigned)n;
                int rc=inflate(zip,Z_NO_FLUSH);
                /* One sentinel byte distinguishes the exact decoded limit.
                 * No source is published until both HTTP and gzip end. */
                if(!zip->avail_out)return fail(p,css?"Decoded stylesheet exceeds size limit":"Decoded document exceeds size limit");
                if(rc==Z_STREAM_END){
                    if(zip->avail_in)return fail(p,css?"Trailing bytes after gzip stylesheet":"Trailing bytes after gzip document");
                    gzip_end=1;
                }else if(rc!=Z_OK || zip->avail_in)return fail(p,css?"Invalid gzip stylesheet":"Invalid gzip document");
            }else{
                memcpy(body+p->length,input,n);p->length+=(unsigned)n;
            }
            if (progress) progress(ctx,p->length,sized?length:0);
        }
        if (!chunked) break;
        if (!read_line(r,line,line_cap) || line[0])return response_incomplete(r,p,"Invalid chunk terminator");
    }
    if(zip && !gzip_end)return fail(p,css?"Incomplete gzip stylesheet":"Incomplete gzip document");
    return 1;
}

enum { MEDIA_GIF=11 };
static int document_media(char *value,unsigned *charset)
{
    *charset=media_charset(value);
    return !strcmp(value,"text/html")?1:!strcmp(value,"text/plain")?2:
           (!strcmp(value,"text/markdown") || !strcmp(value,"text/x-markdown"))?9:
           !strcmp(value,"text/css")?8:!strcmp(value,"image/jpeg")?6:!strcmp(value,"image/png")?7:!strcmp(value,"image/svg+xml")?10:
           !strcmp(value,"image/gif")?MEDIA_GIF:!strcmp(value,"application/x-timebridge-page")?4:!strcmp(value,"application/octet-stream")?5:3;
}

/* Do not merge responses with different selection or document policy. */
static int resume_excluded_header(const char *name,const char *value)
{
    return !_stricmp(name,"Content-Security-Policy") || !_stricmp(name,"Set-Cookie") ||
           !_stricmp(name,"X-TimeBridge-Refresh") || !_stricmp(name,"Location") ||
           (!_stricmp(name,"Vary") && _stricmp(value,"Accept-Encoding")) ||
           (!_stricmp(name,"Cache-Control") && private_response(value,1));
}

static int resume_document(Reader *r,const Url *u,char *request,TbWebPage *p,const PageResume *tail,
                           TbDownloadProgress progress,void *ctx)
{
    unsigned start=p->length, count=0, seen=0;
    enum { RANGE=1, LENGTH=2, TAG=4, TYPE=8, CODING=16 };
    char line[TB_ADDRESS_LIMIT+64], expected[72];
    DWORD elapsed;
    net_err error;
    memset(r,0,sizeof(*r));
    r->start=GetTickCount();r->deadline_ms=PAGE_RESUME_MS;r->read_idle=PAGE_RESUME_IDLE_MS;
    r->conn=u->tls?net_connect_tls(u->host,u->port,PAGE_RESUME_IDLE_MS,&error):
                   net_connect_tcp(u->host,u->port,PAGE_RESUME_IDLE_MS,&error);
    if(!r->conn)return fail(p,"Could not reconnect to resume document");
    sprintf(request,"GET %s HTTP/1.1\r\nHost: %s\r\nUser-Agent: TimeBridge/1\r\n"
                    "Accept: " DOCUMENT_ACCEPT "\r\nAccept-Encoding: identity\r\nConnection: close\r\n"
                    "Range: bytes=%u-%u\r\nIf-Range: %s\r\n\r\n",
            u->path,u->authority,start,tail->total-1,tail->tag);
    elapsed=GetTickCount()-r->start;
    if(elapsed>=r->deadline_ms || net_write_deadline(r->conn,request,strlen(request),r->deadline_ms-elapsed)!=NET_OK ||
       !read_line(r,line,sizeof(line)))goto incomplete;
    if((strncmp(line,"HTTP/1.1 206",12) && strncmp(line,"HTTP/1.0 206",12)) ||
       (line[12] && line[12]!=' '))goto invalid;
    sprintf(expected,"bytes %u-%u/%u",start,tail->total-1,tail->total);
    for(;;){
        char *value,*end;
        if(!read_line(r,line,sizeof(line)))goto incomplete;
        if(!line[0])break;
        if(++count>100 || !(value=strchr(line,':')) || value==line)goto invalid;
        *value++=0;
        if(line[strspn(line,"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789!#$%&'*+-.^_`|~")])goto invalid;
        value+=strspn(value," \t");
        end=value+strlen(value);while(end>value && (end[-1]==' ' || end[-1]=='\t')) *--end=0;
        if(!_stricmp(line,"Content-Range")){
            if((seen&RANGE) || _stricmp(value,expected))goto invalid;
            seen|=RANGE;
        }else if(!_stricmp(line,"Content-Length")){
            unsigned length;
            if((seen&LENGTH) || !number(value,10,&length) || length!=tail->total-start)goto invalid;
            seen|=LENGTH;
        }else if(!_stricmp(line,"ETag")){
            if((seen&TAG) || strcmp(value,tail->tag))goto invalid;
            seen|=TAG;
        }else if(!_stricmp(line,"Content-Type")){
            unsigned charset;
            if((seen&TYPE) || document_media(value,&charset)!=(int)tail->type || charset!=p->charset)goto invalid;
            seen|=TYPE;
        }else if(!_stricmp(line,"Content-Encoding")){
            if((seen&CODING) || _stricmp(value,"identity"))goto invalid;
            seen|=CODING;
        }else if(!_stricmp(line,"Transfer-Encoding") || resume_excluded_header(line,value))goto invalid;
    }
    if((seen&(RANGE|LENGTH|TAG))!=(RANGE|LENGTH|TAG))goto invalid;
#ifdef TB_AUTO_DEBUG
    if(tb_debug_enabled()){
        char event[76];
        snprintf(event,sizeof(event),"NAV resumed offset=%u total=%u",start,tail->total);
        tb_debug_event(event);
    }
#endif
    while(p->length<tail->total){
        size_t n=available(r);
        if(!n)goto incomplete;
        if(n>tail->total-p->length)goto invalid;
        memcpy(image_payload+p->length,r->buf+r->pos,n);
        r->pos+=n;p->length+=(unsigned)n;
        if(progress)progress(ctx,p->length,tail->total);
    }
    image_payload[p->length]=0;
    p->large_text=1;p->error[0]=0;
    net_close(r->conn);
    return 1;
invalid:
    net_close(r->conn);
    return fail(p,"Document continuation rejected");
incomplete:
    net_close(r->conn);
    snprintf(p->error,sizeof(p->error),"Document continuation incomplete (%u/%u bytes)",p->length,tail->total);
    return 0;
}

static int response(Reader *r,TbWebPage *p,char *location,int asset,int conditional,
                    TbDownloadProgress progress,void *ctx,ResourcePolicy *policy,const CssTarget *css,int persistent,int document_gzip,PageResume *resume)
{
    char line[TB_ADDRESS_LIMIT+64];
    unsigned length=0,count=0;
    unsigned cap=TB_WEB_CAP; char *body=p->body;
    int status, sized=0, chunked=0, type=0, cors_headers=0, cors_allowed=0, gzip=0, encodings=0;
    if (!read_line(r,line,sizeof(line)))return response_incomplete(r,p,"Incomplete HTTP status");
    if (strlen(line)<12 ||
        (strncmp(line,"HTTP/1.0 ",9) && strncmp(line,"HTTP/1.1 ",9)) ||
        !isdigit((unsigned char)line[9]) || !isdigit((unsigned char)line[10]) || !isdigit((unsigned char)line[11])) return fail(p,"Invalid HTTP status");
    persistent=!!persistent && line[7]=='1';
    status=(line[9]-'0')*100+(line[10]-'0')*10+line[11]-'0';
    if(policy)policy->status=(unsigned)status;
    if(resume && status==206)return fail(p,"Unexpected partial document");
    p->large_text=p->markdown=0; p->image=0; p->etag[0]=0; p->refresh_seconds=0; p->script_policy=p->block_linked_css=0;
    p->css_policy_length=0; p->no_history=0;
    for (;;) {
        char *v, *end;
        if (!read_line(r,line,sizeof(line)))return response_incomplete(r,p,"Incomplete HTTP headers");
        if (!line[0]) break;
        if (++count>100 || !(v=strchr(line,':'))) return fail(p,"Invalid HTTP headers");
        *v++=0; while (*v==' ' || *v=='\t') ++v;
        end=v+strlen(v); while (end>v && (end[-1]==' ' || end[-1]=='\t')) *--end=0;
        if (!_stricmp(line,"ETag")) {
            if(strlen(v)==66 && v[0]=='"' && v[65]=='"' && strspn(v+1,"0123456789abcdef")==64)
                strcpy(p->etag,v);
            if(resume){
                if(resume->tagged || v[0]!='"' || !tb_resource_tag(v))resume->blocked=1;
                else strcpy(resume->tag,v);
                resume->tagged=1;
            }
            if(policy){
                if(policy->has_tag || !tb_resource_tag(v))policy->blocked=1;
                else strcpy(policy->etag,v);
                policy->has_tag=1;
            }
        } else if(!_stricmp(line,"Cache-Control")) {
            if(private_response(v,0))p->no_history=1;
            if((policy || resume) && private_response(v,1)){
                if(policy)policy->blocked=1;
                if(resume)resume->blocked=1;
            }
        } else if(policy && (!_stricmp(line,"Vary") || !_stricmp(line,"Set-Cookie")))policy->blocked=1;
        else if (!_stricmp(line,"Content-Security-Policy")) {
            if(resume)resume->blocked=1;
            p->script_policy=1;
            if(!asset && !p->block_linked_css)append_css_policy(p,v);
        } else if (persistent && !_stricmp(line,"Connection")) {
            if(connection_close(v))persistent=0;
        } else if (css && css->origin && !_stricmp(line,"Access-Control-Allow-Origin")) {
            ++cors_headers;
            cors_allowed=!strcmp(v,"*") || !strcmp(v,css->origin);
        } else if (!_stricmp(line,"X-TimeBridge-Refresh")) {
            unsigned seconds;
            if(resume)resume->blocked=1;
            if (number(v,10,&seconds) && seconds>=2 && seconds<=300) p->refresh_seconds=seconds;
        } else if (!_stricmp(line,"Location")) {
            if(resume)resume->blocked=1;
            if (strlen(v)>TB_ADDRESS_LIMIT) return fail(p,"Redirect URL too long");
            strcpy(location,v);
        } else if (!_stricmp(line,"Content-Length")) {
            if (sized++ || !number(v,10,&length)) return fail(p,"Invalid or excessive Content-Length");
        } else if (!_stricmp(line,"Transfer-Encoding")) {
            if (chunked++ || _stricmp(v,"chunked")) return fail(p,"Unsupported transfer encoding");
        } else if (!_stricmp(line,"Content-Encoding")) {
            if(++encodings>1)return fail(p,"Multiple content encodings");
            if((asset==3 || document_gzip) && !_stricmp(v,"gzip"))gzip=1;
            else if(_stricmp(v,"identity"))return fail(p,"Unsupported content encoding");
        }
        else if (!_stricmp(line,"Content-Type")) {
            if(resume && type)resume->blocked=1;
            int prior=type;
            type=document_media(v,&p->charset);
            if(prior && (type==10 || prior==10))return fail(p,"Ambiguous SVG Content-Type");
            if(prior && (type==MEDIA_GIF || prior==MEDIA_GIF))return fail(p,"Ambiguous GIF Content-Type");
        }else if(resume && !resume->blocked &&
                 (!_stricmp(line,"Set-Cookie") || !_stricmp(line,"Content-Range") ||
                  (!_stricmp(line,"Vary") && _stricmp(v,"Accept-Encoding"))))resume->blocked=1;
    }
    if (r->error!=NET_OK || line[0]) return fail(p,"Incomplete HTTP headers");
    if(policy)policy->type=(unsigned)type;
    if(css && css->origin && (cors_headers!=1 || !cors_allowed))
        return fail(p,"Stylesheet origin denied");
    if ((status==301 || status==302 || status==303 || status==307 || status==308) && location[0]) return 2;
    if (conditional && status==304) {
        /* A 304 ends after the headers; Content-Length describes the cached
         * representation. Keep provisionally; fetch_resource checks its metadata. */
        r->reusable=persistent && !chunked && r->pos==r->end;
        return 3;
    }
    if (status<200 || status>=300) { sprintf(p->error,"HTTP %d",status); return 0; }
    if ((!asset && (type==3 || type==8 || (type==5 && !package_path(p->url)))) ||
        (asset==3 && type!=8) || (asset==1 && type!=5) || ((asset==2 || asset==4) && type!=6 && type!=7 && type!=10 && type!=MEDIA_GIF)) return fail(p,"This content type is not readable");
    if(type==10 && status!=200)return fail(p,"Incomplete SVG response");
    if(type==MEDIA_GIF && status!=200)return fail(p,"Incomplete GIF response");
    if(gzip && document_gzip && type!=1 && type!=2 && type!=9 && type!=10)
        return fail(p,"Unsupported compressed content type");
    if(asset==3){
        cap=gzip?TB_CSS_RESOURCE_BYTES:css->cap;
        body=css->body;
    }
    if (type==6 || type==7 || type==10 || type==MEDIA_GIF) {
        unsigned available=image_payload_capacity();
        if(!available)return fail(p,"No image buffer remains");
        p->image=type==6?TB_IMG_JPEG:type==7?TB_IMG_PNG:type==10?TB_IMG_SVG:TB_IMG_GIF;
        cap=type==10?TB_SVG_CAP:type==MEDIA_GIF?TB_GIF_CAP:TB_IMAGE_CAP;
        if(cap>available)cap=available;
        body=(char *)image_payload+image_payload_offset;
        if(asset==4 && cap>TB_SMALL_IMAGE_BYTES)cap=TB_SMALL_IMAGE_BYTES;
    }
    /* The sole network worker releases source text before any passive image
     * fetch. CSS requests write into the caller-owned stylesheet arena. */
    if(!asset && (type==1 || type==2 || type==9 || !type) && (gzip || !sized || length>TB_WEB_CAP)){
        cap=TB_IMAGE_CAP;body=(char *)image_payload;
    }
    if (sized && length>cap) return fail(p,"Response exceeds size limit");
    if (sized && chunked) return fail(p,"Conflicting response lengths");
    p->package=!asset && (type==4 || type==5); p->html=type==1; p->length=0;
    size_t end=strcspn(p->url,"?#");
    p->markdown=type==9 || ((type==2 || !type) && end>=3 && !_strnicmp(p->url+end-3,".md",3));
    if (progress) progress(ctx,0,sized?length:0);
    if (status==204) { body[0]=0; return 1; }
    if(gzip){
        z_stream stream={0};
        stream.next_out=(Bytef *)body;stream.avail_out=(css?css->cap:cap)+1;
        if(inflateInit2(&stream,15+16)!=Z_OK)return fail(p,css?"Cannot open gzip stylesheet":"Cannot open gzip document");
        int ok=response_body(r,p,line,sizeof(line),body,cap,length,sized,chunked,progress,ctx,policy,&stream,count,css!=NULL);
        unsigned decoded=(unsigned)stream.total_out;
        inflateEnd(&stream);
        if(!ok)return 0;
        p->length=decoded;
    }else if(!response_body(r,p,line,sizeof(line),body,cap,length,sized,chunked,progress,ctx,policy,NULL,count,0)){
        if(resume && !resume->blocked && resume->tagged && status==200 && sized && !chunked &&
           (type==1 || type==2 || type==9) && body==(char *)image_payload &&
           p->length>=TB_WEB_CAP && p->length<length && (r->error==NET_E_CLOSED || r->error==NET_E_TIMEOUT)){
            resume->total=length;resume->type=(unsigned)type;
        }
        return 0;
    }
    body[p->length]=0;
    r->reusable=persistent && status==200 && (sized!=chunked) && r->pos==r->end;
    if(!asset && !p->image && body!=p->body) {
        if(p->length<=TB_WEB_CAP)memcpy(p->body,body,p->length+1);
        else p->large_text=1;
    }
    return 1;
}
static void document_path(char *path);

/* Resolve an explicit span so same-document checks can exclude the fragment
 * before validating the HTTP address. Only navigation consumes the suffix. */
static int resolve_reference(const Url *u,const char *loc,size_t length,char *out,Url *target)
{
    const char *scheme=u->tls?"https":"http";
    size_t prefix=0,scheme_length=u->tls?5u:4u;
    if(!length || length>TB_ADDRESS_LIMIT)return 0;
    if((length>=7 && !_strnicmp(loc,"http://",7)) || (length>=8 && !_strnicmp(loc,"https://",8))) {
        /* The authority below is validated once, including the scheme. */
    }else if(loc[strcspn(loc,"/:?#")]==':')return 0;
    else if(length>=2 && loc[0]=='/' && loc[1]=='/') {
        prefix=scheme_length+1;
        if(prefix+length>TB_ADDRESS_LIMIT)return 0;
        memcpy(out,scheme,scheme_length);out[scheme_length]=':';
    }else {
        size_t n=*loc=='/'?0:*loc=='#'?strlen(u->path):strcspn(u->path,"?"),authority=strlen(u->authority);
        if(*loc!='?' && *loc!='#')while(n && u->path[n-1]!='/')--n;
        prefix=scheme_length+3+authority+n;
        if(prefix+length>TB_ADDRESS_LIMIT)return 0;
        memcpy(out,scheme,scheme_length);memcpy(out+scheme_length,"://",3);
        memcpy(out+scheme_length+3,u->authority,authority);memcpy(out+prefix-n,u->path,n);
    }
    memcpy(out+prefix,loc,length);out[prefix+length]=0;
    if(!parse_url(out,target) || (u->tls && !target->tls))return 0;
    /* Normalize only the path, after validating the full authority. Without
     * this, some servers return 404 for an otherwise valid ../ asset. */
    if(strstr(target->path,"/.")){
        size_t before=strlen(target->path);
        document_path(target->path);
        size_t after=strlen(target->path);
        if(after<before){
            char *path=out+(target->tls?8:7)+strlen(target->authority);
            char *suffix=path+before;
            memmove(path+after,suffix,strlen(suffix)+1);
            memcpy(path,target->path,after);
        }
    }
    return 1;
}
static int redirect_url(const Url *u,const char *loc,char *out)
{
    char buf[TB_ADDRESS_LIMIT+1];Url target;
    if(!resolve_reference(u,loc,strlen(loc),buf,&target))return 0;
    strcpy(out,buf);return 1;
}
int tb_web_resolve(const char *base,const char *ref,char *result)
{
    Url u;
    return parse_url(base,&u) && redirect_url(&u,ref,result);
}
/* Literal dot segments only. Treat repeated slashes, trailing slash, query
 * presence, and percent spellings as significant. Can compact in place. */
static void document_path(char *path)
{
    const char *end=path+strcspn(path,"?"),*a=path+1;size_t n=0;
    for(;;){const char *b=a;while(b<end && *b!='/')++b;
        size_t len=(size_t)(b-a);int dot=len==1 && *a=='.',back=len==2 && a[0]=='.' && a[1]=='.';
        if(back && n){while(n && path[n-1]!='/')--n;if(n)--n;}
        if(!dot && !back){path[n++]='/';memmove(path+n,a,len);n+=len;}
        else if(b==end)path[n++]='/';
        if(b==end)break;
        a=b+1;
    }
    memmove(path+n,end,strlen(end)+1);
}
int tb_web_document_address(const char *page,TbUrl *doc)
{
    if(!parse_url(page,doc))return 0;
    document_path(doc->path);return 1;
}
int tb_web_document_alias(const TbUrl *doc,const char *ref)
{
    char resolved[TB_ADDRESS_LIMIT+1];Url target;
    const char *hash=strchr(ref,'#');
    if(!hash || !resolve_reference(doc,ref,(size_t)(hash-ref),resolved,&target) || !same_origin(doc,&target))return 0;
    if(!strcmp(doc->path,target.path))return 1;
    document_path(target.path);
    return !strcmp(doc->path,target.path);
}
/* Parse with the HTTP transport's authority rules, never follow a WS redirect. */
int tb_ws_endpoint(const char *page,const char *ref,TbUrl *endpoint,char *origin)
{
    Url base;
    char mapped[TB_ADDRESS_LIMIT+4],resolved[TB_ADDRESS_LIMIT+1];
    if (!*ref || strlen(ref)>TB_ADDRESS_LIMIT || strchr(ref,'#') || !parse_url(page,&base)) return 0;
    if (!_strnicmp(ref,"ws://",5) || !_strnicmp(ref,"wss://",6)) {
        sprintf(mapped,"http%s",ref+2);
        if (!parse_url(mapped,endpoint)) return 0;
    } else {
        if (ref[strcspn(ref,"/:?")]==':' || !tb_web_resolve(page,ref,resolved) || !parse_url(resolved,endpoint)) return 0;
    }
    if (endpoint->tls!=base.tls || endpoint->port!=base.port || _stricmp(endpoint->host,base.host)) return 0;
    sprintf(origin,"%s://%s",base.tls?"https":"http",base.authority);
    return 1;
}
static int fetch(TbWebPage *p,int (*cancel)(void *),void *ctx,TbDownloadProgress progress,
                 int asset,const char *source,const char *version,ResourcePolicy *policy,const CssTarget *css,
                 int article_image,int same_origin_only)
{
    char bundle[MAX_PATH];
    DWORD size=GetModuleFileNameA(NULL,bundle,sizeof(bundle));
    int hop;
    if (size && size<sizeof(bundle)) {
        char *slash=strrchr(bundle,'\\');
        if (slash && (size_t)(slash-bundle)+sizeof("\\cacert.pem")<=sizeof(bundle)) {
            strcpy(slash+1,"cacert.pem"); net_set_ca_file(bundle);
        }
    }
    p->error[0]=0; p->length=0; p->charset=65001;
    if(policy)memset(policy,0,sizeof(*policy));
    net_set_ca_pem(CA_PEM,CA_PEM_LEN); net_set_cancel_check(cancel,ctx);
    for (hop=0; hop<=5; ++hop) {
        Reader r; Url u; net_err err; int result;
        PageResume tail;
        char request[2*TB_ADDRESS_LIMIT+1024], location[TB_ADDRESS_LIMIT+1]="";
        if (!parse_url(p->url,&u)) return fail(p,"Invalid HTTP address");
        p->charset=65001;
        int keep=css?1:article_image==ARTICLE_IMAGE_POOLED && u.tls?2:0;
        int document_gzip=!asset && !source && !package_path(p->url);
        if(resource_connection.conn &&
           (!keep || resource_connection.role!=keep || resource_connection.port!=u.port ||
            resource_connection.tls!=u.tls || _stricmp(resource_connection.host,u.host) ||
            !net_is_idle(resource_connection.conn)))
            tb_web_resource_end();
        sprintf(request,"GET %s HTTP/1.1\r\nHost: %s\r\nUser-Agent: TimeBridge/1\r\nAccept: %s\r\nAccept-Encoding: %s\r\nConnection: %s\r\n%s%s%s%s%s%s%s%s%s\r\n",u.path,u.authority,
                asset==3?"text/css":DOCUMENT_ACCEPT,
                css || document_gzip?"gzip, identity":"identity",keep?"keep-alive":"close",
                source?"X-TimeBridge-URL: ":"",source?source:"",source?"\r\n":"",version?"If-None-Match: ":"",version?version:"",version?"\r\n":"",
                css && css->origin?"Origin: ":"",css && css->origin?css->origin:"",css && css->origin?"\r\n":"");
        size_t request_bytes=strlen(request);
        for(;;){
            int reused=keep && resource_connection.conn;
            memset(&r,0,sizeof(r));r.start=GetTickCount();
            if(css){
                r.read_idle=CSS_READ_IDLE_MS;
                r.idle_timeout_message="Stylesheet response stalled";
            }else if(article_image){
                r.read_idle=IMAGE_READ_IDLE_MS;
                r.idle_timeout_message="Article image response stalled";
            }
#ifdef TB_NET_READ_TRACE
            int trace_image=(asset==2 || asset==4) && tb_debug_enabled();
            if(trace_image){
                char line[80];
                snprintf(line,sizeof(line),"IMG wire start tls=%u reused=%u",(unsigned)u.tls,(unsigned)reused);
                tb_debug_event(line);
            }
#endif
            if(reused){
                r.conn=resource_connection.conn;
                resource_connection.conn=NULL;
            }else{
                unsigned connect_ms=css?CSS_CONNECT_MS:15000u;
                r.conn=u.tls?net_connect_tls(u.host,u.port,connect_ms,&err):net_connect_tcp(u.host,u.port,connect_ms,&err);
            }
#ifdef TB_NET_READ_TRACE
            if(trace_image){
                char line[80];
                snprintf(line,sizeof(line),"IMG wire connection elapsed=%lu ms ok=%u",
                         (unsigned long)(GetTickCount()-r.start),(unsigned)(r.conn!=NULL));
                tb_debug_event(line);
            }
#endif
            if(!r.conn)return fail(p,net_last_detail());
#ifdef TB_AUTO_DEBUG
            if(progress && tb_debug_enabled()){
                char line[64];
                snprintf(line,sizeof(line),"NAV socket tls=%u rcvbuf=%u B",
                         (unsigned)u.tls,net_receive_buffer(r.conn));
                tb_debug_event(line);
            }
#endif
#ifdef TB_NET_READ_TRACE
            net_read_calls before;
            if(tb_debug_enabled())net_get_read_calls(r.conn,&before);
#endif
            if(document_gzip)memset(&tail,0,sizeof(tail));
            net_err sent=net_write(r.conn,request,request_bytes);
#ifdef TB_NET_READ_TRACE
            if(trace_image){
                char line[80];
                snprintf(line,sizeof(line),"IMG wire request elapsed=%lu ms ok=%u",
                         (unsigned long)(GetTickCount()-r.start),(unsigned)(sent==NET_OK));
                tb_debug_event(line);
            }
#endif
            result=sent==NET_OK?response(&r,p,location,asset,version!=NULL,progress,ctx,policy,css,keep,document_gzip,
                                        document_gzip?&tail:NULL):fail(p,net_last_detail());
#ifdef TB_NET_READ_TRACE
            if(trace_image){
                char line[96];
                snprintf(line,sizeof(line),"IMG wire response elapsed=%lu ms result=%d error=%d",
                         (unsigned long)(GetTickCount()-r.start),result,(int)r.error);
                tb_debug_event(line);
            }
            if(tb_debug_enabled() && (progress || keep || trace_image)){
                net_read_calls after;
                char line[124];
                net_get_read_calls(r.conn,&after);
                snprintf(line,sizeof(line),"NET receive role=%s selects=%lu recvs=%lu wouldblock=%lu response_started=%u reused=%u",
                         css?"CSS":trace_image?"IMG":"DOC",after.selects-before.selects,after.recvs-before.recvs,
                         after.would_block-before.would_block,r.received,(unsigned)reused);
                tb_debug_event(line);
            }
#endif
            if((result==1 || result==3) && r.reusable && (!cancel || !cancel(ctx))){
                resource_connection.conn=r.conn;
                strcpy(resource_connection.host,u.host);
                resource_connection.port=u.port;
                resource_connection.tls=u.tls;
                resource_connection.role=keep;
            }else net_close(r.conn);
            if(!result && document_gzip && tail.total && (!cancel || !cancel(ctx)))
                return resume_document(&r,&u,request,p,&tail,progress,ctx);
            /* A pooled socket can close or stall after the GET. Retry once
             * before any response bytes. The owning batch still sets the deadline. */
            if(!reused || result || r.received || (cancel && cancel(ctx)))break;
            if(sent==NET_OK && r.error!=NET_E_CLOSED &&
               !(article_image && r.error==NET_E_TIMEOUT))break;
            p->error[0]=0;
        }
        if (result!=2) return result;
        if((asset==2 || asset==4) && policy && redirect_url(&u,location,p->url))return 2;
        if (asset || source) return fail(p,"Unexpected service redirect");
        /* A Location without a fragment inherits the original one. It still
         * never reaches the request line: parse_url strips it from u.path. */
        const char *fragment=strchr(p->url,'#');
        if(fragment && !strchr(location,'#')){
            if(strlen(location)+strlen(fragment)>TB_ADDRESS_LIMIT)return fail(p,"Unsupported or oversized redirect URL");
            strcat(location,fragment);
        }
        if (!redirect_url(&u,location,p->url)) return fail(p,"Unsupported or oversized redirect URL");
        if(same_origin_only){
            Url redirected;
            if(!parse_url(p->url,&redirected) || !same_origin(&u,&redirected))
                return fail(p,"Search redirect left its origin");
        }
    }
    return fail(p,"Too many redirects");
}

int tb_web_fetch(TbWebPage *p,int (*cancel)(void *),void *ctx,TbDownloadProgress progress,int same_origin_only)
{
    image_payload_offset=0;
    return fetch(p,cancel,ctx,progress,0,NULL,NULL,NULL,NULL,0,same_origin_only);
}
int tb_web_asset(TbWebPage *p,int (*cancel)(void *),void *ctx)
{
    image_payload_offset=0;
    return fetch(p,cancel,ctx,NULL,1,NULL,NULL,NULL,NULL,0,0);
}

/* Only the configured converter receives the original address. */
int tb_web_convert(TbWebPage *p,const char *source,const char *version,int (*cancel)(void *))
{
    int result;
    if (!tb_web_url(source)) return 0;
    image_payload_offset=0;
    result=fetch(p,cancel,NULL,NULL,0,source,version,NULL,NULL,0,0);
    if (result==3) return 3;
    return result==1 && p->package;
}

/* Passive inline loads only: same scheme/host/effective port, no redirects. */
int tb_web_same_origin(const char *page,const char *url)
{
    Url a,b;
    return parse_url(page,&a) && parse_url(url,&b) && same_origin(&a,&b);
}
static int resource_key(const char *url,unsigned char key[TB_RESOURCE_KEY_SIZE])
{
    Url parsed;
    if(!parse_url(url,&parsed))return 0;
    char canonical[sizeof(parsed.path)+sizeof(parsed.host)+24];
    for(char *p=parsed.host;*p;++p)*p=(char)tolower((unsigned char)*p);
    sprintf(canonical,"%s://%s:%d%s",parsed.tls?"https":"http",parsed.host,parsed.port,parsed.path);
    return !tb_asset_sha256((const unsigned char *)canonical,strlen(canonical),key);
}

static int fetch_resource(TbWebPage *p,const char *page,int (*cancel)(void *),unsigned kind,
                          const CssTarget *target,const TbWebPage *image_doc,int small)
{
    if((cancel && cancel(NULL)) || !tb_web_same_origin(page,p->url))return 0;
    int css=kind==TB_RESOURCE_CSS;
    int asset=css?3:small?4:2;
    /* Only the already authorized same-origin article path opts in. */
    int image_pool=image_doc?ARTICLE_IMAGE_POOLED:0;
    unsigned char *body=css?(unsigned char *)target->body:image_payload+image_payload_offset;
    unsigned cap=css?target->cap:small?TB_SMALL_IMAGE_BYTES:image_payload_capacity();
    if(!css && cap>image_payload_capacity())cap=image_payload_capacity();
    unsigned char key[TB_RESOURCE_KEY_SIZE];
    if(!resource_key(p->url,key))return fetch(p,cancel,NULL,NULL,asset,NULL,NULL,NULL,target,image_pool,0)==1;
    TbResourceMeta meta;
    ResourcePolicy policy;
    int cached=tb_resource_read(kind,key,&meta,body,cap);
    int result=fetch(p,cancel,NULL,NULL,asset,NULL,cached?meta.etag:NULL,&policy,target,image_pool,0);
    if(cancel && cancel(NULL)){
        if(css || image_pool)tb_web_resource_end();
        return 0;
    }
    if(result==3){
        unsigned expected=css?8:meta.image==TB_IMG_JPEG?6:meta.image==TB_IMG_PNG?7:meta.image==TB_IMG_GIF?MEDIA_GIF:10;
        if(!policy.blocked && !strcmp(policy.etag,meta.etag) &&
           (!policy.type || (policy.type==expected && p->charset==meta.charset))){
            p->length=meta.length;
            p->charset=meta.charset;
            p->image=(int)meta.image;
            return 1;
        }
        if(css || image_pool)tb_web_resource_end();
        tb_resource_remove(kind,key);
        result=fetch(p,cancel,NULL,NULL,asset,NULL,NULL,&policy,target,image_pool,0);
        if(cancel && cancel(NULL)){
            if(css || image_pool)tb_web_resource_end();
            return 0;
        }
    }
    if(result==2 && image_doc){
        Url base,dest;
        /* One TLS redirect from a same-origin image. Recheck the document's
         * policy; never forward validators or store redirected bytes. */
        if(!parse_url(page,&base) || !base.tls || !parse_url(p->url,&dest) || !dest.tls ||
           image_doc->block_linked_css || (image_doc->css_policy_length &&
           !csp_allows_resource(image_doc->css_policy,&base,&dest,CSP_IMAGE)))return 0;
        if(cancel && cancel(NULL))return 0;
        return fetch(p,cancel,NULL,NULL,asset,NULL,NULL,NULL,NULL,ARTICLE_IMAGE_UNPOOLED,0)==1;
    }
    if(result==1 && policy.status==200 && !policy.blocked && policy.etag[0] && p->length){
        meta.length=p->length;
        meta.charset=p->charset;
        meta.image=(unsigned)p->image;
        strcpy(meta.etag,policy.etag);
        tb_resource_store(kind,key,&meta,body);
    }else if(cached && (policy.blocked || result==1 || policy.status==404 || policy.status==410)){
        tb_resource_remove(kind,key);
    }
    return result==1;
}

int tb_web_image_fetch(TbWebPage *p,const char *page,int (*cancel)(void *))
{
    image_payload_offset=0;
    return fetch_resource(p,page,cancel,TB_RESOURCE_IMAGE,NULL,NULL,0);
}

static int article_image_fetch(TbWebPage *p,const TbWebPage *doc,int (*cancel)(void *),int small)
{
    /* Keep the large HTML's terminating NUL intact for a later range parse. */
    image_payload_offset=doc && doc->large_text?doc->length+1u:0;
    if(!image_payload_capacity() || (doc && doc->large_text && image_payload[doc->length]))return 0;
    if(!tb_web_allows_article_image(doc,p->url) || (cancel && cancel(NULL)))return 0;
    /* Display only: no forwarding credentials, disk cache or further redirects. */
    int result=!tb_web_same_origin(doc->url,p->url)?
        fetch(p,cancel,NULL,NULL,small?4:2,NULL,NULL,NULL,NULL,ARTICLE_IMAGE_UNPOOLED,0)==1:
        fetch_resource(p,doc->url,cancel,TB_RESOURCE_IMAGE,NULL,doc,small);
    return doc && doc->large_text && image_payload[doc->length]?0:result;
}
int tb_web_article_image(TbWebPage *p,const TbWebPage *doc,int (*cancel)(void *))
{ return article_image_fetch(p,doc,cancel,0); }
int tb_web_article_image_small(TbWebPage *p,const TbWebPage *doc,int (*cancel)(void *))
{ return article_image_fetch(p,doc,cancel,1); }

/* Strip fragments and literal dot segments. Preserve query and empty segments. */
int tb_web_css_url(const TbWebPage *page,const char *parent,const char *ref,char *out,int *local)
{
    char resolved[TB_ADDRESS_LIMIT+1];Url base,target;
    if(!*ref || *ref=='#' || !parse_url(page->url,&base))return 0;
    /* An import uses the stylesheet URL for resolution, but the document
     * origin and policy for authorization. No foreign parent or child. */
    const Url *relative=&base;
    if(parent){
        if(!parse_url(parent,&target) || !same_origin(&base,&target))return 0;
        relative=&target;
    }
    if(!redirect_url(relative,ref,resolved) || !parse_url(resolved,&target))return 0;
    *local=same_origin(&base,&target);
    if((parent && !*local) || !css_origin_allowed(page,&base,&target))return 0;
    document_path(target.path);
    const char *scheme=target.tls?"https://":"http://";
    const char *authority=*local?base.authority:target.authority;
    if(strlen(scheme)+strlen(authority)+strlen(target.path)>TB_ADDRESS_LIMIT)return 0;
    strcpy(out,scheme);strcat(out,authority);strcat(out,target.path);return 1;
}
int tb_web_css_fetch(TbWebPage *p,const TbWebPage *page,int anonymous,int (*cancel)(void *),char *storage,unsigned cap)
{
    if(!storage || !cap || cap>TB_CSS_RESOURCE_BYTES)return 0;
    Url base,endpoint;
    if(!parse_url(page->url,&base) || !parse_url(p->url,&endpoint))return 0;
    CssTarget target={storage,cap,NULL};
    if(same_origin(&base,&endpoint))return fetch_resource(p,page->url,cancel,TB_RESOURCE_CSS,&target,NULL,0);
    if(!base.tls || !endpoint.tls || (cancel && cancel(NULL)))return 0;
    char origin[sizeof(base.authority)+9];
    if(anonymous){
        /* Explicit crossorigin requests use anonymous CORS. Ordinary link
         * stylesheets are display-only passive loads and do not need ACAO. */
        for(char *c=base.host;*c;++c)*c=(char)tolower((unsigned char)*c);
        if(base.port==443)sprintf(origin,"https://%s",base.host);
        else sprintf(origin,"https://%s:%d",base.host,base.port);
        target.origin=origin;
    }
    int result=fetch(p,cancel,NULL,NULL,3,NULL,NULL,NULL,&target,0,0);
    return result==1 && (!cancel || !cancel(NULL));
}

