#include "web_view.h"
#include "html_entity.h"
#include "search_panel.h"
#include "local_js.h"
#include "web_scroll.h"
#include "reader_break.h"
#include "reader_symbols.h"
#include "flow_layout.h"
#include "web.h"
#include "article.h"
#include "../src/image.h"
#include "package.h"
#include "../src/progress_bar.h"
#include "geometric_ui.h"
#include "ui_font/ui_font.h"
#include <ctype.h>

#define FLOW_TIMER_MS 32u
#define FLOW_TIMER_CHUNKS 4u
#define FLOW_STATUS_MS 100u
#define FLOW_ETA_MIN_MS 200u
#include <stdio.h>
#include <string.h>

/* A single worker owns the transport, TLS state and response buffers. A tab
 * switch replaces the pending URL. A cancelled worker never publishes text. */
static HANDLE worker,ws_ack;
static HWND viewer, links, owner,home_panel;
static TbHome home;
static int home_image;
#define LINK_LIMIT TB_WEB_DISCLOSURE_ACTION
static char target_pool[65536];
static const char *targets[LINK_LIMIT];
static unsigned target_used;
static int store_target(unsigned index,const char *url)
{
    size_t n=strlen(url)+1;
    if(n>sizeof(target_pool)-target_used)return 0;
    targets[index]=memcpy(target_pool+target_used,url,n);target_used+=(unsigned)n;return 1;
}
static unsigned link_count;
static volatile LONG cancelled, received;
static LONG last_received;
static int requested_line, menu_open, packaged;
static int initial_fragment,seek_fragment,published_fragment;
int tb_web_packaged(void) { return packaged; }
static char pending[TB_ADDRESS_LIMIT+1], status[96];
static TbWebPage response_page;
static int loading;
static unsigned pending_document,worker_document;
/* The body and CSS arenas belong to one parsed response. History copies
 * carry its identity so they can only replay the response still in memory. */
static unsigned source_document,article_source;
static int pending_reuse,worker_reuse,range_reset;
static int pending_search,worker_search;
static unsigned pending_range,pending_stamp,worker_range,worker_stamp,article_stamp;
static TbWebPage live_page;
static char live_endpoint[TB_ADDRESS_LIMIT+1], live_source[TB_ADDRESS_LIMIT+1], live_version[67];
static unsigned live_seconds, retry_seconds;
static DWORD last_check;
static int polling, live_changed, live_stale;
int tb_web_live_state(void) { return live_seconds ? (live_stale ? -1 : 1) : 0; }
int tb_web_take_patch(void) { int changed=live_changed; live_changed=0; return changed; }
int tb_web_loading(void) { return loading; }
const char *tb_web_download_status(void) { return loading && last_received ? status : NULL; }

/* Publish counts and ETA together. Each page has at most 64 slots.
 * Low byte is FETCH, LAYOUT, or ASSETS + total. High word is tenths. */
static int stop(void *arg);
static volatile LONG progress_word;
static DWORD loading_since, asset_since;
static LONG displayed_word;
static unsigned displayed_motion;
static DWORD body_since;
static unsigned body_percent;
static TbEtaState body_eta;
static int has_download_sample;
static TbEtaState asset_eta;
/* Footer updates stay on the UI thread. Totals are native text units, which
 * are already known when layout starts, and are sampled only while pending. */
static struct {
    DWORD started,last_update;
    unsigned baseline,last,samples;
    uint32_t eta;
} layout_status;

static void publish_phase(unsigned phase)
{
    InterlockedExchange(&progress_word,(LONG)(0xffff0000u | phase));
}

static void asset_progress(unsigned ready,unsigned total,int cached)
{
    uint32_t tenths=0xffffu;
    if (!ready) {
        asset_since=GetTickCount();
        has_download_sample=0;
        tb_eta_reset(&asset_eta);
    } else {
        DWORD elapsed=GetTickCount()-asset_since;
        if (!cached) has_download_sample=1;
        if (has_download_sample && elapsed>=200 && ready<total) {
            uint32_t ms=tb_eta_update_limited(&asset_eta,elapsed,ready*1000u/total,TB_ETA_RISE_LIMIT_DEFAULT);
            tenths=ms/100u;
            if (!tenths) tenths=1;
            if (tenths>65534u) tenths=65534u;
        }
    }
    InterlockedExchange(&progress_word,(LONG)((tenths<<16) | (ready<<8) | (TB_LOAD_ASSETS+total)));
}

static void begin_layout_status(void)
{
    layout_status.started=layout_status.last_update=GetTickCount();
    layout_status.baseline=layout_status.last=tb_flow_permille();
    layout_status.samples=0;
    layout_status.eta=TB_ETA_UNKNOWN;
}

int tb_web_layout_status(unsigned *percent,uint32_t *eta)
{
    if(!tb_flow_pending())return 0;
    DWORD now=GetTickCount(),elapsed=now-layout_status.started;
    if(elapsed<FLOW_STATUS_MS)return 0;
    if(now-layout_status.last_update>=FLOW_STATUS_MS){
        unsigned progress=tb_flow_permille();
        layout_status.last_update=now;
        if(progress>layout_status.last){
            ++layout_status.samples;
            layout_status.last=progress;
        }
        if(layout_status.samples>=2 && elapsed>=FLOW_ETA_MIN_MS && progress>layout_status.baseline){
            unsigned completed=(progress-layout_status.baseline)*1000u/(1000u-layout_status.baseline);
            uint32_t remaining=tb_eta_sample(elapsed,completed);
            if(remaining!=TB_ETA_UNKNOWN && remaining<50u)remaining=50u;
            layout_status.eta=remaining;
        }
    }
    *percent=layout_status.last/10u;
    *eta=layout_status.eta;
    return 1;
}

int tb_web_progress(TbLoadProgress *out)
{
    uint32_t word,kind;
    if (!loading || stop(NULL) || GetTickCount()-loading_since<300u) return 0;
    word=(uint32_t)InterlockedCompareExchange(&progress_word,0,0);
    kind=word & 255u;
    out->motion=(GetTickCount()-loading_since)/200u % 32u;
    out->bar_only=(LONG)word==displayed_word;
    if (out->bar_only && (kind>=TB_LOAD_BYTES || out->motion==displayed_motion)) return 0;
    displayed_motion=out->motion; displayed_word=(LONG)word;
    out->phase=kind<TB_LOAD_ASSETS ? kind : TB_LOAD_ASSETS;
    out->total=kind==TB_LOAD_BYTES ? 100 : kind<TB_LOAD_ASSETS ? 0 : kind-TB_LOAD_ASSETS;
    out->ready=(word>>8)&255u;
    out->eta=(word>>16)==65535u ? TB_ETA_UNKNOWN : (word>>16)*100u;
    return 1;
}

static int converter_endpoint(char *endpoint)
{
    char path[MAX_PATH], *name;
    DWORD n=GetEnvironmentVariableA("TIMEBRIDGE_RENDER_URL",endpoint,TB_ADDRESS_LIMIT+1);
    if (n) return n<=TB_ADDRESS_LIMIT && tb_web_url(endpoint);
    n=GetModuleFileNameA(NULL,path,sizeof(path));
    if (!n || n>=sizeof(path) || !(name=strrchr(path,'\\')) ||
        (size_t)(name-path)+sizeof("\\timebridge.ini")>sizeof(path)) return 0;
    strcpy(name+1,"timebridge.ini");
    { char mode[16];
      GetPrivateProfileStringA("Prerender","Mode","",mode,sizeof(mode),path);
      if (!_stricmp(mode,"Local")) return 0;
    }
    n=GetPrivateProfileStringA("Prerender","Endpoint","",endpoint,TB_ADDRESS_LIMIT+1,path);
    return n && n<TB_ADDRESS_LIMIT && tb_web_url(endpoint);
}
#define VIEW_LIMIT TB_BREAK_MAX
static char display[VIEW_LIMIT+1];
static WCHAR wide[VIEW_LIMIT+1];
static int stop(void *arg) { (void)arg; return InterlockedCompareExchange(&cancelled,0,0)!=0; }
#ifdef TB_AUTO_DEBUG
#include "auto_debug.h"
static DWORD nav_trace_start;
static unsigned nav_trace_bucket;
static void nav_trace(const char *stage,unsigned bytes,unsigned total)
{
    char line[96];
    unsigned long elapsed=GetTickCount()-nav_trace_start;
    snprintf(line,sizeof(line),"NAV %s elapsed=%lu ms bytes=%u total=%u",stage,elapsed,bytes,total);
    tb_debug_event(line);
}
#define NAV_TRACE(stage,n,total) do {if(tb_debug_enabled())nav_trace(stage,n,total);} while(0)
#else
#define NAV_TRACE(stage,n,total) ((void)0)
#endif
static void progress(void *arg,unsigned n,unsigned total)
{
    (void)arg;
    InterlockedExchange(&received,(LONG)n);
#ifdef TB_AUTO_DEBUG
    if(tb_debug_enabled() && (!n || (n>>18)>nav_trace_bucket)){
        nav_trace_bucket=n>>18;
        nav_trace(n?"body":"headers",n,total);
    }
#endif
    if(!n){body_since=GetTickCount();body_percent=101;tb_eta_reset(&body_eta);}
    if(total){
        unsigned pct=n*100u/total, tenths=65535u;
        if(pct==body_percent)return;
        body_percent=pct;
        DWORD elapsed=GetTickCount()-body_since;
        if(elapsed>=200 && n && n<total){
            unsigned permille=n*1000u/total;
            if(permille){
                unsigned ms=tb_eta_update_limited(&body_eta,elapsed,permille,TB_ETA_RISE_LIMIT_DEFAULT);
                tenths=ms/100u;if(!tenths)tenths=1;if(tenths>65534u)tenths=65534u;
            }
        }
        InterlockedExchange(&progress_word,(LONG)((tenths<<16)|(pct<<8)|TB_LOAD_BYTES));
    }
}
/* Published on worker completion, detached before the next worker can write. */
static TbThumb thumbnail;
static unsigned char thumbnail_hash[32];
static int thumbnail_kind;
static uint32_t thumbnail_bg;
static char inline_url[TB_ADDRESS_LIMIT+1];
static int passive_ok;
static unsigned inline_offset, gap_byte, gap_wide;
int tb_asset_sha256(const unsigned char *,size_t,unsigned char [32]);
static int decode_image(const TbWebPage *p)
{
    unsigned char hash[32]; uint32_t bg=tb_ui_background();
    if (tb_asset_sha256(tb_web_image_bytes(),p->length,hash)) return 0;
    if (thumbnail.w && thumbnail_kind==p->image && bg==thumbnail_bg && !memcmp(hash,thumbnail_hash,32)) return 1;
    if (!tb_image_decode(p->image,tb_web_image_bytes(),p->length,bg,&thumbnail,stop,NULL)) return 0;
    memcpy(thumbnail_hash,hash,32); thumbnail_bg=bg; thumbnail_kind=p->image;
    return 1;
}
/* These buffers belong to the serial download worker until it publishes code 6.
 * Navigation detaches all picture pointers before the next download starts. */
static TbArticle article;
/* Captured on the UI thread only when starting a worker, not when replacing
 * its pending navigation. The worker then owns this geometry until publication. */
static RECT reader_base,column_rect;
static int reader_unicode;
static int page_wide;
static int column_changed;
static TbFlowBand flow_bands[TB_ART_BANDS];
static TbFlowSurface flow_surfaces[TB_ART_SURFACES];
static unsigned flow_surface_count;
static unsigned flow_count;
static unsigned flow_inset_count,flow_tab_count;
static TbFlowInset flow_insets[TB_ART_MARKS];
static TbFlowTab flow_tabs[TB_FLOW_TABS];
static TbBlockMargin flow_margins[TB_ART_MARGINS];
static unsigned flow_margin_count,flow_axis_count;
static TbBlockMargin flow_axes[TB_FLEX_PAIRS];
/* Source paint nodes remain immutable for Back and narrow/wide reproject. */
static TbPadPaint flow_pad_paint[TB_ART_PAD_PAINT];
/* Only the serial worker touches these. Keep failures too, so a repeated link
 * never retries inside the same navigation. A repeated success is applied again
 * at its proper place in the cascade without issuing another GET. */
#define CSS_URL_BYTES (4u*(TB_ADDRESS_LIMIT+1u))
#define CSS_WAIT_MS 8000u
#define CSS_TAIL_RESERVE_MS 2000u
#define CSS_RESERVE_MIN_LEFT_MS 3000u
static DWORD css_wait_limit;
static DWORD stylesheet_wait_limit(void)
{
    char path[MAX_PATH],*slash;
    DWORD n=GetModuleFileNameA(NULL,path,sizeof(path));
    if(!n || n>=sizeof(path) || !(slash=strrchr(path,'\\')) ||
       (size_t)(slash-path)+sizeof("\\timebridge.ini")>sizeof(path))return CSS_WAIT_MS;
    strcpy(slash+1,"timebridge.ini");
    UINT seconds=GetPrivateProfileIntA("Prerender","CssWaitSeconds",8,path);
    return seconds>=8 && seconds<=30?seconds*1000u:CSS_WAIT_MS;
}
static struct {unsigned short offset;unsigned char anonymous;TbCssSource source;} css_files[TB_CSS_FETCHES];
static char css_urls[CSS_URL_BYTES];
static char css_pool[TB_CSS_BYTES+1];
static unsigned css_count,css_url_used,css_used,css_received;
static DWORD css_fetch_started,css_wait_used,css_fetch_budget;
static int css_fetch_expired;

#ifdef TB_WIN98_DIAGNOSTIC
void tb_win98_trace(const char *stage);
#endif
#if defined(TB_WIN98_DIAGNOSTIC) || defined(TB_AUTO_DEBUG)
/* Keep the resource name, never query strings, fragments or the full address. */
static void trace_resource(const char *kind,const char *url,const char *status,unsigned bytes,const DWORD *times)
{
    const char *end=url+strcspn(url,"?#"),*name=end;
    while(name>url && name[-1]!='/')--name;
    char line[220];
    int n=snprintf(line,sizeof(line),"%s %.*s: %.*s (%u bytes)",kind,(int)(end-name>72?72:end-name),name,times?80:96,status,bytes);
    if(times && n>0 && (size_t)n<sizeof(line))
        snprintf(line+n,sizeof(line)-(size_t)n," wait=%lu/%lu/%lu ms",
                 (unsigned long)times[0],(unsigned long)times[1],(unsigned long)times[2]);
#ifdef TB_WIN98_DIAGNOSTIC
    tb_win98_trace(line);
#endif
#ifdef TB_AUTO_DEBUG
    if(tb_debug_enabled())tb_debug_event(line);
#endif
}
#ifdef TB_WIN98_DIAGNOSTIC
#define RESOURCE_TRACE(k,u,s,b) trace_resource(k,u,s,b,NULL)
#else
#define RESOURCE_TRACE(k,u,s,b) do {if(tb_debug_enabled())trace_resource(k,u,s,b,NULL);} while(0)
#endif
#else
#define RESOURCE_TRACE(k,u,s,b) ((void)0)
#endif
#ifdef TB_WIN98_DIAGNOSTIC
static void trace_css(unsigned index,DWORD started,const char *status,unsigned bytes)
{
    char line[168];
    snprintf(line,sizeof(line),"CSS %u, fetch %lu ms, total fetch %lu ms, %u bytes, %.85s",index,
             (unsigned long)(GetTickCount()-started),(unsigned long)css_wait_used,bytes,status);
    tb_win98_trace(line);
}
#endif

static int stop_css(void *arg)
{
    if(stop(arg))return 1;
    if(GetTickCount()-css_fetch_started>=css_fetch_budget)css_fetch_expired=1;
    return css_fetch_expired;
}

/* Foreign passive and anonymous links can receive different representations.
 * A passive response must never satisfy a later CORS-enabled link. */
static unsigned find_sheet(const char *url,int anonymous)
{
    unsigned i=0;
    while(i<css_count && (css_files[i].anonymous!=anonymous ||
          strcmp(css_urls+css_files[i].offset,url)))++i;
    return i;
}

static TbCssSource reuse_sheet(void *ctx,const char *parent,const char *ref,int anonymous,int more_external)
{
    char url[TB_ADDRESS_LIMIT+1];
    (void)more_external;
    int local;
    if(!stop(NULL) && tb_web_css_url(ctx,parent,ref,url,&local)){
        unsigned index=find_sheet(url,!local && anonymous);
        if(index<css_count)return css_files[index].source;
    }
    return (TbCssSource){0};
}

static TbCssSource load_sheet(void *ctx,const char *parent,const char *ref,int anonymous,int more_external)
{
    TbWebPage *page=ctx;
    char url[TB_ADDRESS_LIMIT+1];
    const TbCssSource empty={0};
    int local;
    if(stop(NULL) || !tb_web_css_url(page,parent,ref,url,&local))return empty;
    anonymous=!local && anonymous;
    unsigned index=find_sheet(url,anonymous);
    if(index<css_count)return css_files[index].source;
    if(css_count==TB_CSS_FETCHES || css_received==TB_CSS_BYTES)return empty;
    size_t url_bytes=strlen(url)+1;
    if(url_bytes>sizeof(css_urls)-css_url_used)return empty;
    if(!css_count){css_wait_used=0;css_wait_limit=stylesheet_wait_limit();}
    if(css_wait_used>=css_wait_limit){RESOURCE_TRACE("CSS",url,"wait budget exhausted",0);return empty;}

    ++css_count;
    css_files[index].offset=(unsigned short)css_url_used;
    css_files[index].anonymous=(unsigned char)anonymous;
    memcpy(css_urls+css_url_used,url,url_bytes);
    css_url_used+=(unsigned)url_bytes;
    css_files[index].source=empty;
    strcpy(live_page.url,url);
    unsigned cap=TB_CSS_BYTES-css_received;
    if(cap>TB_CSS_RESOURCE_BYTES)cap=TB_CSS_RESOURCE_BYTES;
    char *storage=css_pool+css_used;
    /* Preserve a small tail of the same shared budget for a later link.
     * The final link, or a batch already low on time, can use all remaining
     * time. This is separate from the per-read idle wakeup in web.c. */
    DWORD left=css_wait_limit-css_wait_used;
    css_fetch_budget=left;
    if(more_external && left>=CSS_RESERVE_MIN_LEFT_MS){
        DWORD reserve=left/3;
        css_fetch_budget-=reserve<CSS_TAIL_RESERVE_MS?reserve:CSS_TAIL_RESERVE_MS;
    }
    /* Parsing the previous sheet is local work, not part of the shared fetch budget. */
    css_fetch_expired=0;
    css_fetch_started=GetTickCount();
    int fetched=tb_web_css_fetch(&live_page,page,anonymous,stop_css,storage,cap);
    DWORD elapsed=GetTickCount()-css_fetch_started;
    css_wait_used+=elapsed<left?elapsed:left;
#if defined(TB_WIN98_DIAGNOSTIC) || defined(TB_AUTO_DEBUG)
    const char *result=fetched?"OK":css_fetch_expired?
        (css_fetch_budget<left?"stylesheet time slice exhausted":"shared stylesheet wait budget exhausted"):live_page.error;
#ifdef TB_WIN98_DIAGNOSTIC
    trace_css(index+1,css_fetch_started,result,live_page.length);
#endif
#ifdef TB_AUTO_DEBUG
    if(tb_debug_enabled()){
        const DWORD times[]={elapsed,css_wait_used,css_fetch_budget};
        trace_resource("CSS",url,result,live_page.length,times);
    }
#else
    RESOURCE_TRACE("CSS",url,result,live_page.length);
#endif
#endif
    if(!fetched)return empty;
    if(live_page.no_history)page->no_history=1;
    unsigned original=live_page.length;
    css_received+=original;
    if(memchr(storage,0,original))return empty;
    unsigned bom=original>=3 && !memcmp(storage,"\xef\xbb\xbf",3)?3:0;
    size_t compact=tb_css_clean(storage,storage+bom,original-bom);
    css_used+=(unsigned)compact;
    css_files[index].source=(TbCssSource){storage,compact,local?css_urls+css_files[index].offset:NULL};
    return css_files[index].source;
}
static TbThumb article_pics[TB_ART_PICS];
static TbImageView article_views[TB_ART_IMAGE_VIEWS];
static unsigned char article_view_pool[TB_ART_IMAGE_VIEWS];
/* Deferred images append to unused tails of the existing picture surfaces.
 * The worker writes only to pixels outside all published views. */
#define LATE_PICTURE_TEXT (16u*1024u)
#define LATE_PICTURE_ROWS 256
#define LATE_PICTURE_EDGE 160u
#define LATE_PICTURE_MS 10000u
#define LATE_PICTURE_TOTAL_MS 20000u
static struct {
    unsigned char waiting[TB_ART_MARKS];
    unsigned used,attempts,mark,pool;
    TbImageView view;
    int armed,job,ready,dirty;
    TbImageFit fit;
    uint32_t matte;
    DWORD started,spent;
} late_picture;
/* The same view order is used by history_transfer() to rebuild packed tails. */
static unsigned picture_tail(unsigned views,unsigned need,unsigned *offset)
{
    const unsigned capacity=TB_THUMB_W*TB_THUMB_H;
    unsigned filled[TB_ART_PICS]={0};
    for(unsigned i=0;i<views;++i)
        filled[article_view_pool[i]]+=article_views[i].w*article_views[i].h;
    for(unsigned pool=0;pool<TB_ART_PICS;++pool){
        if(need>capacity-filled[pool])continue;
        *offset=filled[pool];
        return pool;
    }
    return TB_ART_PICS;
}
static int picture_slot[TB_ART_MARKS], jumps[LINK_LIMIT];
static unsigned mark_index[TB_ART_MARKS];
static TbFlowImage flow_images[TB_ART_IMAGE_VIEWS];
static unsigned flow_image_count;
static TbFlowFloat flow_floats[TB_ART_FLOATS];
static unsigned flow_float_count;
struct Bounds {int x,w;};
static struct Bounds article_box[TB_ART_BOXES+1];
static unsigned char article_lane[TB_ART_BANDS];
static unsigned short article_inner[TB_ART_BANDS];
#define TB_AXIS_INNER 0x8000u
/* One-based first and last band; a nested axis has the high bit on first
 * and is closed by the nested scheduler instead of a last-band event. */
static unsigned short article_axis_band[TB_FLEX_PAIRS],article_axis_end[TB_FLEX_PAIRS];
static unsigned short article_gap[TB_ART_BANDS],article_center[TB_ART_BANDS];
#define TB_FLEX_MEASURE_BYTES 4096
/* Worker-owned scratch. A UTF-8 span cannot expand beyond its byte length
 * when decoded to UTF-16 or converted to CP936. */
static WCHAR flex_wide[TB_FLEX_MEASURE_BYTES];
/* Only the display copy is encoded for the Chinese ANSI EDIT. Never change
 * UTF-8 link targets, cache keys or the source article. */
static int reader_decode(const char *src,int n,WCHAR *dst,int cap,int unicode)
{
    if(unicode || GetACP()!=936 || !ui_font_face() || strcmp(ui_font_face(),"TimeBridge Reader"))
        return MultiByteToWideChar(CP_UTF8,0,src,n,dst,cap);
    return tb_reader_alias_utf8(src,n,dst,cap);
}
static char flex_ansi[TB_FLEX_MEASURE_BYTES];

/* Use the same single-glyph advances and punctuation boundaries as native
 * flow layout. The measuring DC and font copies belong to the worker. */
static int article_measure_range(unsigned first,unsigned last,unsigned begin,unsigned end,
                                 unsigned box,int width,int whole_line,const TbArticleMark *skip_image)
{
    /* Bound the optional preflight work per navigation candidate. */
    if(end<=begin || end-begin>(whole_line?TB_MULTI_BYTES:TB_FLEX_MEASURE_BYTES))return 0;
    for(unsigned i=0;i<article.count;++i){
        const TbArticleMark *mark=article.mark+i;
        if(mark!=skip_image && mark->kind==TB_ART_IMAGE && mark->offset>=begin &&
           (mark->offset<end || (!skip_image && mark->offset==end)))return 0;
    }
    for(unsigned i=0;i<article.table_rows;++i){
        const TbTableRow *row=article.table_row+i;
        if(row->begin<end && row->end>begin)return 0;
    }
    if(article.long_table.group && article.long_table.end>begin &&
       article.table_row[article.long_table.group-1].begin<end)return 0;
    for(unsigned i=0;i<article.runs;++i){
        const TbTextRun *run=article.run+i;
        if(run->begin<end && run->end>begin && (run->pad_left || run->pad_right))return 0;
    }
    for(unsigned i=first;i<last;++i){
        const char *word=article.text+article.band[i].offset;
        const char *limit=article.text+(i+1<last?article.band[i+1].offset:end);
        if(word<article.text+begin)word=article.text+begin;
        unsigned current=article.band[i].box;
        while(current && current!=box){
            const TbBox *nested=article.box+current-1;
            const TbColumn *style=&nested->value;
            if((style->width && (!whole_line || style->width!=TB_CSS_AUTO)) ||
               (style->max_width && (!whole_line || style->max_width!=TB_CSS_AUTO)) ||
               style->ml>(unsigned)whole_line || style->mr>(unsigned)whole_line ||
               style->pl>(unsigned)whole_line || style->pr>(unsigned)whole_line)return 0;
            current=nested->parent;
        }
        for(;word<limit;++word){
            unsigned char c=(unsigned char)*word;
            if((c<32 && c!='\r' && c!='\n') || c==127)return 0;
        }
    }

    LOGFONTA attributes;
    HFONT base=tb_ui_reader_font();
    if(!base || GetObjectA(base,sizeof(attributes),&attributes)!=sizeof(attributes))return 0;
    HDC dc=CreateCompatibleDC(NULL);
    if(!dc)return 0;
    HFONT font=NULL;
    HGDIOBJ original=NULL;
    unsigned last_size=0;
    unsigned keys[128]={0};
    int advances[128], longest=0;
    int unicode=reader_unicode;
    int cp936=GetACP()==936;
    unsigned reset=whole_line?TB_BREAK_SCAN_HARD:TB_BREAK_SCAN_BOUNDARY;
    for(unsigned i=first;i<last;++i){
        if(stop(NULL)){longest=-1;break;}
        const TbBand *band=article.band+i;
        if(band->font_size!=last_size){
            attributes.lfHeight=-(LONG)band->font_size;
            HFONT next=CreateFontIndirectA(&attributes);
            HGDIOBJ previous=next?SelectObject(dc,next):NULL;
            if(!previous || previous==HGDI_ERROR){
                if(next)DeleteObject(next);
                longest=-1;
                break;
            }
            if(font)DeleteObject(font);
            else original=previous;
            font=next;
            last_size=band->font_size;
            memset(keys,0,sizeof(keys));
        }
        unsigned limit=i+1<last?article.band[i+1].offset:end;
        unsigned start=band->offset<begin?begin:band->offset;
        if(start>=limit)continue;
        const char *source=article.text+start;
        int ascii=tb_article_ascii(source,limit-start);
        const char *after=article.text+limit;
        while(source<after){
            unsigned bytes=(unsigned)(after-source);
            if(!ascii && bytes>TB_FLEX_MEASURE_BYTES){
                /* Reuse the fixed conversion buffers. Back up to a hard
                 * break so no UTF-8 character or measured row is split. */
                bytes=TB_FLEX_MEASURE_BYTES;
                while(bytes && source[bytes-1]!='\n')--bytes;
                if(!bytes){longest=-1;goto done;}
            }
            int units=(int)bytes,wide_mode=0;
            const void *native=source;
            if(!ascii){
                if(!unicode && !cp936){longest=-1;goto done;}
                units=reader_decode(source,units,flex_wide,TB_FLEX_MEASURE_BYTES,unicode);
                if(!units){longest=-1;goto done;}
                if(unicode){native=flex_wide;wide_mode=1;}
                else{
                    BOOL replaced=FALSE;
                    units=WideCharToMultiByte(936,0,flex_wide,units,flex_ansi,TB_FLEX_MEASURE_BYTES,NULL,&replaced);
                    if(!units || replaced){longest=-1;goto done;}
                    native=flex_ansi;
                }
            }
            int previous=0, word_width=0;
            for(int offset=0;offset<units;){
                int start=offset;
                unsigned glyph;
                unsigned flags=tb_break_scan(native,&offset,units,wide_mode,&previous,&glyph);
                if(flags&TB_BREAK_SCAN_UNCLASSIFIED){longest=-1;goto done;}
                if(flags&reset)word_width=0;
                if(flags&TB_BREAK_SCAN_HARD)continue;
                unsigned slot=(glyph^(glyph>>7))&127u;
                if(keys[slot]!=glyph+1){
                    SIZE size;
                    int length=offset-start;
                    int ok=wide_mode?GetTextExtentPoint32W(dc,(const WCHAR *)native+start,length,&size):
                        GetTextExtentPoint32A(dc,(const char *)native+start,length,&size);
                    if(!ok){longest=-1;goto done;}
                    keys[slot]=glyph+1;
                    advances[slot]=size.cx;
                }
                word_width+=advances[slot];
                if(!(flags&TB_BREAK_SCAN_SPACE) && word_width>longest){
                    longest=word_width;
                    /* For multicol this is a fit probe: don't scan the rest of
                     * a candidate that already needs more than the track width. */
                    if(whole_line && longest>=width)goto done;
                }
            }
            source+=bytes;
            if(source<after && stop(NULL)){longest=-1;goto done;}
        }
    }
done:
    if(original)SelectObject(dc,original);
    if(font)DeleteObject(font);
    DeleteDC(dc);
    if(longest<0)return 0;
    unsigned specified=whole_line?0:article.box[box-1].value.width;
    if(specified && specified!=TB_CSS_AUTO){
        int cap=tb_css_pixels(specified,width);
        if(longest>cap)longest=cap;
    }
    /* A value above the container is sufficient to rule out two readable lanes. */
    return (longest>width?width:longest)+1;
}

static int article_text_measure(unsigned first,unsigned last,unsigned box,int width,int whole_line)
{
    unsigned end=last<article.bands?article.band[last].offset:article.len;
    return article_measure_range(first,last,article.band[first].offset,end,box,width,whole_line,NULL);
}

static int resolve_flex_item(const TbFlexPair *pair,unsigned item,int parent_width,TbFlexItem *resolved)
{
    *resolved=pair->flex[item];
    if(resolved->basis)return 1;
    unsigned intrinsic=pair->child_width[item];
    if(!intrinsic || intrinsic==TB_CSS_FLEX_UNSUPPORTED)
        return !pair->wrap && resolved->grow && !(pair->single_child_flex&(1u<<item));
    unsigned max=resolved->max_width;
    if(max && max!=TB_CSS_AUTO && tb_css_pixels(max,parent_width)+1<(int)intrinsic)return 0;
    resolved->basis=(unsigned short)intrinsic;
    /* A fixed child would overflow its lane if flex-shrink crossed this width. */
    if(tb_css_pixels(resolved->min_width,parent_width)+1<(int)intrinsic)
        resolved->min_width=(unsigned short)intrinsic;
    return 1;
}

static int article_two_flex_sizes(const TbFlexPair *pair,const TbFlexItem items[2],int width,int gap,
                                  int *left,int *right)
{
    if(!pair->parent_pair)return tb_css_flex_widths(items,width,gap,left,right);
    int result[2];
    if(!tb_css_flex_wrap_line(items,2,width,gap,result))return 0;
    *left=result[0];*right=result[1];
    return 1;
}

static int article_flex_widths(const TbFlexPair *pair,unsigned first,unsigned middle,unsigned last,
                               int width,int *left,int *right)
{
    TbFlexItem items[2];
    if(!resolve_flex_item(pair,0,width,items) || !resolve_flex_item(pair,1,width,items+1))return 0;
    unsigned margin[4]={
        tb_css_pixels(pair->margin_left[0],width),tb_css_pixels(pair->margin_right[0],width),
        tb_css_pixels(pair->margin_left[1],width),tb_css_pixels(pair->margin_right[1],width)};
    int gap=pair->gap+(int)margin[0]+(int)margin[1]+(int)margin[2]+(int)margin[3];
    if(gap>width)return 0;
    if(article_two_flex_sizes(pair,items,width,gap,left,right))return 1;
    unsigned pending=0;
    for(unsigned i=0;i<2;++i){
        if(!items[i].min_width || items[i].min_width==TB_CSS_AUTO){
            items[i].min_width=1;
            pending|=1u<<i;
        }
    }
    if(!pending || !article_two_flex_sizes(pair,items,width,gap,left,right))return 0;
    const unsigned boundary[3]={first,middle,last};
    for(unsigned i=0;i<2;++i)if(pending&(1u<<i)){
        int measured=article_text_measure(boundary[i],boundary[i+1],pair->item[i],width,0);
        if(!measured)return 0;
        if(items[i].max_width && items[i].max_width!=TB_CSS_AUTO){
            int cap=tb_css_pixels(items[i].max_width,width)+1;
            if(measured>cap)measured=cap;
        }
        items[i].min_width=(unsigned short)measured;
    }
    return article_two_flex_sizes(pair,items,width,gap,left,right);
}

/* Plan the full container before committing lane coordinates. This keeps
 * an unsupported line from partially replacing source-order fallback. */
static int article_wrap_lanes(const TbFlexPair *pair,unsigned short *root,struct Bounds *placed,int serial,
                              unsigned short *axis_band,unsigned short *axis_end)
{
    struct Bounds parent=article_box[article.box[pair->item[0]-1].parent];
    unsigned boundary[TB_FLEX_ITEMS+1], starts[TB_FLEX_ITEMS];
    int main_size[TB_FLEX_ITEMS], positions[TB_FLEX_ITEMS], sizes[TB_FLEX_ITEMS];
    TbFlexItem items[TB_FLEX_ITEMS];
    unsigned cross=0,fixed=pair->fixed_height;
    int reverse=pair->wrap==2,distribute=pair->cross_pack,packed=reverse || distribute;
    if(fixed && (fixed==TB_CSS_AUTO || serial || pair->begin>=pair->end))return 0;
    if(packed && (!fixed || pair->end-pair->begin>(int)TB_FLEX_PACK_UNITS))return 0;
    unsigned band=0;
    while(band<article.bands && root[article.band[band].box]!=pair->item[0])++band;
    for(unsigned t=0;t<pair->n;++t){
        unsigned box=pair->item[t];
        if(band==article.bands || root[article.band[band].box]!=box)return 0;
        boundary[t]=band;
        do{++band;}while(band<article.bands && root[article.band[band].box]==box);
        if(!resolve_flex_item(pair,t,parent.w,items+t))return 0;
        if(fixed && (!pair->child_width[t] || band!=boundary[t]+1 || article.band[boundary[t]].box!=box))return 0;
        if(!items[t].min_width || items[t].min_width==TB_CSS_AUTO){
            unsigned width=article.box[box-1].value.width;
            /* With a definite preferred width equal to the basis, the
             * automatic minimum cannot make the item wider for line packing. */
            if(width!=items[t].basis || tb_css_flex_hypothetical(items+t,parent.w)>parent.w){
                int measured=article_text_measure(boundary[t],band,box,parent.w,0);
                if(!measured)return 0;
                if(items[t].max_width && items[t].max_width!=TB_CSS_AUTO){
                    int cap=tb_css_pixels(items[t].max_width,parent.w)+1;
                    if(measured>cap)measured=cap;
                }
                items[t].min_width=(unsigned short)measured;
            }
        }
        const TbColumn *b=&article.box[box-1].value;
        if(!pair->flex[t].basis && (b->pl>1 || b->pr>1)){
            /* resolve_flex_item supplied the fixed child's content width. */
            unsigned padding=tb_css_pixels(b->pl,parent.w)+tb_css_pixels(b->pr,parent.w);
            if(items[t].basis+padding>=TB_CSS_PERCENT || items[t].min_width+padding>=TB_CSS_PERCENT)return 0;
            items[t].basis=(unsigned short)(items[t].basis+padding);
            items[t].min_width=(unsigned short)(items[t].min_width+padding);
        }
        main_size[t]=tb_css_flex_hypothetical(items+t,parent.w);
    }
    boundary[pair->n]=band;
    for(unsigned row=0;row<pair->n;){
        unsigned next=row+1;
        int used=main_size[row];
        while(next<pair->n && used+pair->gap+main_size[next]<=parent.w){
            if(next-row==TB_CSS_FLEX_LINE_ITEMS)return 0;
            used+=pair->gap+main_size[next++];
        }
        int lane_sizes[TB_CSS_FLEX_LINE_ITEMS];
        unsigned count=next-row;
        if(!tb_css_flex_wrap_line(items+row,count,parent.w,pair->gap,lane_sizes))return 0;
        unsigned row_cross=0;
        int content=(int)(count-1)*pair->gap;
        for(unsigned i=0;i<count;++i)content+=lane_sizes[i];
        int x=parent.x+(pair->justify==TB_ALIGN_CENTER?(parent.w-content)/2:0);
        for(unsigned t=row;t<next;++t){
            sizes[t]=lane_sizes[t-row];
            if(fixed){
                unsigned h=pair->child_width[t]-1u;
                if(h>row_cross)row_cross=h;
            }
            if((pair->single_child_flex&(1u<<t)) && sizes[t]+1!=items[t].basis)return 0;
            positions[t]=x;
            starts[t]=t-row;
            x+=sizes[t]+pair->gap;
            const TbColumn *b=&article.box[pair->item[t]-1].value;
            if(b->pl>1 || b->pr>1){
                int pl=tb_css_pixels(b->pl,parent.w),pr=tb_css_pixels(b->pr,parent.w);
                if((pair->flex[t].basis && (count!=1 || sizes[t]!=parent.w)) || sizes[t]-pl-pr<32)return 0;
                positions[t]+=pl;
                sizes[t]-=pl+pr;
            }
        }
        if(fixed)cross+=row_cross+(row?pair->row_gap:0);
        row=next;
    }
    /* Default stretch still needs an exact declared fit. Explicit spacing
     * also handles negative free space by keeping readable natural rows. */
    if(fixed && !distribute && cross!=fixed-1u)return 0;
    for(unsigned t=0;t<pair->n;++t){
        unsigned box=pair->item[t], first=boundary[t];
        placed[box]=(struct Bounds){positions[t],sizes[t]};
        root[box]=TB_ART_BOXES+1;
        if(serial)continue; /* One fitted child does not need a visual axis. */
        static const unsigned char first_lane[]={TB_FLOW_LEFT,TB_FLOW_RIGHT,TB_FLOW_THIRD};
        static const unsigned char next_lane[]={TB_FLOW_LEFT_MORE,TB_FLOW_RIGHT_MORE,TB_FLOW_THIRD_MORE};
        unsigned lane=starts[t];
        if(fixed)article_inner[first]=(unsigned short)(TB_FLOW_FIXED_ITEM|(pair->child_width[t]-1u));
        if(packed){
            if(!t)article_inner[first]|=TB_FLOW_PACK_FIRST|(distribute?TB_FLOW_PACK_DISTRIBUTE:0);
            if(t+1==pair->n)article_inner[first]|=TB_FLOW_PACK_LAST;
        }
        article_lane[first]=first_lane[lane];
        if(!lane)article_center[first]=0;
        if(!lane && t){article_lane[first]=TB_FLOW_WRAP_START;article_gap[first]=pair->row_gap;}
        if(!t && distribute){
            article_gap[first]=(unsigned short)(fixed-1u);
            article_center[first]=(unsigned short)(pair->cross_surface|(reverse?TB_FLOW_PACK_REVERSE:0)|
                                                   ((unsigned)distribute<<TB_FLOW_PACK_SHIFT));
        }
        for(unsigned j=first+1;j<boundary[t+1];++j)article_lane[j]=next_lane[lane];
    }
    if(!serial && pair->n>=2){*axis_band=(unsigned short)(boundary[0]+1);*axis_end=(unsigned short)band;}
    return 1;
}

/* Grid rows share the same track sizes. Keep source-ordered ranges for
 * selection and anchor lookup; a reversed pair only swaps track geometry. */
static int article_grid_lanes(const TbFlexPair *p,unsigned short *root,struct Bounds *placed,unsigned short *axis_band,unsigned short *axis_end)
{
    if(!p->n)return 0;
    struct Bounds parent=article_box[article.box[p->item[0]-1].parent];
    int widths[TB_CSS_FLEX_LINE_ITEMS],offsets[TB_CSS_FLEX_LINE_ITEMS];
    unsigned count=2;
    if(!(p->tracks>>16)){
        count=tb_css_grid_repeat(p->tracks,parent.w,p->gap,p->n,widths);
        if(!count || (count==3 && (p->grid_flags&TB_GRID_VCENTER)) ||
           (count!=2 && (p->grid_flags&TB_GRID_REVERSE)))return 0;
    }else if(p->n<2 || !tb_css_grid_widths(p->tracks,parent.w,p->gap,widths,widths+1))return 0;
    int used=0;
    for(unsigned t=0;t<count;++t){offsets[t]=used;used+=widths[t]+p->gap;}
    int x=parent.x+(p->justify==TB_ALIGN_CENTER?(parent.w-used+p->gap)/2:0);
    unsigned boundary[TB_FLEX_ITEMS+1],g=0,track=0;
    while(g<article.bands && root[article.band[g].box]!=p->item[0])++g;
    for(unsigned t=0;t<p->n;++t){
        unsigned item=p->item[t];
        if(g==article.bands || root[article.band[g].box]!=item)return 0;
        boundary[t]=g;
        do{++g;}while(g<article.bands && root[article.band[g].box]==item);
        unsigned physical=track^((p->grid_flags&TB_GRID_REVERSE)!=0);
        struct Bounds b={x+offsets[physical],widths[physical]};
        tb_css_column(&article.box[item-1].value,&b.x,&b.w);
        placed[item]=b;
        if(++track==count)track=0;
    }
    boundary[p->n]=g;
    *axis_band=(unsigned short)(boundary[0]+1);
    *axis_end=(unsigned short)g;
    static const unsigned char first_lane[]={TB_FLOW_LEFT,TB_FLOW_RIGHT,TB_FLOW_THIRD};
    static const unsigned char next_lane[]={TB_FLOW_LEFT_MORE,TB_FLOW_RIGHT_MORE,TB_FLOW_THIRD_MORE};
    track=0;
    for(unsigned t=0;t<p->n;++t){
        unsigned first=boundary[t];
        root[p->item[t]]=TB_ART_BOXES+1;
        article_lane[first]=!track && t?TB_FLOW_WRAP_START:first_lane[track];
        if(!track){
            article_gap[first]=t?p->row_gap:0;
            article_center[first]=count==2 && t+1<p->n?p->grid_flags&(TB_GRID_REVERSE|TB_GRID_VCENTER):0;
        }
        for(unsigned j=first+1;j<boundary[t+1];++j)article_lane[j]=next_lane[track];
        unsigned card=p->child_width[t];
        if(card && count>1 && (track || t+1<p->n)){
            unsigned tail=first+1;
            if(card>1){
                while(tail<boundary[t+1] && article.band[tail].offset<card-2u)++tail;
                if(tail<boundary[t+1] && article.band[tail].offset==card-2u)article_inner[tail]|=TB_FLOW_CARD_TAIL;
                else tail=boundary[t+1];
            }
            if(card==1 || tail<boundary[t+1]){
                unsigned surface=article.band[first].surface;
                while(surface && article.surface[surface-1].box!=(p->item[t]|TB_SURFACE_OWN_BOX))
                    surface=article.surface[surface-1].parent;
                article_inner[first]|=(unsigned short)(surface<<TB_FLOW_CARD_SHIFT);
            }
        }
        if(++track==count)track=0;
    }
    return 1;
}

/* Two static one-line items may use intrinsic widths. Commit only when
 * both full strings fit; no extra rows, buffers or work in the paint path. */
static int article_between_boxes(const TbFlexPair *p,unsigned first,unsigned middle,unsigned last,
                                 struct Bounds parent,struct Bounds *placed)
{
    if(middle!=first+1 || last!=middle+1 || p->single_child_flex ||
       (article.truncated && last==article.bands))return 0;
    unsigned bands[2]={first,middle};
    int margin[4],need[2],widths[2];
    TbFlexItem items[2];
    for(unsigned i=0;i<2;++i){
        unsigned box=p->item[i],band=bands[i];
        const TbColumn *style=&article.box[box-1].value;
        items[i]=p->flex[i];
        if(article.band[band].box!=box || style->pl>1 || style->pr>1)return 0;
        margin[2*i]=tb_css_pixels(p->margin_left[i],parent.w);
        margin[2*i+1]=tb_css_pixels(p->margin_right[i],parent.w);
    }
    int gap=p->gap+margin[0]+margin[1]+margin[2]+margin[3];
    if(gap+2>parent.w)return 0;
    for(unsigned i=0;i<2;++i){
        unsigned band=bands[i],begin=article.band[band].offset;
        unsigned end=band+1<article.bands?article.band[band+1].offset:article.len;
        /* A block separator is outside the measured text. Reject actual hard
         * breaks, tabs and overlong lines instead of publishing a clipped row. */
        unsigned next=end;
        while(end>begin && (article.text[end-1]=='\n' || article.text[end-1]=='\r'))--end;
        if(end==begin || end-begin>TB_FLOW_ROW_UNITS || memchr(article.text+begin,'\n',end-begin) ||
           memchr(article.text+begin,'\r',end-begin))return 0;
        /* Check image/table/inset events through the full band, including an
         * image placed at the line end, via the existing worker measurer. */
        int wanted=article_measure_range(band,band+1,begin,next,p->item[i],parent.w,1,NULL);
        if(wanted<=1 || wanted>parent.w)return 0;
        need[i]=wanted-1;
        if(!items[i].basis || items[i].basis==TB_CSS_AUTO)items[i].basis=(unsigned short)wanted;
        widths[i]=tb_css_flex_hypothetical(items+i,parent.w);
    }
    if(items[0].grow || items[1].grow || widths[0]+widths[1]+gap>parent.w){
        if(!tb_css_flex_wrap_line(items,2,parent.w,gap,widths))return 0;
    }
    if(widths[0]<need[0] || widths[1]<need[1] || widths[0]+widths[1]+gap>parent.w)return 0;
    unsigned left=(p->grid_flags&TB_GRID_REVERSE)?1u:0u,right=1u-left;
    placed[p->item[left]]=(struct Bounds){parent.x+margin[2*left],widths[left]};
    placed[p->item[right]]=(struct Bounds){parent.x+parent.w-margin[2*right+1]-widths[right],widths[right]};
    return 1;
}

/* A pair plans both item boxes before touching the active geometry. */
static int article_pair_boxes(const TbFlexPair *p,unsigned first,unsigned middle,unsigned last,
                              struct Bounds *placed)
{
    unsigned left=p->item[0],right=p->item[1];
    struct Bounds parent=article_box[article.box[left-1].parent];
    int left_w,right_w;
    if(p->justify==TB_JUSTIFY_BETWEEN)return article_between_boxes(p,first,middle,last,parent,placed);
    if(p->tracks){
        if(!(p->tracks>>16)){
            int widths[TB_CSS_FLEX_LINE_ITEMS];
            if(tb_css_grid_repeat(p->tracks,parent.w,p->gap,p->n,widths)!=2)return 0;
            left_w=widths[0];right_w=widths[1];
        }else if(!tb_css_grid_widths(p->tracks,parent.w,p->gap,&left_w,&right_w))return 0;
        placed[left]=(struct Bounds){parent.x,left_w};
        placed[right]=(struct Bounds){parent.x+left_w+p->gap,right_w};
        tb_css_column(&article.box[left-1].value,&placed[left].x,&placed[left].w);
        tb_css_column(&article.box[right-1].value,&placed[right].x,&placed[right].w);
    }else{
        const TbColumn *a=&article.box[left-1].value,*b=&article.box[right-1].value;
        unsigned left_pad=(a->pl>1 || a->pr>1),right_pad=(b->pl>1 || b->pr>1);
        int lp=0,rp=0,li=0,ri=0;
        if(!p->wrap && (left_pad || right_pad) && !p->links){
            unsigned stretch=right_pad?1:0;
            const TbFlexItem *fill=p->flex+stretch,*fixed=p->flex+(1-stretch);
            if((left_pad && right_pad) || !fill->grow || !fill->shrink || fill->basis!=1 ||
               fill->min_width!=1 || (fill->max_width && fill->max_width!=TB_CSS_AUTO) ||
               fixed->grow || fixed->basis<=1 || fixed->basis==TB_CSS_AUTO)return 0;
            lp=(int)tb_css_pixels(a->pl,parent.w);li=lp+(int)tb_css_pixels(a->pr,parent.w);
            rp=(int)tb_css_pixels(b->pl,parent.w);ri=rp+(int)tb_css_pixels(b->pr,parent.w);
        }
        if(!article_flex_widths(p,first,middle,last,parent.w,&left_w,&right_w) ||
           left_w-li<32 || right_w-ri<32)return 0;
        if(((p->single_child_flex&1u) && left_w+1!=p->child_width[0]) ||
           ((p->single_child_flex&2u) && right_w+1!=p->child_width[1]))return 0;
        unsigned first_item=(p->grid_flags&TB_GRID_REVERSE)?1u:0u,second_item=1u-first_item;
        int start=tb_css_pixels(p->margin_left[first_item],parent.w);
        int gap=tb_css_pixels(p->margin_right[first_item],parent.w)+p->gap+
                tb_css_pixels(p->margin_left[second_item],parent.w);
        if(p->parent_pair && p->justify==TB_ALIGN_CENTER)
            start+=(parent.w-left_w-right_w-gap-start-tb_css_pixels(p->margin_right[second_item],parent.w))/2;
        if(first_item){
            placed[right]=(struct Bounds){parent.x+start+rp,right_w-ri};
            placed[left]=(struct Bounds){parent.x+start+right_w+gap+lp,left_w-li};
        }else{
            placed[left]=(struct Bounds){parent.x+start+lp,left_w-li};
            placed[right]=(struct Bounds){parent.x+start+left_w+gap+rp,right_w-ri};
        }
    }
    return 1;
}

static void commit_article_pair(const unsigned short *root,const struct Bounds *placed)
{
    for(unsigned i=1;i<=article.boxes;++i){
        unsigned owner=root[i];
        if(owner==TB_ART_BOXES+1)article_box[i]=placed[i];
        else if(owner && root[owner]==TB_ART_BOXES+1){
            struct Bounds *b=article_box+i;
            *b=article_box[article.box[i-1].parent];
            tb_css_column(&article.box[i-1].value,&b->x,&b->w);
        }
    }
}

static int article_pair_span(const unsigned short *root,unsigned left,unsigned right,
                             unsigned *first,unsigned *middle,unsigned *last)
{
    unsigned n=article.bands,a=0,b,c;
    while(a<n && root[article.band[a].box]!=left)++a;
    if(a==n)return 0;
    b=a+1;
    while(b<n && root[article.band[b].box]==left)++b;
    if(b==n || root[article.band[b].box]!=right)return 0;
    c=b+1;
    while(c<n && root[article.band[c].box]==right)++c;
    *first=a;*middle=b;*last=c;
    return 1;
}

/* A full-row item in a wrapping container does not consume a visual lane
 * if block fallback already gives it exactly the same bounds. No intrinsic
 * measuring, box mutation or extra visual pass is needed for these wrappers. */
static int article_full_rows(const TbFlexPair *p)
{
    if(!p->wrap || p->disabled || !p->n || p->fixed_height || p->gap==TB_CSS_AUTO ||
       (p->n>1 && p->row_gap))return 0;
    for(unsigned i=0;i<p->n;++i){
        const TbBox *box=article.box+p->item[i]-1;
        const TbColumn *b=&box->value;
        struct Bounds parent=article_box[box->parent],item=article_box[p->item[i]];
        const TbFlexItem *flex=p->flex+i;
        int pl=tb_css_pixels(b->pl,parent.w),pr=tb_css_pixels(b->pr,parent.w);
        if(!(p->full_items&(1u<<i)) || b->ml>1 || b->mr>1 ||
           item.x!=parent.x+pl || item.w!=parent.w-pl-pr || item.w<32)return 0;
        int fills_row_basis=tb_css_flex_hypothetical(flex,parent.w)==parent.w;
        int resulting_width;
        if((p->n>1 && !fills_row_basis) || !tb_css_flex_wrap_line(flex,1,parent.w,0,&resulting_width) ||
           resulting_width!=parent.w)return 0;
    }
    return 1;
}

/* The parser provides at most eight direct floated item boxes. Use a
 * single band per item; nested/style-changing content keeps source order. */
static void article_menu(const TbFlexPair *p)
{
    if(p->n<2)return;
    for(unsigned j=0;j+p->n<=article.bands;++j){
        unsigned t=0;
        while(t<p->n && article.band[j+t].box==p->item[t])++t;
        if(t!=p->n)continue;
        if(j+t<article.bands && article.band[j+t].box==p->item[t-1])return;
        for(t=0;t<p->n;++t)article_lane[j+t]=(unsigned char)(t==0?TB_FLOW_MENU_FIRST:
            t+1!=p->n?TB_FLOW_MENU_NEXT:p->menu_right?TB_FLOW_MENU_RIGHT:TB_FLOW_MENU_END);
        return;
    }
}

static void article_lanes(void)
{
    unsigned short root[TB_ART_BOXES+1]={0};
    struct Bounds placed[TB_ART_BOXES+1];
    unsigned n=article.bands;
    int changed=0;
    unsigned char committed[TB_FLEX_PAIRS]={0},inner_used[TB_FLEX_PAIRS]={0};
    unsigned char wrapper[TB_FLEX_PAIRS]={0},outer_axis[TB_FLEX_PAIRS]={0},serial[TB_FLEX_PAIRS]={0};
    /* Axes occur in source preorder. Store the nearest ancestor that still
     * consumes a visual lane, even through a chain of full-row wrappers. */
    memset(article_lane,0,n*sizeof(*article_lane));
    memset(article_inner,0,n*sizeof(*article_inner));
    memset(article_axis_band,0,sizeof(article_axis_band));
    memset(article_axis_end,0,sizeof(article_axis_end));
    if(!article.pairs || article.band_overflow)return;
    for(unsigned k=0;k<article.pairs;++k){const TbFlexPair *p=article.pair+k;
        if(p->parent_pair){
            unsigned parent=p->parent_pair-1;
            wrapper[parent]=1;
            const TbFlexPair *outer=article.pair+parent;
            if(outer->wrap && outer->n==1 && p->justify==TB_JUSTIFY_BETWEEN && p->n==2 && !p->disabled)
                serial[parent]=1;
        }
    }
    for(unsigned k=0;k<article.pairs;++k){const TbFlexPair *p=article.pair+k;
        unsigned parent=p->parent_pair;
        if(parent && wrapper[parent-1])parent=outer_axis[parent-1];
        outer_axis[k]=(unsigned char)parent;
        wrapper[k]=(unsigned char)(wrapper[k] && !parent && article_full_rows(p));
        if(p->menu || p->disabled || p->gap==TB_CSS_AUTO || wrapper[k] || parent)continue;
        for(unsigned t=0;t<p->n;++t)root[p->item[t]]=p->item[t];
    }
    for(unsigned i=1;i<=article.boxes;++i)if(!root[i])root[i]=root[article.box[i-1].parent];
    for(unsigned k=0;k<article.pairs;++k){const TbFlexPair *p=article.pair+k;
        if(p->disabled || p->gap==TB_CSS_AUTO || wrapper[k] || outer_axis[k])continue;
        if(p->menu){article_menu(p);continue;}
        if(p->tracks){
            if(article_grid_lanes(p,root,placed,article_axis_band+k,article_axis_end+k))changed=committed[k]=1;
            continue;
        }
        if(p->wrap){
            if(p->n && article_wrap_lanes(p,root,placed,serial[k],article_axis_band+k,article_axis_end+k)){
                changed=1;
                if(serial[k])committed[k]=1;
            }
            continue;
        }
        if(p->justify!=TB_JUSTIFY_BETWEEN && p->n==3 && p->links==3){for(unsigned j=0;j+2<n;++j){
            if(article.band[j].box!=p->item[0] || article.band[j+1].box!=p->item[1] || article.band[j+2].box!=p->item[2])continue;
            if(j+3<n && root[article.band[j+3].box]==p->item[2])break;
            for(unsigned t=0;t<3;++t){article_lane[j+t]=(unsigned char)(TB_FLOW_LABEL_FIRST+t);article_gap[j+t]=p->gap;article_center[j+t]=p->justify==TB_ALIGN_CENTER;}break;}continue;}
        if(p->n!=2 || (p->links && p->justify!=TB_JUSTIFY_BETWEEN))continue;
        unsigned left=p->item[0],right=p->item[1],first,middle,last;
        if(!article_pair_span(root,left,right,&first,&middle,&last) ||
           !article_pair_boxes(p,first,middle,last,placed))continue;
        article_center[first]=(unsigned short)(p->grid_flags&TB_GRID_REVERSE);
        for(unsigned j=first;j<middle;++j)article_lane[j]=j==first?TB_FLOW_LEFT:TB_FLOW_LEFT_MORE;
        for(unsigned j=middle;j<last;++j)article_lane[j]=j==middle?TB_FLOW_RIGHT:TB_FLOW_RIGHT_MORE;
        /* Mark only committed lane roots; unplaced candidates keep block geometry. */
        root[left]=root[right]=TB_ART_BOXES+1;
        article_axis_band[k]=(unsigned short)(first+1);
        article_axis_end[k]=(unsigned short)last;
        changed=committed[k]=1;
    }
    if(!changed)return;
    commit_article_pair(root,placed);
    for(unsigned k=0;k<article.pairs;++k){const TbFlexPair *p=article.pair+k;
        if(!outer_axis[k] || p->disabled || p->gap==TB_CSS_AUTO || p->n!=2 ||
           (p->links && p->justify!=TB_JUSTIFY_BETWEEN) || p->wrap)continue;
        unsigned parent=outer_axis[k]-1;
        if(outer_axis[parent] || !committed[parent] || (inner_used[parent] && !serial[parent]))continue;
        if(((p->grid_flags|article.pair[parent].grid_flags)&(TB_GRID_REVERSE|TB_GRID_VCENTER)) ||
           (article.pair[parent].tracks && article.pair[parent].n!=2))continue;
        unsigned left=p->item[0],right=p->item[1],first,middle,last;
        unsigned short inner_root[TB_ART_BOXES+1]={0};
        inner_root[left]=(unsigned short)left;inner_root[right]=(unsigned short)right;
        for(unsigned i=left+1;i<=article.boxes;++i)
            if(!inner_root[i])inner_root[i]=inner_root[article.box[i-1].parent];
        if(!article_pair_span(inner_root,left,right,&first,&middle,&last))continue;
        if(serial[parent]){
            /* The wrapper supplied the child's horizontal bounds, but that
             * one child need not consume a vertical lane of its own. */
            if(p->justify!=TB_JUSTIFY_BETWEEN || article_lane[first] || article_lane[middle] ||
               !article_pair_boxes(p,first,middle,last,placed))continue;
            article_center[first]=0;
            article_lane[first]=TB_FLOW_LEFT;
            article_lane[middle]=TB_FLOW_RIGHT;
            article_axis_band[k]=(unsigned short)(first+1);
            article_axis_end[k]=(unsigned short)last;
            inner_root[left]=inner_root[right]=TB_ART_BOXES+1;
            commit_article_pair(inner_root,placed);
            continue;
        }
        unsigned lane=article_lane[first],more=lane==TB_FLOW_LEFT || lane==TB_FLOW_LEFT_MORE?
            TB_FLOW_LEFT_MORE:TB_FLOW_RIGHT_MORE;
        if(!lane || (lane!=more && lane!=TB_FLOW_LEFT && lane!=TB_FLOW_RIGHT))continue;
        unsigned j=first+1;
        while(j<last && article_lane[j]==more)++j;
        if(j!=last || !article_pair_boxes(p,first,middle,last,placed))continue;
        for(j=first;j<middle;++j)article_inner[j]|=j==first?TB_FLOW_INNER_FIRST:TB_FLOW_INNER_LEFT;
        for(;j<last;++j)article_inner[j]|=TB_FLOW_INNER_RIGHT;
        inner_root[left]=inner_root[right]=TB_ART_BOXES+1;
        commit_article_pair(inner_root,placed);
        inner_used[parent]=1;
        article_axis_band[k]=(unsigned short)(TB_AXIS_INNER|(first+1));
    }
}
/* Bit 7 is planner-only: geometry lives in the existing gap/center slots.
 * Strip it before publishing the ordinary flow lanes and their cache key. */
#define MULTICOL_LANE 128u
static unsigned multicol_tracks(const TbMulticol *m,unsigned width)
{
    unsigned n=m->width?(width+m->gap)/(m->width+m->gap):m->count;
    return m->count && n>m->count?m->count:n;
}
static void article_multicol(void)
{
    if(article.band_overflow || article.truncated)return;
    for(unsigned k=0;k<article.multicol;++k){
        const TbMulticol *m=article.multi+k;
#ifdef TB_AUTO_DEBUG
        TB_DEBUG_LOG("multicol-candidate","items=%u box=%u end=%u width=%u count=%u gap=%u",m->n,m->box,m->end,m->width,m->count,m->gap);
#endif
        if(m->n<2 || stop(NULL))continue;
        struct Bounds bounds=article_box[m->box],list=article_box[m->list_box];
        unsigned gap=m->gap,tracks=multicol_tracks(m,(unsigned)bounds.w);
        int inset=list.x-bounds.x,padding=bounds.w-list.w;
        if(inset<0 || padding<inset)continue;
#ifdef TB_AUTO_DEBUG
        TB_DEBUG_LOG("multicol-tracks","container=%d tracks=%u",bounds.w,tracks);
#endif
        if(tracks<2 || tracks>TB_MULTI_LANES || (tracks-1)*gap>=(unsigned)bounds.w)continue;
        unsigned available=(unsigned)bounds.w-(tracks-1)*gap,width=available/tracks;
        if(width<(unsigned)padding+32)continue;
        unsigned usable=width-(unsigned)padding;
        unsigned first=0,last;
        while(first<article.bands && article.band[first].offset<m->first)++first;
        if(first==article.bands || article.band[first].offset!=m->first)continue;
        const TbBand *initial=article.band+first;
        for(last=first;last<article.bands && article.band[last].offset<m->end;++last){
            const TbBand *b=article.band+last;
            struct Bounds v=article_box[b->box];
            if(article_lane[last] || article_inner[last] || v.x!=list.x || v.w!=list.w || b->font_size!=initial->font_size ||
               b->line_height!=initial->line_height || b->surface!=initial->surface || b->align!=initial->align ||
               (last!=first && article.text[b->offset-1]!='\n'))break;
        }
#ifdef TB_AUTO_DEBUG
        TB_DEBUG_LOG("multicol-span","bands=%u..%u end=%u first-box=%u",first,last,last<article.bands?article.band[last].offset:article.len,initial->box);
#endif
        if((last<article.bands?article.band[last].offset:article.len)!=m->end)continue;
        int measured=article_text_measure(first,last,m->list_box,(int)usable+1,1);
#ifdef TB_AUTO_DEBUG
        TB_DEBUG_LOG("multicol-measure","items=%u bytes=%u measured=%d limit=%u",m->n,(unsigned)(m->end-m->first),measured,usable);
#endif
        if(!measured || measured>(int)usable+1)continue;
        unsigned take=(m->n+tracks-1)/tracks,cut[TB_MULTI_LANES+1]={first};
        unsigned lanes=(m->n+take-1)/take,n;
        cut[lanes]=last;
        for(n=1;n<lanes;++n){
            unsigned i=cut[n-1]+1,at=tracks==2?m->cut2:m->cut3[n-1];
            while(i<last && article.band[i].offset<at)++i;
            if(i==last || article.band[i].offset!=at)break;
            cut[n]=i;
        }
        if(n!=lanes)continue;
        static const unsigned char starts[]={TB_FLOW_LEFT,TB_FLOW_RIGHT,TB_FLOW_THIRD};
        static const unsigned char more[]={TB_FLOW_LEFT_MORE,TB_FLOW_RIGHT_MORE,TB_FLOW_THIRD_MORE};
        for(n=0;n<lanes;++n){
            unsigned x=(unsigned)(bounds.x+inset)+n*(width+gap);
            unsigned w=(n+1==tracks?available-(tracks-1)*width:width)-(unsigned)padding;
            for(unsigned i=cut[n];i<cut[n+1];++i){
                article_lane[i]=(unsigned char)(MULTICOL_LANE|(i==cut[n]?starts[n]:more[n]));
                article_gap[i]=(unsigned short)x;article_center[i]=(unsigned short)w;
            }
        }
    }
}
static int natural_grid_tracks(const TbPaintGrid *grid,int available,int tracks[3]);
static int article_paint_grids(unsigned bands);

static void article_geometry(int width)
{
    article_box[0]=(struct Bounds){reader_base.left,width};
    unsigned short tail[TB_PAINT_GRIDS];
    unsigned tails=0,next=0;
    for(unsigned i=0;i<article.paint_grids;++i)
        if(article.paint_grid[i].tail_box)tail[tails++]=(unsigned short)i;
    if(tails && !article_paint_grids(article.bands))tails=0;
    for(unsigned i=0;i<article.boxes && !article.band_overflow;++i){
        struct Bounds *bounds=article_box+i+1;
        *bounds=article_box[article.box[i].parent];
        tb_css_column(&article.box[i].value,&bounds->x,&bounds->w);
        if(next<tails && article.paint_grid[tail[next]].tail_box==i+1){
            const TbPaintGrid *outer=article.paint_grid+tail[next++];
            unsigned margin=0;
            while(margin<article.margins && article.margin[margin].at<outer->at)++margin;
            int tracks[3];
            if((margin==article.margins || article.margin[margin].at>=outer->end) &&
               natural_grid_tracks(outer,bounds->w,tracks)){
                if(outer->tail_right)bounds->x+=tracks[0]+outer->width;
                bounds->w=tracks[outer->tail_right];
            }
        }
    }
    article_lanes();
    if(article.multicol)article_multicol();
}

static void prepare_article_tables(int full_width,const int *full_boxes);
static int widen_for_content(int width,const int *full_boxes);

static unsigned media_peer_index(const TbPaintGrid *grid)
{
    return grid->tail_peer==TB_GRID_PEER_FIRST?0:grid->tail_peer?grid->n-1u:grid->n;
}

static int natural_grid_tracks(const TbPaintGrid *grid,int available,int tracks[3])
{
    if(grid->mode==TB_PAINT_GRID_MEDIA){
        unsigned picture_col=grid->track[0]?0:1;
        int width=grid->track[picture_col];
        tracks[picture_col]=width;
        tracks[1u-picture_col]=available-grid->width-width;
        tracks[2]=0;
        for(unsigned i=0;i<grid->n;++i){
            const TbPaintItem *item=grid->item+i;
            if(i==media_peer_index(grid))continue;
            unsigned col=(item->row-1u)%3u;
            if(item->zero!=4 && tracks[col]<32+(item->width&255)+(item->width>>8))return 0;
        }
        return 1;
    }
    int free=available-2*grid->width-grid->track[0]-grid->track[1]-grid->track[2];
    if(free<0)return 0;
    for(unsigned i=0;i<3;++i){
        tracks[i]=grid->track[i]?grid->track[i]:free;
        if(tracks[i]<32)return 0;
    }
    for(unsigned i=0;i<grid->n;++i){
        const TbPaintItem *item=grid->item+i;
        unsigned col=(item->row-1u)%3u,span=item->zero&3u;
        int width=(int)span*grid->width;
        for(unsigned k=0;k<=span;++k)width+=tracks[col+k];
        if(width<32+(item->width&255)+(item->width>>8))return 0;
    }
    return 1;
}

/* The real track count can exceed the number of visible items. Keep three
 * occupancy words and pack each result into a byte: row * 32 + column. */
#define GRID_REPEAT_COLS 32u
#define GRID_REPEAT_UNPLACED 255u
typedef struct { unsigned short x,w; unsigned char slot; } TbRepeatCell;
#define REPEAT_AUTO_LINE 127
static int repeat_line_index(unsigned line,unsigned repetitions)
{
    if(!line || line>=TB_REPEAT_LINE_SPAN)return REPEAT_AUTO_LINE;
    if(line>=TB_REPEAT_LINE_NEGATIVE)return (int)repetitions-(int)(line-TB_REPEAT_LINE_NEGATIVE);
    return (int)line-1;
}

static unsigned repeat_prefix(unsigned column,unsigned before,unsigned explicit_cols,
                              unsigned implicit,unsigned track,unsigned flexible_space)
{
    if(!implicit && !flexible_space)return column*track;
    if(column<=before)return column*implicit;
    unsigned explicit_index=column-before;
    unsigned implicit_width=before*implicit;
    if(explicit_index>explicit_cols)
        return implicit_width+(explicit_index-explicit_cols)*implicit+
            (flexible_space?flexible_space:explicit_cols*track);
    if(flexible_space)
        return implicit_width+(flexible_space*explicit_index+explicit_cols/2u)/explicit_cols;
    return implicit_width+explicit_index*track;
}

/* Rank counts only retained columns. The two sides of an interior line
 * resolve to opposite sides of the gutter. The outer lines have no gutter. */
static unsigned repeat_rank(uint32_t columns,unsigned line)
{
    if(line<GRID_REPEAT_COLS)columns&=(UINT32_C(1)<<line)-1u;
    unsigned rank=0;
    for(;columns;columns&=columns-1u)++rank;
    return rank;
}

static int repeat_plan(const TbPaintGrid *grid,int available,TbRepeatCell plan[TB_PAINT_GRID_CELLS])
{
    unsigned track=grid->track[0]?grid->track[0]:1u,gap=grid->width;
    if(available<(int)track)return 0;
    unsigned explicit_cols=((unsigned)available+gap)/(track+gap);
    if(explicit_cols>GRID_REPEAT_COLS)return 0;
    unsigned implicit=grid->track[2],largest_auto_span=1;
    int left=0,right=(int)explicit_cols;
    signed char starts[TB_PAINT_GRID_CELLS];
    unsigned char spans[TB_PAINT_GRID_CELLS];
    for(unsigned i=0;i<grid->n;++i){
        unsigned lines=tb_repeat_item_lines(&grid->item[i]);
        unsigned first=lines&127u,last=lines>>7;
        if(grid->item[i].margin_bottom==TB_REPEAT_PAINT_OVERLAY){
            starts[i]=REPEAT_AUTO_LINE;
            spans[i]=0;
            continue;
        }
        int start=repeat_line_index(first,explicit_cols),end=repeat_line_index(last,explicit_cols);
        unsigned span=1;
        if(start!=REPEAT_AUTO_LINE && end!=REPEAT_AUTO_LINE){
            if(end<start){int swap=start;start=end;end=swap;}
            if(end!=start)span=(unsigned)(end-start);
        }else if(start!=REPEAT_AUTO_LINE){
            if(last>=TB_REPEAT_LINE_SPAN)span=last-TB_REPEAT_LINE_SPAN+1u;
        }else if(end!=REPEAT_AUTO_LINE){
            if(first>=TB_REPEAT_LINE_SPAN)span=first-TB_REPEAT_LINE_SPAN+1u;
            start=end-(int)span;
        }else if(first>=TB_REPEAT_LINE_SPAN || last>=TB_REPEAT_LINE_SPAN){
            span=(first>=TB_REPEAT_LINE_SPAN?first:last)-TB_REPEAT_LINE_SPAN+1u;
        }
        if(span>GRID_REPEAT_COLS)return 0;
        starts[i]=(signed char)start;
        spans[i]=(unsigned char)span;
        if(start==REPEAT_AUTO_LINE){
            if(span>largest_auto_span)largest_auto_span=span;
        }else{
            if(start<left)left=start;
            if(start+(int)span>right)right=start+(int)span;
        }
    }
    if(right-left<(int)largest_auto_span)right=left+(int)largest_auto_span;
    unsigned count=(unsigned)(right-left);
    if(count>GRID_REPEAT_COLS || (!implicit && count!=explicit_cols))return 0;
    unsigned before=(unsigned)-left,after=count-before-explicit_cols;
    unsigned uncollapsed_count=count;
    uint32_t occupied=UINT32_MAX;
    uint32_t used[TB_PAINT_GRID_ROWS]={0};
    unsigned char cells[TB_PAINT_GRID_CELLS];
    memset(cells,GRID_REPEAT_UNPLACED,grid->n);
    for(unsigned i=0;i<grid->n;++i){
        unsigned row=grid->item[i].row&3u;
        if(row && starts[i]!=REPEAT_AUTO_LINE){
            --row;
            unsigned col=(unsigned)(starts[i]-left),span=spans[i];
            uint32_t mask=(UINT32_MAX>>(GRID_REPEAT_COLS-span))<<col;
            if(used[row]&mask)return 0;
            used[row]|=mask;
            cells[i]=(unsigned char)(row*GRID_REPEAT_COLS+col);
        }
    }
    unsigned next_col[TB_PAINT_GRID_ROWS]={0};
    for(unsigned i=0;i<grid->n;++i){
        const TbPaintItem *item=&grid->item[i];
        unsigned item_row=item->row&3u;
        if(!spans[i] || !item_row || cells[i]!=GRID_REPEAT_UNPLACED)continue;
        unsigned row=item_row-1u,span=spans[i],col=next_col[row];
        uint32_t mask=UINT32_MAX>>(GRID_REPEAT_COLS-span);
        while(col+span<=count && (used[row]&(mask<<col)))++col;
        if(col+span>count)return 0;
        used[row]|=mask<<col;
        cells[i]=(unsigned char)(row*GRID_REPEAT_COLS+col);
        next_col[row]=col+span;
    }
    unsigned row=0,col=0;
    for(unsigned i=0;i<grid->n;++i){
        if(!spans[i] || cells[i]!=GRID_REPEAT_UNPLACED)continue;
        int definite=starts[i]!=REPEAT_AUTO_LINE;
        unsigned span=spans[i];
        uint32_t mask=UINT32_MAX>>(GRID_REPEAT_COLS-span);
        if(definite){
            unsigned start=(unsigned)(starts[i]-left);
            if(start<col)++row;
            col=start;
        }
        for(;row<TB_PAINT_GRID_ROWS;++row){
            if(!definite)
                while(col+span<=count && (used[row]&(mask<<col)))++col;
            if(col+span<=count && !(used[row]&(mask<<col)))break;
            if(!definite)col=0;
        }
        if(row==TB_PAINT_GRID_ROWS)return 0;
        used[row]|=mask<<col;
        cells[i]=(unsigned char)(row*GRID_REPEAT_COLS+col);
    }
    unsigned parallel[TB_PAINT_GRID_ROWS]={0};
    for(unsigned i=0;i<grid->n;++i)if(spans[i] && ++parallel[cells[i]/GRID_REPEAT_COLS]>3)return 0;
    int elastic=(grid->track[1]&TB_PAINT_REPEAT_FLEX)!=0;
    if(grid->track[1]&TB_PAINT_REPEAT_FIT){
        /* Collapse only columns empty in every row after placement. Each
         * span has already marked all its columns, including its interior. */
        uint32_t explicit_mask=(UINT32_MAX>>(GRID_REPEAT_COLS-explicit_cols))<<before;
        uint32_t kept=(used[0]|used[1]|used[2])&explicit_mask;
        explicit_cols=0;
        for(uint32_t bits=kept;bits;bits&=bits-1u)++explicit_cols;
        occupied=kept|~explicit_mask; /* Implicit columns never collapse. */
        count=before+explicit_cols+after;
        for(unsigned i=0;i<grid->n;++i){
            if(!spans[i])continue;
            unsigned column=cells[i]%GRID_REPEAT_COLS;
            cells[i]=(unsigned char)(cells[i]-column+repeat_rank(occupied,column));
        }
    }
    unsigned fixed_space=(before+after)*implicit+(count-1u)*gap;
    if(fixed_space+explicit_cols*track>(unsigned)available)return 0;
    unsigned flexible_space=elastic && explicit_cols?(unsigned)available-fixed_space:0;
    for(unsigned i=0;i<grid->n;++i){
        const TbPaintItem *item=grid->item+i;
        if(!spans[i]){
            unsigned lines=tb_repeat_item_lines(item);
            unsigned repetitions=uncollapsed_count-before-after;
            int start=repeat_line_index(lines&127u,repetitions)-left;
            int end=repeat_line_index(lines>>7,repetitions)-left;
            if(start>=0 && end>=0 && start<=(int)uncollapsed_count && end<=(int)uncollapsed_count){
                if(start>end){int swap=start;start=end;end=swap;}
                if(start==end)end=REPEAT_AUTO_LINE;
            }
            unsigned x=0,right_edge=(unsigned)available;
            if(start>=0 && start<=(int)uncollapsed_count){
                unsigned rank=repeat_rank(occupied,(unsigned)start);
                x=repeat_prefix(rank,before,explicit_cols,implicit,track,flexible_space)+
                    (rank==count?rank-1u:rank)*gap;
            }
            if(end>=0 && end<=(int)uncollapsed_count){
                unsigned rank=repeat_rank(occupied,(unsigned)end);
                right_edge=repeat_prefix(rank,before,explicit_cols,implicit,track,flexible_space)+
                    (rank?rank-1u:0)*gap;
            }
            plan[i]=(TbRepeatCell){(unsigned short)x,(unsigned short)(right_edge>x?right_edge-x:0),0};
            continue;
        }
        unsigned row=cells[i]/GRID_REPEAT_COLS,column=cells[i]%GRID_REPEAT_COLS;
        unsigned end=column+spans[i];
        unsigned x=repeat_prefix(column,before,explicit_cols,implicit,track,flexible_space)+column*gap;
        unsigned right_edge=repeat_prefix(end,before,explicit_cols,implicit,track,flexible_space)+(end-1u)*gap;
        unsigned width=right_edge-x;
        if(item->begin!=item->end && width<32u+(item->width&255u)+(item->width>>8))return 0;
        unsigned slot=row*3u+1u;
        for(unsigned k=0;k<grid->n;++k)
            if(spans[k] && cells[k]/GRID_REPEAT_COLS==row && cells[k]<cells[i])++slot;
        plan[i]=(TbRepeatCell){(unsigned short)x,(unsigned short)width,(unsigned char)slot};
    }
    return 1;
}

static int article_paint_grids(unsigned bands)
{
    if(!article.paint_grids || (!bands && (article.len || article.band_overflow)) || article.truncated || article.pairs || article.figures ||
       article.table_rows || article.multicol || article.viewport_tail)return 0;
    unsigned extra=0;
    for(unsigned k=0;k<article.paint_grids;++k){
        const TbPaintGrid *grid=article.paint_grid+k;
        extra+=(grid->height && grid->mode!=TB_PAINT_GRID_REPEAT_ROWS?TB_PAINT_GRID_ROWS:grid->n)+2u;
    }
    return bands+extra<=TB_ART_BANDS;
}

/* Respect an author's definite box before fitting resources or measuring text.
 * Prefer the reading width for unconstrained grids that already fit it. */
static int widen_for_grid(const int *full_boxes)
{
    if(!article_paint_grids(article.band_overflow?0:article.bands))return 0;
    unsigned margin=0;
    for(unsigned i=0;i<article.paint_grids;++i){
        const TbPaintGrid *grid=article.paint_grid+i;
        if(grid->height || grid->mode==TB_PAINT_GRID_SINGLE ||
           (grid->mode!=TB_PAINT_GRID_REPEAT && grid->track[0] && grid->track[1] && grid->track[2]))continue;
        while(margin<article.margins && article.margin[margin].at<grid->at)++margin;
        if(margin<article.margins && article.margin[margin].at<grid->end)continue;
        unsigned box=grid->box;
        int nested=0;
        for(unsigned j=0;j<i;++j)if(article.paint_grid[j].tail_box==box){nested=1;break;}
        if(nested)continue;
        int narrow=article_box[box].w,full=full_boxes[box],tracks[3];
        if(full<=narrow)continue;
        const TbColumn *style=box?&article.box[box-1].value:NULL;
        int definite=style && ((style->width>1 && style->width<TB_CSS_PERCENT) ||
            (style->max_width>1 && style->max_width<TB_CSS_PERCENT));
        if(grid->mode==TB_PAINT_GRID_REPEAT){
            TbRepeatCell plan[TB_PAINT_GRID_CELLS];
            if((definite || !repeat_plan(grid,narrow,plan)) && repeat_plan(grid,full,plan))return 1;
        }else if(natural_grid_tracks(grid,full,tracks) && (definite || !natural_grid_tracks(grid,narrow,tracks)))return 1;
    }
    return 0;
}

/* The suffix is a scheduling hint, never a MIME check. Ignore query/fragment
 * strings, and for absolute or scheme-relative refs inspect only the path. */
static unsigned article_image_rank(const TbArticleMark *mark,int basis)
{
    if(mark->picture_flags&TB_PICTURE_NAV_LINK)return 2;
    int short_image=tb_css_pixels(mark->height,0),width=tb_css_pixels(mark->width,basis);
    if((short_image>0 && short_image<=32) ||
       ((mark->picture_flags&TB_PICTURE_NARROW_CELL) && width<=32 && short_image<=32))return 2;
    const char *src=mark->value;
    size_t n=strcspn(src,"?#"),authority=0;
    if(n>=8 && !_strnicmp(src,"https://",8))authority=8;
    else if(n>=7 && !_strnicmp(src,"http://",7))authority=7;
    else if(n>=2 && src[0]=='/' && src[1]=='/')authority=2;
    if(authority){
        const char *path=memchr(src+authority,'/',n-authority);
        if(path){n-=(size_t)(path-src);src=path;}
        else n=0;
    }
    int vector=(n>=4 && !_strnicmp(src+n-4,".svg",4)) || (n>=5 && !_strnicmp(src+n-5,".svgz",5));
    if(vector)return 2;
    int raster=(n>=4 && (!_strnicmp(src+n-4,".png",4) || !_strnicmp(src+n-4,".jpg",4))) ||
               (n>=5 && !_strnicmp(src+n-5,".jpeg",5));
    return raster || short_image>=64 || (!short_image && width>=128)?0:1;
}

static void prepare_intrinsic_figures(void);

static int media_image_width(const TbArticleMark *mark)
{
    for(unsigned i=0;i<article.paint_grids;++i){
        const TbPaintGrid *grid=article.paint_grid+i;
        if(grid->mode!=TB_PAINT_GRID_MEDIA || article.mark+grid->marks-1!=mark)continue;
        if(!article_paint_grids(article.band_overflow?0:article.bands))return 0;
        for(unsigned j=0;j<article.margins && article.margin[j].at<grid->end;++j)
            if(article.margin[j].at>=grid->at)return 0;
        int tracks[3];
        if(natural_grid_tracks(grid,article_box[grid->box].w,tracks))return tracks[grid->track[0]?0:1];
    }
    return 0;
}

static int article_image_fit(const TbArticleMark *m,int w,TbImageFit *fit,uint32_t *matte)
{
    int basis=article.band_overflow?w:article_box[m->box].w;
    int available=article.band_overflow || m->box || m->surface?basis:(page_wide?TB_UI_PAGE_W:TB_UI_READING_W);
    int media_width=media_image_width(m);
    if(media_width)basis=available=media_width;
    if(basis<=0)return 0;
    int width=tb_css_pixels(m->width,basis),height=tb_css_pixels(m->height,0);
    if((m->width && m->width!=TB_CSS_AUTO && !width) || m->height==1)return 0;
    if(m->max_width && m->max_width!=TB_CSS_AUTO){
        int maximum=tb_css_pixels(m->max_width,basis);
        if(maximum<available)available=maximum;
    }
    if(available<=0)return 0;
    unsigned limit=(unsigned)available<TB_THUMB_W?(unsigned)available:TB_THUMB_W;
    unsigned mode=TB_IMAGE_FIT_FILL;
    int definite=width>0 && height>0;
    if(definite){
        if(m->picture_flags&TB_PICTURE_COVER)mode=TB_IMAGE_FIT_COVER;
        else if(m->picture_flags&TB_PICTURE_CONTAIN)mode=TB_IMAGE_FIT_CONTAIN;
        else if(m->picture_flags&TB_PICTURE_NONE)mode=TB_IMAGE_FIT_NONE;
        else if(m->picture_flags&TB_PICTURE_SCALE_DOWN)mode=TB_IMAGE_FIT_SCALE_DOWN;
        if(mode!=TB_IMAGE_FIT_FILL && width>available)width=available;
    }
    uint32_t position=m->image_position,offset=m->image_position_offset;
    unsigned other_fit=m->picture_flags&(TB_PICTURE_COVER|TB_PICTURE_CONTAIN|TB_PICTURE_NONE|TB_PICTURE_SCALE_DOWN);
    if((!definite && other_fit) || position==TB_IMAGE_POSITION_CENTER)position=offset=0;
    else if(mode==TB_IMAGE_FIT_FILL && position){
        position=tb_image_fill_position(position,offset);
        offset=0;
    }
    *fit=(TbImageFit){(unsigned)width,(unsigned)height,limit,mode,position,offset};
    unsigned surface=m->surface;
    while(surface && article.surface[surface-1].invisible)surface=article.surface[surface-1].parent;
    *matte=!article.band_overflow && surface?article.surface[surface-1].color:tb_ui_background();
    return 1;
}
static int same_image_fit(TbImageFit a,TbImageFit b)
{ return a.width==b.width && a.height==b.height && a.limit==b.limit && a.mode==b.mode && a.position==b.position && a.position_offset==b.position_offset; }
static int gallery_fit(const TbArticleMark *m,int w,TbImageFit *fit,uint32_t *matte)
{
    return m->kind==TB_ART_IMAGE && !(m->picture_flags&TB_PICTURE_NAV_LINK) &&
        article_image_fit(m,w,fit,matte) && fit->width && fit->height && fit->width<=64 && fit->height<=64;
}
/* A sparse page may have author-sized thumbnails without explicit heights.
 * Require a real CSS ceiling; never shrink a full-sized picture just to pack it. */
#define RESPONSIVE_PICTURE_EDGE 96u
#define RESPONSIVE_PICTURE_TRIES 2u
static int responsive_picture_fit(const TbArticleMark *m,int w,TbImageFit *fit,uint32_t *matte)
{
    return m->kind==TB_ART_IMAGE && !(m->picture_flags&TB_PICTURE_NAV_LINK) &&
        m->max_width && m->max_width!=TB_CSS_AUTO && article_image_fit(m,w,fit,matte) &&
        fit->limit<=RESPONSIVE_PICTURE_EDGE && fit->height<=RESPONSIVE_PICTURE_EDGE;
}
#define ARTICLE_IMAGE_WAIT_MS 20000u
#define GALLERY_WAIT_MS 4000u
static DWORD article_images_started,gallery_started;
static int article_image_stop(void *ctx)
{ return stop(ctx) || GetTickCount()-article_images_started>=ARTICLE_IMAGE_WAIT_MS; }
static int gallery_stop(void *ctx)
{ return article_image_stop(ctx) || GetTickCount()-gallery_started>=GALLERY_WAIT_MS; }
static int responsive_picture_stop(void *ctx)
{ return article_image_stop(ctx) || GetTickCount()-gallery_started>=2000u; }
static void prepare_article_images(TbWebPage *page)
{
    unsigned attempts=0,used=0,visible=0;
#ifdef TB_IMAGE_TRACE_SUMMARY
    unsigned skip_surface=0,skip_policy=0,skip_request=0;
    /* Do not let a long gallery evict the actual fetch outcomes from the
     * fixed trace ring. Keep the first omitted resource of each kind and
     * count the rest; completion records all three counts. */
#define IMG_SKIP(counter,m,message) do{if(!(counter)++)RESOURCE_TRACE("IMG",(m)->value,message,0);}while(0)
#else
#define IMG_SKIP(counter,m,message) RESOURCE_TRACE("IMG",(m)->value,message,0)
#endif
    int narrow=reader_base.right-reader_base.left;
    int full=narrow+TB_UI_PAGE_W-TB_UI_READING_W;
    int widths[TB_ART_BOXES+1];widths[0]=full;
    page_wide=0;
    for(unsigned i=0;i<article.boxes && !article.band_overflow;++i){
        int left=0;
        widths[i+1]=widths[article.box[i].parent];
        tb_css_column(&article.box[i].value,&left,&widths[i+1]);
        if(article.page_box[i] && widths[i+1]>TB_UI_READING_W)page_wide=1;
    }
    article_geometry(page_wide?full:narrow);
    if(!page_wide && widen_for_grid(widths)){
        article_geometry(full);
        page_wide=1;
    }
    prepare_article_tables(full,widths);
    if(!page_wide && (article.table_rows || article.multicol))page_wide=widen_for_content(full,widths);
    int x=reader_base.left,w=page_wide?full:narrow;
    for(unsigned j=0;j<article.columns;++j)tb_css_column(&article.column[j],&x,&w);
    column_rect=reader_base;column_rect.left=x;column_rect.right=x+w;
    column_changed=(x!=reader_base.left || w!=narrow);
    TbImageFit decoded[TB_ART_IMAGE_VIEWS];
    unsigned decoded_mark[TB_ART_IMAGE_VIEWS];
    uint32_t decoded_matte[TB_ART_IMAGE_VIEWS];
    unsigned char rank[TB_ART_MARKS],attempted[TB_ART_MARKS]={0};
    const char *compressed_source=NULL;
    int images_allowed=article.passive;
    unsigned candidates=0;
    for(unsigned i=0;i<article.count;++i){
        picture_slot[i]=-1;
        if(article.mark[i].kind==TB_ART_IMAGE){rank[i]=0;++candidates;}
        else rank[i]=6;
    }
    int crowded=images_allowed && candidates>TB_ART_PICS;
    if(crowded)for(unsigned i=0;i<article.count;++i)if(!rank[i]){
        const TbArticleMark *mark=article.mark+i;
        rank[i]=(unsigned char)article_image_rank(mark,article.band_overflow?w:article_box[mark->box].w);
    }
    /* Stable buckets only affect which resources we try. Publication still
     * walks the original marks, so their layout and history stay in order.
     * Under pressure, fill one slot per source first; use spare slots for
     * copies in the same rank order without growing the request budget. */
    unsigned passes=crowded?3u:1u;
    int budget_expired=0;
    if(images_allowed && candidates)article_images_started=GetTickCount();
    for(unsigned pass=0;pass<passes && !budget_expired;++pass){
        for(unsigned i=0;i<article.count;++i){
            if(rank[i]!=pass)continue;
            if(stop(NULL)){tb_web_resource_end();return;}
            const TbArticleMark *m=article.mark+i;
            if(!images_allowed || !tb_web_resolve(page->url,m->value,live_page.url) || !tb_web_allows_article_image(page,live_page.url)){
                IMG_SKIP(skip_policy,m,"source or policy denied");continue;
            }
            TbImageFit fit;uint32_t matte;
            if(!article_image_fit(m,w,&fit,&matte))continue;
            if(article_image_stop(NULL)){budget_expired=1;break;}
            /* Deduplicate the decoded surface at its resolved size constraints. */
            int same_source=0;
            for(unsigned j=0;j<used;++j){
                TbImageFit old=decoded[j];
                int same_fit=same_image_fit(old,fit) && decoded_matte[j]==matte;
                if((!same_fit && (!crowded || pass>=3)) || strcmp(m->value,article.mark[decoded_mark[j]].value))continue;
                same_source=1;
                if(same_fit){
                    picture_slot[i]=(int)j;break;
                }
            }
            if(crowded && pass<3 && same_source){
                rank[i]=(unsigned char)(pass+3);
                passes=6;
                picture_slot[i]=-1;
                continue;
            }
            if (picture_slot[i]>=0) {
                ++visible;
                RESOURCE_TRACE("IMG",m->value,"reused decoded surface",0);
                continue;
            }
            /* The four full surfaces bound unique decoded images, not the
             * number of document references to an already-published view. */
            if(used>=TB_ART_PICS){IMG_SKIP(skip_surface,m,"surface budget exhausted");continue;}
            /* Consecutive variants can decode from the existing transport buffer. */
            if(!compressed_source || strcmp(compressed_source,m->value)){
                if(attempts>=TB_ART_PICS){IMG_SKIP(skip_request,m,"request budget exhausted");continue;}
                ++attempts;attempted[i]=1;
                compressed_source=NULL;
                RESOURCE_TRACE("IMG",m->value,"fetch start",0);
                if(!tb_web_article_image(&live_page,page,article_image_stop)){
                    RESOURCE_TRACE("IMG",m->value,live_page.error[0]?live_page.error:"redirect policy or cancellation",live_page.length);continue;
                }
                if(live_page.no_history)page->no_history=1;
                compressed_source=m->value;
            }
            if (tb_image_decode_fit(live_page.image,tb_web_image_bytes(),live_page.length,
                    matte,article_pics+used,fit,article_image_stop,NULL) && !article_image_stop(NULL)) {
                decoded_matte[used]=matte;
                decoded[used]=fit;
                decoded_mark[used]=i;
                TbThumb *t=article_pics+used;
                article_views[used]=(TbImageView){t->w,t->h,t->pixels};
                article_view_pool[used]=(unsigned char)used;
                picture_slot[i]=(int)used++;
                RESOURCE_TRACE("IMG",m->value,"decoded",live_page.length);
                ++visible;
            }else RESOURCE_TRACE("IMG",m->value,"decode failed",live_page.length);
        }
    }
#ifdef TB_IMAGE_TRACE_SUMMARY
    if(candidates){
        char summary[128];
        snprintf(summary,sizeof(summary),"attempts=%u decoded=%u visible=%u skip surface/policy/request=%u/%u/%u",
                 attempts,used,visible,skip_surface,skip_policy,skip_request);
        RESOURCE_TRACE("IMG","summary",summary,0);
    }
#endif
#undef IMG_SKIP
    /* Extend dense, simple galleries only after the normal four-image
     * policy. Reuse the detached single-image decoder and unused tails of
     * the same four surfaces. No extra full-sized pixel array is allocated. */
    if(crowded && !article.band_overflow && !article.table_rows && !article.pairs && !article.figures && !article.multicol){
        unsigned small=0;
        TbImageFit fit;uint32_t matte;
        for(unsigned i=0;i<article.count && small<8;++i)
            if(gallery_fit(article.mark+i,w,&fit,&matte))++small;
        /* The last response is still in the transport buffer. Publish its
         * small variants before another gallery request can overwrite it. */
        int reuse_ready=compressed_source && used==TB_ART_PICS && live_page.length<=64u*1024u;
        int fetch_gallery=small>=8;
        if(fetch_gallery || reuse_ready){
            unsigned filled[TB_ART_PICS]={0},extra=0,base_used=used,base_visible=visible;
            const unsigned capacity=TB_THUMB_W*TB_THUMB_H;
            for(unsigned j=0;j<base_used;++j)filled[j]=article_views[j].w*article_views[j].h;
            gallery_started=GetTickCount();
            for(int reuse=reuse_ready;reuse>=!fetch_gallery;--reuse){
                unsigned edge=64u;
                unsigned pass_limit=reuse?TB_ART_PICS:TB_ART_SMALL_PICS;
                int (*cancel_image)(void *)=gallery_stop;
                for(unsigned i=0;i<article.count && visible<TB_ART_IMAGE_VIEWS;++i){
                    const TbArticleMark *m=article.mark+i;
                    if(cancel_image(NULL))break;
                    if(picture_slot[i]>=0)continue;
                    if(reuse){
                        if(m->kind!=TB_ART_IMAGE || (m->picture_flags&TB_PICTURE_NAV_LINK) ||
                           strcmp(m->value,compressed_source) || !article_image_fit(m,w,&fit,&matte) ||
                           !((fit.width && fit.width<=64) || (fit.height && fit.height<=64)))continue;
                    }else{
                        if(!gallery_fit(m,w,&fit,&matte) ||
                           !tb_web_resolve(page->url,m->value,live_page.url) ||
                           !tb_web_allows_article_image(page,live_page.url))continue;
                    }
                    for(unsigned j=0;j<used;++j)if(same_image_fit(decoded[j],fit) && decoded_matte[j]==matte &&
                        !strcmp(m->value,article.mark[decoded_mark[j]].value)){picture_slot[i]=(int)j;break;}
                    if(picture_slot[i]>=0){++visible;continue;}
                    if(extra>=pass_limit || used==TB_ART_IMAGE_VIEWS)continue;
                    /* Only a bounded output can claim pixels from a tail. For an
                     * auto axis use its cap; never write until after decoding. */
                    unsigned reserve=fit.width && fit.height && fit.width<=edge && fit.height<=edge?
                        fit.width*fit.height:edge*edge;
                    unsigned pool=0;
                    while(pool<TB_ART_PICS && reserve>capacity-filled[pool])++pool;
                    if(pool==TB_ART_PICS)continue;
                    if(!reuse){
                        unsigned duplicate=0;
                        for(unsigned j=0;j<article.count;++j)if(attempted[j] && !strcmp(m->value,article.mark[j].value)){duplicate=1;break;}
                        if(duplicate)continue;
                        ++extra;attempted[i]=1;
                        if(!tb_web_article_image_small(&live_page,page,cancel_image)){
                            RESOURCE_TRACE("SMALL",m->value,live_page.error[0]?live_page.error:"timeout or denied",live_page.length);continue;
                        }
                        if(live_page.no_history)page->no_history=1;
                    }else ++extra;
                    thumbnail_kind=0; /* Invalidate the detached standalone image cache. */
                    if(!tb_image_decode_fit(live_page.image,tb_web_image_bytes(),live_page.length,matte,&thumbnail,fit,cancel_image,NULL) || cancel_image(NULL)){
                        RESOURCE_TRACE("SMALL",m->value,"decode failed",live_page.length);continue;
                    }
                    unsigned n=thumbnail.w*thumbnail.h;
                    if(n>capacity-filled[pool] || thumbnail.w>edge || thumbnail.h>edge){
                        RESOURCE_TRACE("SMALL",m->value,"surface tail or size rejected",live_page.length);continue;
                    }
                    uint32_t *pixels=article_pics[pool].pixels+filled[pool];
                    memcpy(pixels,thumbnail.pixels,n*sizeof(*pixels));filled[pool]+=n;
                    article_views[used]=(TbImageView){thumbnail.w,thumbnail.h,pixels};
                    article_view_pool[used]=(unsigned char)pool;
                    decoded[used]=fit;decoded_mark[used]=i;decoded_matte[used]=matte;
                    picture_slot[i]=(int)used++;++visible;
                    RESOURCE_TRACE("SMALL",m->value,"decoded",live_page.length);
                }
            }
#if defined(TB_WIN98_DIAGNOSTIC) || defined(TB_AUTO_DEBUG)
            char summary[112];
            snprintf(summary,sizeof(summary),"attempts=%u decoded=%u visible=%u elapsed=%lu ms",extra,used-base_used,visible-base_visible,(unsigned long)(GetTickCount()-gallery_started));
            RESOURCE_TRACE("SMALL","summary",summary,0);
#else
            (void)base_visible;
#endif
        }
    }
    /* Sparse responsive thumbnails may be author-capped rather than explicitly
     * sized (for example width:100%; max-width:75px). Try at most two only
     * after the four full surfaces are occupied. This is independent of the
     * dense gallery threshold and borrows only verified free tail pixels. */
    if(crowded && used>=TB_ART_PICS && used<TB_ART_IMAGE_VIEWS && !article.truncated){
        unsigned filled[TB_ART_PICS]={0},extra=0;
        const unsigned capacity=TB_THUMB_W*TB_THUMB_H;
        for(unsigned j=0;j<used;++j)filled[article_view_pool[j]]+=article_views[j].w*article_views[j].h;
        gallery_started=GetTickCount();
        for(unsigned i=0;i<article.count && extra<RESPONSIVE_PICTURE_TRIES && used<TB_ART_IMAGE_VIEWS;++i){
            const TbArticleMark *m=article.mark+i;
            if(picture_slot[i]>=0 || responsive_picture_stop(NULL))continue;
            TbImageFit fit;uint32_t matte;
            if(!responsive_picture_fit(m,w,&fit,&matte) ||
               !tb_web_resolve(page->url,m->value,live_page.url) ||
               !tb_web_allows_article_image(page,live_page.url))continue;
            int duplicate=0;
            for(unsigned j=0;j<used;++j)
                if(same_image_fit(decoded[j],fit) && decoded_matte[j]==matte &&
                   !strcmp(m->value,article.mark[decoded_mark[j]].value)){picture_slot[i]=(int)j;duplicate=1;break;}
            if(duplicate){++visible;continue;}
            unsigned reserve=fit.limit*RESPONSIVE_PICTURE_EDGE,pool=0;
            while(pool<TB_ART_PICS && reserve>capacity-filled[pool])++pool;
            if(pool==TB_ART_PICS)continue;
            int attempted_before=0;
            for(unsigned j=0;j<article.count;++j)
                if(attempted[j] && !strcmp(m->value,article.mark[j].value)){attempted_before=1;break;}
            if(attempted_before)continue;
            attempted[i]=1;++extra;
            RESOURCE_TRACE("SMALL",m->value,"responsive fetch start",0);
            if(!tb_web_article_image_small(&live_page,page,responsive_picture_stop)){
                RESOURCE_TRACE("SMALL",m->value,live_page.error[0]?live_page.error:"timeout or denied",live_page.length);continue;
            }
            if(live_page.no_history)page->no_history=1;
            thumbnail_kind=0;
            if(!tb_image_decode_fit(live_page.image,tb_web_image_bytes(),live_page.length,matte,
                    &thumbnail,fit,responsive_picture_stop,NULL) || responsive_picture_stop(NULL)){
                RESOURCE_TRACE("SMALL",m->value,"responsive decode failed",live_page.length);continue;
            }
            unsigned pixels=thumbnail.w*thumbnail.h;
            if(!thumbnail.w || !thumbnail.h || thumbnail.w>RESPONSIVE_PICTURE_EDGE ||
               thumbnail.h>RESPONSIVE_PICTURE_EDGE || pixels>capacity-filled[pool]){
                RESOURCE_TRACE("SMALL",m->value,"responsive surface tail or size rejected",live_page.length);continue;
            }
            uint32_t *destination=article_pics[pool].pixels+filled[pool];
            memcpy(destination,thumbnail.pixels,pixels*sizeof(*destination));filled[pool]+=pixels;
            article_views[used]=(TbImageView){thumbnail.w,thumbnail.h,destination};
            article_view_pool[used]=(unsigned char)pool;
            decoded[used]=fit;decoded_mark[used]=i;decoded_matte[used]=matte;
            picture_slot[i]=(int)used++;
            RESOURCE_TRACE("SMALL",m->value,"decoded responsive thumbnail",live_page.length);
        }
        char summary[112];
        snprintf(summary,sizeof(summary),"responsive thumbnails: attempts=%u elapsed=%lu ms",extra,
                 (unsigned long)(GetTickCount()-gallery_started));
        RESOURCE_TRACE("SMALL","responsive",summary,0);
    }
    /* Complex paired or multicolumn layouts do not enter the gallery path:
     * permit only linked micro-icons whose box is already known. */
    if(crowded && !article.band_overflow && !article.figures && !article.disclosures &&
       (article.pairs || article.multicol || article.table_rows) && used<TB_ART_IMAGE_VIEWS){
        unsigned extra=0,base_used=used;
        gallery_started=GetTickCount();
        for(unsigned i=0;i<article.count && extra<TB_ART_PICS && used<TB_ART_IMAGE_VIEWS;++i){
            const TbArticleMark *m=article.mark+i;
            int linked=(m->picture_flags&TB_PICTURE_NAV_LINK)!=0;
            if(!linked && m->owner && m->owner<=article.count)
                linked=article.mark[m->owner-1].kind==TB_ART_LINK;
            if(m->kind!=TB_ART_IMAGE || picture_slot[i]>=0 || !linked ||
               !tb_web_resolve(page->url,m->value,live_page.url) || !tb_web_allows_article_image(page,live_page.url))continue;
            TbImageFit fit;uint32_t matte;
            if(!article_image_fit(m,w,&fit,&matte) ||
               fit.width>32 || fit.height>32 || (!fit.width && !fit.height))continue;
            if(gallery_stop(NULL))break;
            for(unsigned j=0;j<used;++j)
                if(same_image_fit(decoded[j],fit) && decoded_matte[j]==matte &&
                   !strcmp(m->value,article.mark[decoded_mark[j]].value)){picture_slot[i]=(int)j;break;}
            if(picture_slot[i]>=0){++visible;RESOURCE_TRACE("IMG",m->value,"reused decoded surface",0);continue;}
            unsigned reserve=fit.width && fit.height?fit.width*fit.height:32u*32u,offset=0;
            unsigned pool=picture_tail(used,reserve,&offset);
            if(pool==TB_ART_PICS)continue;
            int reuse=compressed_source && live_page.length<=64u*1024u && !strcmp(compressed_source,m->value);
            if(!reuse){
                unsigned duplicate=0;
                for(unsigned j=0;j<article.count;++j)
                    if(attempted[j] && !strcmp(m->value,article.mark[j].value)){duplicate=1;break;}
                if(duplicate)continue;
                attempted[i]=1;
            }
            ++extra;
            if(!reuse){
                RESOURCE_TRACE("SMALL",m->value,"fetch start",0);
                if(!tb_web_article_image_small(&live_page,page,gallery_stop)){
                    RESOURCE_TRACE("SMALL",m->value,live_page.error[0]?live_page.error:"timeout or denied",live_page.length);continue;
                }
                if(live_page.no_history)page->no_history=1;
            }
            thumbnail_kind=0;
            if(!tb_image_decode_fit(live_page.image,tb_web_image_bytes(),live_page.length,matte,&thumbnail,fit,gallery_stop,NULL) ||
               gallery_stop(NULL) || thumbnail.w>32 || thumbnail.h>32){
                RESOURCE_TRACE("SMALL",m->value,"decode failed or outside icon bounds",live_page.length);continue;
            }
            unsigned pixels=thumbnail.w*thumbnail.h;
            pool=picture_tail(used,pixels,&offset);
            if(pool==TB_ART_PICS)continue;
            uint32_t *destination=article_pics[pool].pixels+offset;
            memcpy(destination,thumbnail.pixels,pixels*sizeof(*destination));
            article_views[used]=(TbImageView){thumbnail.w,thumbnail.h,destination};
            article_view_pool[used]=(unsigned char)pool;
            decoded[used]=fit;decoded_mark[used]=i;decoded_matte[used]=matte;
            picture_slot[i]=(int)used++;++visible;
            RESOURCE_TRACE("SMALL",m->value,reuse?"decoded cached icon":"decoded linked icon",live_page.length);
        }
#if defined(TB_WIN98_DIAGNOSTIC) || defined(TB_AUTO_DEBUG)
        char summary[112];
        snprintf(summary,sizeof(summary),"linked icons: attempts=%u decoded=%u visible=%u elapsed=%lu ms",
                 extra,used-base_used,visible,(unsigned long)(GetTickCount()-gallery_started));
        RESOURCE_TRACE("SMALL","summary",summary,0);
#else
        (void)base_used;
#endif
    }
    /* A trailing Grid may show the same already-fitted image as its parent.
     * Reuse only matching, completed pixels. This adds no fetch or decode. */
    if(visible>=TB_ART_PICS && article_paint_grids(article.bands)){
        for(unsigned k=0;k<article.paint_grids && visible<TB_ART_IMAGE_VIEWS;++k){
            const TbPaintGrid *outer=article.paint_grid+k;
            if(!outer->tail_box || article_image_stop(NULL))continue;
            unsigned parent_image=outer->marks-1u;
            int view=picture_slot[parent_image];
            if(view<0)continue;
            for(unsigned i=parent_image+1;i<article.count;++i){
                const TbArticleMark *m=article.mark+i;
                if(m->kind!=TB_ART_IMAGE || m->box!=outer->tail_box)continue;
                if(picture_slot[i]>=0 || (m->picture_flags&TB_PICTURE_NAV_LINK) ||
                   strcmp(m->value,article.mark[parent_image].value))break;
                TbImageFit fit;
                uint32_t matte;
                if(article_image_fit(m,w,&fit,&matte) && same_image_fit(fit,decoded[view]) && matte==decoded_matte[view]){
                    picture_slot[i]=view;
                    ++visible;
                    RESOURCE_TRACE("IMG",m->value,"reused nested surface",0);
                }
                break;
            }
        }
    }
    if(images_allowed && candidates && !stop(NULL) && article_image_stop(NULL))
        RESOURCE_TRACE("IMG","batch","first-screen budget exhausted",0);
    tb_web_resource_end();
    if(stop(NULL))return;
    late_picture.attempts=late_picture.used=0;
    memset(late_picture.waiting,0,sizeof(late_picture.waiting));
    unsigned tail;
    if(crowded && page->html && article.len<=LATE_PICTURE_TEXT && !article.truncated &&
       !article.band_overflow && !article.table_rows && !article.figures && !article.multicol &&
       !article.disclosures && used<TB_ART_IMAGE_VIEWS && picture_tail(used,1,&tail)<TB_ART_PICS){
        unsigned char tested[TB_ART_IMAGE_VIEWS];unsigned tests=0;
        late_picture.used=used;
        for(unsigned i=0;i<article.count;++i)if(attempted[i])tested[tests++]=(unsigned char)i;
        for(unsigned i=0;i<article.count;++i){
            const TbArticleMark *m=article.mark+i;
            /* Empty/decorative images can collapse into a shared notice;
             * late publication needs a unique, stable alternate-text row. */
            if(m->kind!=TB_ART_IMAGE || picture_slot[i]>=0 || attempted[i] ||
               m->alt_end<=m->offset || (m->picture_flags&TB_PICTURE_NAV_LINK))continue;
            unsigned j=0;
            for(;j<tests;++j)if(!strcmp(m->value,article.mark[tested[j]].value))break;
            if(j==tests)late_picture.waiting[i]=1;
        }
    }
    if(visible && article.figures && !article.band_overflow)prepare_intrinsic_figures();
}
/* Called only on the serial fetch worker. On success no field aliases source
 * bytes: the compressed-image scratch can now be reused for the real logo. */
static int prepare_home(TbWebPage *page,const char *html,int dedicated)
{
    char action[TB_ADDRESS_LIMIT+1],target[TB_ADDRESS_LIMIT+1];
    if(!tb_web_allows_search_form(page) || !tb_home_read(html,&home) || (dedicated && !home.options))return 0;
    if(!home.action[0])strcpy(action,page->url);
    else if(!tb_web_resolve(page->url,home.action,action))return 0;
    if(!tb_web_same_origin(page->url,action))return 0;
    strcpy(home.action,action);
    for(unsigned i=0;i<home.count;++i) {
        if(!_strnicmp(home.link[i].url,"http://",7) && tb_web_url(home.link[i].url))continue; /* explicit click, confirm before leaving HTTPS */
        if(tb_web_resolve(page->url,home.link[i].url,target))strcpy(home.link[i].url,target);
        else home.link[i].url[0]=0;
    }
    home_image=0;
    if(!stop(NULL) && tb_web_resolve(page->url,home.logo,live_page.url) &&
       tb_web_allows_article_image(page,live_page.url) && tb_web_image_fetch(&live_page,page->url,stop))
        home_image=tb_image_decode_width(live_page.image,tb_web_image_bytes(),live_page.length,
                   tb_ui_background(),article_pics,home.logo_width,stop,NULL);
    return 1;
}
static unsigned short text_tabs[TB_ART_TEXT];
#define FALLBACK_TAB 65535u
#define FALLBACK_SPACE 65534u
static int span_text(unsigned begin,unsigned end,unsigned *bytes,unsigned *units)
{
    if (end==begin) return 1;
    if (*bytes>=VIEW_LIMIT) return 0;
    /* Pure ASCII cannot contain a keycap or legacy alias. */
    unsigned n=end-begin;
    if(!reader_unicode && n<=VIEW_LIMIT-*bytes && tb_article_ascii(article.text+begin,n)){
        memcpy(display+*bytes,article.text+begin,n);*bytes+=n;*units+=n;return 1;
    }
    int w=reader_decode(article.text+begin,(int)n,wide,VIEW_LIMIT,reader_unicode);
    int b=w?WideCharToMultiByte(CP_ACP,0,wide,w,display+*bytes,(int)(VIEW_LIMIT-*bytes),NULL,NULL):0;
    if (!b) return 0;
    *bytes+=(unsigned)b; *units+=(unsigned)w;return 1;
}
static int article_span(unsigned begin,unsigned end,unsigned *bytes,unsigned *units){
    if(article.table_rows)for(unsigned at=begin;at<end;++at)if(text_tabs[at]){
        if(!span_text(begin,at,bytes,units))return 0;
        if(text_tabs[at]>=FALLBACK_SPACE){
            if(*bytes>=VIEW_LIMIT)return 0;
            display[(*bytes)++]=text_tabs[at]==FALLBACK_TAB?'|':' ';
            ++*units;begin=at+1;continue;
        }
        if(*bytes>=VIEW_LIMIT || flow_tab_count==TB_FLOW_TABS)return 0;
        flow_tabs[flow_tab_count++]=(TbFlowTab){(unsigned short)(IsWindowUnicode(viewer)?*units:*bytes),text_tabs[at]};
        if(text_tabs[at]&TB_TAB_LEAD){begin=at;continue;} /* Offset only; preserve the first actual character. */
        display[(*bytes)++]=text_tabs[at]&TB_TAB_CELL?'|':'\t';++*units;begin=at+1;}
    return span_text(begin,end,bytes,units);
}
static int CALLBACK word_a(char *p,int i,int n,int action){return tb_break_query(p,i,n,action,0);}
static int CALLBACK word_w(WCHAR *p,int i,int n,int action){return tb_break_query(p,i,n,action,1);}
/* Opt in on static articles only. Install before WM_SETTEXT builds the native
 * soft lines. No inserted separators: clipboard, selection and link offsets
 * remain exactly those of the published string. */
static void reader_breaks(HWND edit)
{
    int n=(int)strlen(display);if(!n || tb_article_ascii(display,(unsigned)n))return;
    if(IsWindowUnicode(edit)){
        int units=MultiByteToWideChar(CP_ACP,0,display,n,wide,VIEW_LIMIT);
        if(tb_break_prepare(wide,units,1))SendMessageW(edit,EM_SETWORDBREAKPROC,0,(LPARAM)word_w);
    }else if(GetACP()==936 && tb_break_prepare(display,n,0)){
        SendMessageA(edit,EM_SETWORDBREAKPROC,0,(LPARAM)word_a);
    }
}
/* Measure complete simple rows in pixels; the native EDIT fallback uses pipes. */
static TbGridRow grid[TB_TABLE_ROWS];
static int cell_padding(unsigned begin,unsigned end)
{
    unsigned i=0,b=article.runs;
    while(i<b){unsigned m=(i+b)/2;if(article.run[m].end<=begin)i=m+1;else b=m;}
    int width=0;
    while(i<article.runs && article.run[i].begin<end){
        const TbTextRun *r=article.run+i++;
        if(!r->link)continue;
        if(r->begin>=begin)width+=r->pad_left;
        while(i<article.runs && article.run[i].link==r->link && article.run[i].begin==r->end)r=article.run+i++;
        if(r->end<=end)width+=r->pad_right;
    }
    return width;
}
typedef struct { unsigned short stop,width,padding; unsigned char first,span; } TbMeasuredCell;
typedef struct {unsigned short stop,x;} TbTableStop;
static TbTableStop table_tabs[TB_FLOW_TABS];
static unsigned short table_tab_begin[TB_TABLE_ROWS+1];
typedef struct {unsigned short end,width,divider; unsigned char compact,tracks;} TbTableColumns;
/* Track arenas have only 64 slots. Reuse the high bit for a sparse two-cell
 * picture group instead of increasing every one of the 256 row plans. */
#define TB_TABLE_PICTURE_GROUP 128u
static unsigned picture_group_count(const TbTableColumns *plan)
{ return plan->tracks&TB_TABLE_PICTURE_GROUP?plan->tracks&127u:0; }
static TbTableColumns table_columns[TB_TABLE_ROWS];
static TbGridTracks table_tracks[TB_TABLE_VSPANS];
static struct {unsigned short cover,edges;} table_edges[TB_TABLE_ROWS];
static unsigned table_track_count;
/* Four optional groups, independent of the ordinary span and tab budgets. */
#define TB_WRAPPED_TABLES 4u
#define TB_WRAP_TABLE_MARK 0x8000u
static struct {unsigned short minimum[TB_TABLE_COLS],natural[TB_TABLE_COLS];} wrapped_tables[TB_WRAPPED_TABLES];
static unsigned wrapped_table_count;
static int is_wrapped_table(const TbTableColumns *plan){return !!(plan->divider&TB_WRAP_TABLE_MARK);}
static int cell_geometry(unsigned r,unsigned *band);

static unsigned short long_stops[TB_LONG_TABLE_COLS-1];
/* Only spans >1 need to survive the measurement pass. With at most twelve
 * tracks a row can contribute at most six merged constraints. */
typedef struct {unsigned short width; unsigned char first,span;} TbSpanWidth;
static TbSpanWidth span_widths[TB_TABLE_ROWS*(TB_TABLE_COLS/2)];

static int table_text_width(HDC dc,int unicode,const char *text,unsigned n)
{
    SIZE size={0};
    if(n && !unicode && tb_article_ascii(text,n)){
        if(!GetTextExtentPoint32A(dc,text,(int)n,&size))return -1;
    }else if(n){
        WCHAR decoded[512];
        int u=reader_decode(text,(int)n,decoded,512,unicode);
        if(!u)return -1;
        if(unicode){if(!GetTextExtentPoint32W(dc,decoded,u,&size))return -1;}
        else {char buf[1024];int a=WideCharToMultiByte(CP_ACP,0,decoded,u,buf,sizeof(buf),NULL,NULL);
            if(!a || !GetTextExtentPoint32A(dc,buf,a,&size))return -1;}
    }
    return size.cx;
}

typedef struct {
    unsigned next,section_end;
    unsigned short ends[TB_TABLE_COLS];
    unsigned char owners[TB_TABLE_COLS];
} TbTableOccupancy;

static int measure_cells(unsigned r,HDC dc,int unicode,int *width,int *cols,
                         unsigned gutter,TbMeasuredCell *out,unsigned *count,TbTableOccupancy *occ)
{
    const TbTableRow *row=article.table_row+r;
    unsigned p=row->begin,end=row->end,col=0;
    *count=0;
    while(end>p && (article.text[end-1]=='\r' || article.text[end-1]=='\n'))--end;
    if(p==end)return !occ; /* Cannot give an empty source row a visible span height. */
    for(;;){
        const char *sep=memchr(article.text+p,'\t',end-p);
        unsigned stop=sep?(unsigned)(sep-article.text):end,n=stop-p;
        if(*count==TB_TABLE_COLS || (row->cells && *count>=row->cells) || n>512 || memchr(article.text+p,'\n',n))return 0;
        unsigned span=row->cells?tb_table_span(row,*count):1;
        if(occ)while(col<TB_TABLE_COLS && occ->ends[col]>r)++col;
        if(!span || col+span>TB_TABLE_COLS)return 0;
        if(occ){
            for(unsigned i=col;i<col+span;++i)if(occ->ends[i]>r)return 0;
            unsigned key=r*TB_TABLE_COLS+*count;
            if(occ->next<article.table_vspans && article.table_vspan[occ->next].key==key){
                unsigned height=article.table_vspan[occ->next++].height;
                unsigned ends=height && r+height<occ->section_end?r+height:occ->section_end;
                for(unsigned i=col;i<col+span;++i){occ->ends[i]=(unsigned short)ends;occ->owners[i]=(unsigned char)col;}
            }
        }
        int pixels=table_text_width(dc,unicode,article.text+p,n);
        if(pixels<0)return 0;
        int padding=cell_padding(p,stop),needed=pixels+padding+(int)gutter;
        if(pixels+padding>TB_UI_PAGE_W)return 0;
        out[(*count)++]=(TbMeasuredCell){(unsigned short)stop,(unsigned short)pixels,(unsigned short)padding,
                                         (unsigned char)col,(unsigned char)span};
        if(span==1 && needed>width[col])width[col]=needed;
        col+=span;
        if(!sep)break;
        p=stop+1;
    }
    if(row->cells && *count!=row->cells)return 0;
    if(col>(unsigned)*cols)*cols=(int)col;
    return 1;
}

/* A text fallback needs separators only up to the final non-empty HTML
 * cell. Substitute a space for the other tabs to keep all offsets stable. */
static void fallback_table_row(const TbTableRow *row)
{
    unsigned end=row->end;
    if(row->cells)while(end>row->begin){
        unsigned char c=(unsigned char)article.text[end-1];
        if(c==' ' || c=='\t' || c=='\r' || c=='\n')--end;
        else if(c==0xa0 && end-row->begin>=2 && (unsigned char)article.text[end-2]==0xc2)end-=2;
        else break;
    }
    for(unsigned at=row->begin;at<row->end;++at)
        if(article.text[at]=='\t')text_tabs[at]=(unsigned short)(at<end?FALLBACK_TAB:FALLBACK_SPACE);
}

typedef struct {HDC dc; HFONT base,owned; LOGFONTA attrs; unsigned selected;} TbTableMeasure;
static int select_table_font(TbTableMeasure *font,unsigned px)
{
    if(px==font->selected)return 1;
    font->attrs.lfHeight=-(LONG)px;
    HFONT next=px==TB_READER_FONT_SIZE?font->base:CreateFontIndirectA(&font->attrs);
    HGDIOBJ previous=next?SelectObject(font->dc,next):NULL;
    if(!previous || previous==HGDI_ERROR){if(next && next!=font->base)DeleteObject(next);return 0;}
    if(font->owned)DeleteObject(font->owned);
    font->owned=next==font->base?NULL:next;
    font->selected=px;
    return 1;
}

static int measure_table(TbTableMeasure *font,TbTableColumns *plan,unsigned group,unsigned tab_begin,
                         int full_width,int *wide)
{
    int widths[TB_TABLE_COLS],columns=0,two=1;
    unsigned spans=0,used=tab_begin,gutter=plan->compact?4:14;
    unsigned v=0;
    while(v<article.table_vspans && article.table_vspan[v].key<group*TB_TABLE_COLS)++v;
    int vertical=v<article.table_vspans && article.table_vspan[v].key<plan->end*TB_TABLE_COLS;
    TbTableOccupancy occ={.next=v};
    unsigned band=0;
    if(vertical){
        two=0;
        if(table_track_count==TB_TABLE_VSPANS)return 0;
    }
    for(unsigned c=0;c<TB_TABLE_COLS;++c)widths[c]=(int)gutter;
    for(unsigned r=group;r<plan->end;++r){
        const TbTableRow *row=article.table_row+r;
        TbMeasuredCell cell[TB_TABLE_COLS];unsigned n;
        unsigned px=row->font,cover=0,edges=0;
        if(vertical){
            while(band+1<article.bands && article.band[band+1].offset<=row->begin)++band;
            const TbBand *line=article.band+band;
            /* Do not apply artificial stops to a centered, split, or
             * overlong hard row. Reject the table before native layout. */
            if(row->end-row->begin>TB_FLOW_ROW_UNITS || (row->begin && article.text[row->begin-1]!='\n') ||
               line->align || line->box!=row->box || line->font_size!=row->font ||
               (band+1<article.bands && article.band[band+1].offset<row->end))return 0;
            if(r==occ.section_end || r==group){
                unsigned end=r+1;
                while(end<plan->end && !(article.table_row[end].flags&TB_ROW_SECTION))++end;
                occ.section_end=end;
            }
            for(unsigned c=0;c<TB_TABLE_COLS;++c)if(occ.ends[c]>r){
                cover|=1u<<c;
                edges|=1u<<occ.owners[c];
                if(c+1==TB_TABLE_COLS || occ.ends[c+1]<=r || occ.owners[c+1]!=occ.owners[c])edges|=1u<<(c+1);
            }
        }
        /* A row without any tab (real or virtual) uses its band font. */
        if(plan->compact && px>plan->compact &&
           ((cover&1) || memchr(article.text+row->begin,'\t',row->end-row->begin)))px=plan->compact;
        if(row->unsupported || (row->flags&TB_ROW_PICTURE) || row->box!=article.table_row[group].box || stop(NULL) ||
           !select_table_font(font,px) || !measure_cells(r,font->dc,reader_unicode,widths,&columns,gutter,cell,&n,vertical?&occ:NULL))return 0;
        table_tab_begin[r]=(unsigned short)used;
        if(n!=2 || cell[0].span!=1 || cell[1].span!=1)two=0;
        unsigned leading=n && cell[0].first;
        if(n && n-1+leading>TB_FLOW_TABS-used)return 0;
        if(leading)table_tabs[used++]=(TbTableStop){row->begin,(unsigned short)(cell[0].first|TB_TAB_LEAD)};
        for(unsigned c=0;c<n;++c){
            const TbMeasuredCell *v=cell+c;
            if(v->span>1)span_widths[spans++]=(TbSpanWidth){(unsigned short)(v->width+v->padding+gutter),v->first,v->span};
            if(c+1<n)table_tabs[used++]=(TbTableStop){v->stop,cell[c+1].first};
            if(vertical)edges|=(1u<<v->first)|(1u<<(v->first+v->span));
        }
        if(vertical){table_edges[r].cover=(unsigned short)cover;table_edges[r].edges=(unsigned short)edges;}
    }
    /* Merged cells contribute only their deficit; repeat in source order. */
    for(unsigned c=0;c<spans;++c){
        const TbSpanWidth *v=span_widths+c;
        int deficit=v->width;
        for(unsigned j=0;j<v->span;++j)deficit-=widths[v->first+j];
        for(unsigned j=0;deficit>0 && j<v->span;++j){
            int add=deficit/(int)(v->span-j);widths[v->first+j]+=add;deficit-=add;
        }
    }
    if(columns<=1)return 0;
    unsigned width=8;
    for(int c=0;c<columns;++c)width+=(unsigned)widths[c];
    *wide=columns>8 && width>(unsigned)full_width;
#ifdef TB_AUTO_DEBUG
    if(plan->compact || *wide)TB_DEBUG_LOG("table-measure","row=%u tracks=%d compact=%u need=%u limit=%d",
                                          group,columns,(unsigned)plan->compact,width,full_width);
#endif
    if(width>(unsigned)full_width && !two)return 0;
    /* Restore up to four pixels of breathing room per track if they fit.
     * Evenly sharing slack preserves span minima and never revisits text. */
    unsigned extra=plan->compact && width<(unsigned)full_width?((unsigned)full_width-width)/(unsigned)columns:0;
    if(extra>4)extra=4;
    unsigned short stops[TB_TABLE_COLS+1]={0};
    for(int c=0;c<columns;++c)stops[c+1]=(unsigned short)(stops[c]+widths[c]+extra);
    width=stops[columns]+8;
    plan->width=(unsigned short)width;
    plan->divider=two?stops[1]:0;
    for(unsigned at=tab_begin;at<used;++at){
        unsigned index=table_tabs[at].x;
        table_tabs[at].x=(unsigned short)(stops[index&TB_TAB_X] | (index&TB_TAB_LEAD));
    }
    if(vertical){
        TbGridTracks *tracks=table_tracks+table_track_count;
        memcpy(tracks->x,stops,(columns+1)*sizeof(*stops));
        tracks->used=(unsigned short)columns;
        plan->tracks=(unsigned char)++table_track_count;
    }
    table_tab_begin[plan->end]=(unsigned short)used;
    return 1;
}

/* Only the overflow route pays for intrinsic token widths. Assign each track
 * enough for its widest indivisible token, then distribute remaining pixels
 * according to the gap between that minimum and its full natural width. */
static int measure_wrapped_table(TbTableMeasure *font,TbTableColumns *plan,unsigned group,
                                  unsigned used,int full_width,unsigned compact)
{
    unsigned cols=article.table_row[group].cells;
    if(cols<3 || cols>TB_TABLE_COLS || plan->end-group>64 ||
       wrapped_table_count==TB_WRAPPED_TABLES || table_track_count==TB_TABLE_VSPANS ||
       (plan->end-group)*(cols-1)>TB_FLOW_TABS-used)return 0;
    unsigned v=0,band=0,min[TB_TABLE_COLS]={0},nat[TB_TABLE_COLS]={0};
    while(v<article.table_vspans && article.table_vspan[v].key<group*TB_TABLE_COLS)++v;
    if(v<article.table_vspans && article.table_vspan[v].key<plan->end*TB_TABLE_COLS)return 0;
    for(unsigned r=group;r<plan->end;++r){
        const TbTableRow *row=article.table_row+r;
        if(row->cells!=cols || row->unsupported || (row->flags&TB_ROW_PICTURE) ||
           row->box!=article.table_row[group].box || row->end-row->begin>512 || !cell_geometry(r,&band) || stop(NULL))return 0;
        unsigned px=row->font>compact?compact:row->font;
        if(!select_table_font(font,px))return 0;
        unsigned p=row->begin,end=row->end;
        while(end>p && (article.text[end-1]=='\r' || article.text[end-1]=='\n'))--end;
        table_tab_begin[r]=(unsigned short)used;
        for(unsigned c=0;c<cols;++c){
            const char *sep=memchr(article.text+p,'\t',end-p);
            if(tb_table_span(row,c)!=1 || !!sep!=(c+1<cols))return 0;
            unsigned e=sep?(unsigned)(sep-article.text):end;
            if(memchr(article.text+p,'\n',e-p) || memchr(article.text+p,'\r',e-p))return 0;
            int whole=table_text_width(font->dc,reader_unicode,article.text+p,e-p);
            if(whole<0)return 0;
            unsigned token=0,a=p;
            for(unsigned i=p;i<=e;++i){
                unsigned ch=i<e?(unsigned char)article.text[i]:0;
                if(i<e && !tb_cell_break(i>p?(unsigned char)article.text[i-1]:0,ch,
                                          i+1<e?(unsigned char)article.text[i+1]:0))continue;
                unsigned b=i+(ch=='-');
                if(b>a){
                    int w=a==p && b==e?whole:table_text_width(font->dc,reader_unicode,article.text+a,b-a);
                    if(w<0)return 0;
                    if((unsigned)w>token)token=(unsigned)w;
                }
                a=i+1;
            }
            unsigned pad=(unsigned)cell_padding(p,e)+2*TB_CELL_INSET+2;
            if(token+pad>min[c])min[c]=token+pad;
            if((unsigned)whole+pad>nat[c])nat[c]=(unsigned)whole+pad;
            if(sep)table_tabs[used++]=(TbTableStop){(unsigned short)e,(unsigned short)(c+1)};
            p=e+1;
        }
    }
    unsigned needed=0,id=wrapped_table_count;
    for(unsigned i=0;i<cols;++i)needed+=min[i];
    if(needed>(unsigned)full_width)return 0;
    for(unsigned i=0;i<cols;++i){
        wrapped_tables[id].minimum[i]=(unsigned short)min[i];
        wrapped_tables[id].natural[i]=(unsigned short)(nat[i]>min[i]?nat[i]:min[i]);
    }
    table_tracks[table_track_count].used=(unsigned short)cols;
    ++wrapped_table_count;
    plan->tracks=(unsigned char)++table_track_count;
    plan->divider=(unsigned short)(TB_WRAP_TABLE_MARK|id);
    plan->width=(unsigned short)needed;
    plan->compact=(unsigned char)compact;
    table_tab_begin[plan->end]=(unsigned short)used;
    return 1;
}

static int cell_geometry(unsigned r,unsigned *band)
{
    const TbTableRow *row=article.table_row+r;
    if(row->begin && article.text[row->begin-1]!='\n')return 0;
    unsigned b=*band,e=row->end;
    while(e>row->begin && (article.text[e-1]=='\r' || article.text[e-1]=='\n'))--e;
    while(b+1<article.bands && article.band[b+1].offset<=row->begin)++b;
    *band=b;
    const TbBand *line=article.band+b;
    return !article_lane[b] && !article_inner[b] && !line->align && line->box==row->box &&
        line->font_size==row->font && (b+1==article.bands || article.band[b+1].offset>=e);
}

static void wrapped_table_stops(const TbTableColumns *plan,int available)
{
    const unsigned id=plan->divider&~TB_WRAP_TABLE_MARK;
    TbGridTracks *tracks=table_tracks+plan->tracks-1;
    unsigned extra=(unsigned)available-plan->width,total=0,carry=0,x=0;
    for(unsigned i=0;i<tracks->used;++i)total+=wrapped_tables[id].natural[i]-wrapped_tables[id].minimum[i];
    tracks->x[0]=0;
    for(unsigned i=0;i<tracks->used;++i){
        unsigned weight=total?(unsigned)(wrapped_tables[id].natural[i]-wrapped_tables[id].minimum[i]):1u;
        unsigned denom=total?total:tracks->used;
        unsigned share=extra*weight+carry;
        x+=wrapped_tables[id].minimum[i]+share/denom;
        carry=share%denom;
        tracks->x[i+1]=(unsigned short)x;
    }
}

/* Measure the two complete cells, including fixed image widths, before
 * fetching. Reuse the sparse visual pair slots and existing table stops. */
static unsigned picture_row_end(const TbTableRow *row)
{
    unsigned end=row->end;
    if(end<article.len && article.text[end]=='\r')++end;
    if(end<article.len && article.text[end]=='\n')++end;
    return end;
}

static int measure_picture_table(TbTableMeasure *font,TbTableColumns *plan,unsigned group,
                                 unsigned used,int full_width)
{
    int widths[2]={32,32};unsigned pictures=0,band=0;
    if(plan->end-group>64 || article.long_table.group==group+1)return 0;
    for(unsigned r=group;r<plan->end;++r){
        const TbTableRow *row=article.table_row+r;
        unsigned begin=row->begin,end=row->end,limit=picture_row_end(row);
        if(row->unsupported || row->cells!=2 || tb_table_span(row,0)!=1 || tb_table_span(row,1)!=1 ||
           (row->flags&TB_ROW_VSPAN) || row->box!=article.table_row[group].box || begin>=end ||
           end-begin>1536 || (begin && article.text[begin-1]!='\n') || stop(NULL))return 0;
        while(band+1<article.bands && article.band[band+1].offset<=begin)++band;
        const TbBand *line=article.band+band;
        if(line->box!=row->box || line->align || line->font_size!=row->font || article_lane[band] || article_inner[band] ||
           (band+1<article.bands && article.band[band+1].offset<limit))return 0;
        const char *sep=memchr(article.text+begin,'\t',end-begin);
        if(!sep || sep<=article.text+begin+1 || sep+2>=article.text+end || sep[-1]!=' ' || sep[1]!=' ' ||
           memchr(sep+1,'\t',article.text+end-sep-1) || used>=TB_FLOW_TABS || !select_table_font(font,row->font))return 0;
        unsigned split=(unsigned)(sep-article.text),images=0;
        int mixed=(row->flags&TB_ROW_PICTURE)!=0;
        if(mixed && ++pictures>TB_ART_FLOATS)return 0;
        for(unsigned c=0;c<2;++c){
            unsigned a=c?split+2:begin,b=c?end:split-1;
            if(a==b)return 0;
            int need=0;
            if(mixed){
                for(unsigned j=0;j<article.count;++j){
                    const TbArticleMark *m=article.mark+j;
                    if(m->kind!=TB_ART_IMAGE || m->offset<a || m->offset>=b)continue;
                    if(++images>1 || m->box!=row->box || m->width<=1 || m->width>=TB_CSS_PERCENT ||
                       (m->height>=TB_CSS_PERCENT && m->height!=TB_CSS_AUTO) ||
                       (m->max_width && m->max_width!=TB_CSS_AUTO && m->max_width!=TB_CSS_PERCENT+100))return 0;
                    if(m->width-1u>TB_THUMB_W)return 0;
                    need=m->width-1;
                }
            }
            for(unsigned p=a;p<b;){
                unsigned q=p;
                while(q<b && article.text[q]!='\r' && article.text[q]!='\n')++q;
                if(q-p>TB_FLOW_ROW_UNITS || (!mixed && q<b))return 0;
                int width=table_text_width(font->dc,reader_unicode,article.text+p,q-p);
                if(width<0)return 0;
                width+=cell_padding(p,q);
                if(width>need)need=width;
                p=q;
                while(p<b && (article.text[p]=='\r' || article.text[p]=='\n'))++p;
            }
            if(need+18>widths[c])widths[c]=need+18;
        }
        if(mixed && images!=1)return 0;
        table_tab_begin[r]=(unsigned short)used;
        table_tabs[used++]=(TbTableStop){(unsigned short)split,0};
    }
    int width=widths[0]+widths[1]+8;
    if(!pictures || width>full_width)return 0;
    plan->width=(unsigned short)width;plan->divider=(unsigned short)widths[0];plan->tracks=(unsigned char)(TB_TABLE_PICTURE_GROUP|pictures);
    for(unsigned r=group;r<plan->end;++r)table_tabs[table_tab_begin[r]].x=plan->divider;
    table_tab_begin[plan->end]=(unsigned short)used;
    return 1;
}

/* Only the leading cells need width measurement: the final cell wraps
 * in the remaining width. No per-row stops, GDI measurement, or allocation
 * is needed on Back, nor does scrolling scan the source table again. */
static int measure_long_table(TbTableMeasure *font,TbTableColumns *plan,unsigned group,
                              unsigned used,int full_width)
{
    const TbLongTable *table=&article.long_table;
    const TbTableRow *first=article.table_row+group;
    unsigned cols=table->cols,begin=first->begin,end=table->end;
    if(table->bad || first->unsupported || cols<2 || cols>TB_LONG_TABLE_COLS ||
       end<=begin || end-begin>TB_LONG_TABLE_BYTES || table->rows>(TB_FLOW_TABS-used)/(cols-1) ||
       !select_table_font(font,first->font))return 0;
    for(unsigned i=0;i<article.bands && article.band[i].offset<end;++i){
        const TbBand *band=article.band+i;
        if(i+1<article.bands && article.band[i+1].offset<=begin)continue;
        if(band->box!=first->box || band->font_size!=first->font || band->align)return 0;
    }
    unsigned widths[TB_LONG_TABLE_COLS-1]={0},rows=0;
    for(unsigned p=begin;p<end;){
        const char *nl=memchr(article.text+p,'\n',end-p);
        unsigned line=nl?(unsigned)(nl-article.text):end;
        unsigned last=line;
        if(last>p && article.text[last-1]=='\r')--last;
        if(last>p){
            if(stop(NULL) || ++rows>table->rows)return 0;
            for(unsigned c=0;c+1<cols;++c){
                const char *tab=memchr(article.text+p,'\t',last-p);
                if(!tab || tab-article.text-p>512)return 0;
                unsigned at=(unsigned)(tab-article.text);
                int pixels=table_text_width(font->dc,reader_unicode,article.text+p,at-p);
                if(pixels<0)return 0;
                unsigned w=(unsigned)pixels+(unsigned)cell_padding(p,at)+14;
                if(w>widths[c])widths[c]=w;
                p=at+1;
            }
            if(memchr(article.text+p,'\t',last-p))return 0;
        }
        p=nl?line+1:end;
    }
    if(rows!=table->rows)return 0;
    unsigned total=0;
    for(unsigned c=0;c+1<cols;++c){
        total+=widths[c];
        if(total+64>(unsigned)full_width)return 0;
        long_stops[c]=(unsigned short)total;
    }
    plan->width=(unsigned short)(total+64);
    return 1;
}

/* Resolve natural widths before choosing container geometry. Only wide
 * tables get at most two compact passes; smaller tables keep author sizes. */
static void prepare_article_tables(int full_width,const int *full_boxes)
{
    if(!article.table_rows)return;
    TbTableMeasure font={0};
    font.base=tb_ui_reader_font();font.selected=TB_READER_FONT_SIZE;
    if(article.bands && !article.band_overflow && font.base &&
       GetObjectA(font.base,sizeof(font.attrs),&font.attrs)==sizeof(font.attrs))font.dc=CreateCompatibleDC(NULL);
    HGDIOBJ old=font.dc?SelectObject(font.dc,font.base):NULL;
    table_tab_begin[0]=0;
    table_track_count=wrapped_table_count=0;
    for(unsigned group=0;group<article.table_rows;){
        TbTableColumns *plan=table_columns+group;
        unsigned end=group+1,from=table_tab_begin[group];
        while(end<article.table_rows && article.table_row[end].group==article.table_row[group].group)++end;
        *plan=(TbTableColumns){.end=(unsigned short)end};
        unsigned first=article.table_row[group].group;
        int wide=0,fit=0;
        int shared=group+1==article.long_table.group;
        if(shared){
            if(old && old!=HGDI_ERROR)measure_long_table(&font,plan,group,from,full_width);
        }else if(old && old!=HGDI_ERROR && (!first || !article.table_row[first-1].unsupported)){
            int mixed=0;
            for(unsigned r=group;r<end;++r)if(article.table_row[r].flags&TB_ROW_PICTURE){mixed=1;break;}
            /* Use the widest direct CSS box, not the viewport, for HTML
             * tables that cannot use the narrow two-column fallback. */
            int table_limit=article.table_row[group].cells>2?full_boxes[article.table_row[group].box]:full_width;
            if(table_limit<=0)goto no_table_fit;
            fit=mixed?measure_picture_table(&font,plan,group,from,full_width):
                measure_table(&font,plan,group,from,table_limit,&wide);
            if(!fit && wide){
                plan->compact=TB_TABLE_COMPACT_FONT;
                wide=0;fit=measure_table(&font,plan,group,from,table_limit,&wide);
                if(!fit && wide){
                    plan->compact=TB_TABLE_SMALL_FONT;
                    fit=measure_table(&font,plan,group,from,table_limit,&wide);
                }
            }
            if(!fit && !mixed){
                fit=measure_wrapped_table(&font,plan,group,from,table_limit,TB_TABLE_COMPACT_FONT);
                if(!fit)fit=measure_wrapped_table(&font,plan,group,from,table_limit,TB_TABLE_SMALL_FONT);
            }
        }
no_table_fit:
        if(!fit)for(unsigned r=group;r<=end;++r)table_tab_begin[r]=(unsigned short)from;
        group=end;
    }
    if(font.dc){
        if(old && old!=HGDI_ERROR)SelectObject(font.dc,old);
        if(font.owned)DeleteObject(font.owned);
        DeleteDC(font.dc);
    }
}

/* Try the full content area for a table or a list that could not reach two
 * tracks. Keep the new geometry only if it fits without losing existing lanes. */
static int widen_for_content(int width,const int *full_boxes)
{
    unsigned char candidates[TB_TABLE_ROWS];
    unsigned count=0;
    for(unsigned group=0;group<article.table_rows;group=table_columns[group].end){
        const TbTableRow *row=article.table_row+group;
        int needed=table_columns[group].width;
        candidates[group]=(unsigned char)(needed && needed<=width && needed>article_box[row->box].w);
        count+=candidates[group];
    }
    for(unsigned k=0;k<article.multicol;++k){
        const TbMulticol *m=article.multi+k;
        if(m->n<2 || multicol_tracks(m,(unsigned)article_box[m->box].w)>=2)continue;
        unsigned full=multicol_tracks(m,(unsigned)full_boxes[m->box]);
        count+=full>=2 && full<=TB_MULTI_LANES;
    }
    if(!count || stop(NULL))return 0;
    struct Bounds boxes[TB_ART_BOXES+1];
    unsigned char lanes[TB_ART_BANDS];
    unsigned short inner[TB_ART_BANDS],gaps[TB_ART_BANDS],centers[TB_ART_BANDS],axis_band[TB_FLEX_PAIRS],axis_end[TB_FLEX_PAIRS];
    size_t box_bytes=(article.boxes+1)*sizeof(*boxes),bands=article.bands;
    memcpy(boxes,article_box,box_bytes);
    memcpy(lanes,article_lane,bands);
    memcpy(inner,article_inner,bands*sizeof(*inner));
    memcpy(gaps,article_gap,bands*sizeof(*gaps));
    memcpy(centers,article_center,bands*sizeof(*centers));
    memcpy(axis_band,article_axis_band,sizeof(axis_band));
    memcpy(axis_end,article_axis_end,sizeof(axis_end));
    article_geometry(width);
    int fit=1,gain=0;
    for(unsigned i=0;i<bands && fit;++i){
        if((lanes[i] && lanes[i]!=article_lane[i]) || (inner[i] && inner[i]!=article_inner[i]))fit=0;
        if(!lanes[i] && (article_lane[i]&MULTICOL_LANE))gain=1;
    }
    for(unsigned group=0;group<article.table_rows && fit;group=table_columns[group].end){
        unsigned box=article.table_row[group].box;
        int needed=table_columns[group].width;
        if(!needed)continue;
        int before=boxes[box].w,after=article_box[box].w;
        if(needed<=before && needed>after)fit=0;
        if(candidates[group] && needed<=after)gain=1;
    }
    if(fit && gain)return 1;
    memcpy(article_box,boxes,box_bytes);
    memcpy(article_lane,lanes,bands);
    memcpy(article_inner,inner,bands*sizeof(*inner));
    memcpy(article_gap,gaps,bands*sizeof(*gaps));
    memcpy(article_center,centers,bands*sizeof(*centers));
    memcpy(article_axis_band,axis_band,sizeof(axis_band));
    memcpy(article_axis_end,axis_end,sizeof(axis_end));
    return 0;
}

static void publish_long_table(unsigned begin,unsigned end,int fit)
{
    /* Reuse the ordinary source-offset map and the native char-index tab
     * arena. Failed groups get stable one-byte replacements, never tabs in
     * the EDIT-only fallback. */
    for(unsigned p=begin;p<end;){
        const char *nl=memchr(article.text+p,'\n',end-p);
        unsigned line=nl?(unsigned)(nl-article.text):end;
        if(fit){
            for(unsigned c=0;c+1<article.long_table.cols;++c){
                const char *tab=memchr(article.text+p,'\t',line-p);
                if(!tab)break; /* Empty separator row between table sections. */
                unsigned at=(unsigned)(tab-article.text);
                text_tabs[at]=(unsigned short)(long_stops[c]|TB_TAB_WRAP);
                p=at+1;
            }
        }else{
            TbTableRow row={.begin=(unsigned short)p,.end=(unsigned short)line,.cells=1};
            fallback_table_row(&row);
        }
        p=nl?line+1:end;
    }
}

static void article_table(int native)
{
    if(!article.table_rows)return;
    memset(text_tabs,0,article.len*sizeof(*text_tabs));
    memset(grid,0,article.table_rows*sizeof(*grid));
    for(unsigned group=0;group<article.table_rows;group=table_columns[group].end){
        const TbTableColumns *plan=table_columns+group;
        int available=article_box[article.table_row[group].box].w;
        int fit=!native && plan->width && plan->width<=available;
        if(group+1==article.long_table.group){
            publish_long_table(article.table_row[group].begin,article.long_table.end,fit);
#ifdef TB_AUTO_DEBUG
            TB_DEBUG_LOG("table-shared","rows=%u cols=%u min=%u width=%d fit=%d",
                (unsigned)article.long_table.rows,(unsigned)article.long_table.cols,(unsigned)plan->width,available,fit);
#endif
            continue; /* Alignment only: no per-row background or border. */
        }
        unsigned pictures=picture_group_count(plan);
        if(pictures){
            if(fit && pictures<=TB_ART_FLOATS-flow_float_count){
                unsigned band=0;
                for(unsigned r=group;r<plan->end && fit;++r){
                    const TbTableRow *row=article.table_row+r;
                    while(band+1<article.bands && article.band[band+1].offset<=row->begin)++band;
                    if(article_lane[band] || article_inner[band])fit=0;
                    if(row->flags&TB_ROW_PICTURE)for(unsigned i=0;i<flow_float_count;++i)
                        if(flow_floats[i].begin<picture_row_end(row) && flow_floats[i].limit>row->begin)fit=0;
                }
            }else fit=0;
        }
        int parallel=is_wrapped_table(plan);
        if(parallel && fit){
            unsigned band=0;
            if(available>TB_UI_PAGE_W)fit=0;
            for(unsigned r=group;r<plan->end && fit;++r)fit=cell_geometry(r,&band);
            if(fit)wrapped_table_stops(plan,available);
        }
        int wrap=!native && !pictures && !parallel && plan->divider && plan->width>available && available>plan->divider+64;
#ifdef TB_AUTO_DEBUG
        if(parallel)TB_DEBUG_LOG("table-wrap","rows=%u-%u cols=%u min=%u width=%d font=%u fit=%d",
            group,(unsigned)plan->end,(unsigned)table_tracks[plan->tracks-1].used,(unsigned)plan->width,available,(unsigned)plan->compact,fit);
        if(plan->tracks && !pictures && !parallel)TB_DEBUG_LOG("table-rowspan","rows=%u-%u cols=%u fit=%d",group,(unsigned)plan->end,
                                     (unsigned)table_tracks[plan->tracks-1].used,fit);
        if(plan->compact)TB_DEBUG_LOG("table-compact","rows=%u-%u font=%u width=%u available=%d fit=%d",
                                      group,(unsigned)plan->end,(unsigned)plan->compact,(unsigned)plan->width,available,fit);
#endif
#ifdef TB_WIN98_DIAGNOSTIC
        {
            char line[128];
            snprintf(line,sizeof(line),"Table rows %u-%u, width %u of %d, fit %d",group,(unsigned)plan->end,
                     (unsigned)plan->width,available,fit);
            tb_win98_trace(line);
        }
#endif
        for(unsigned r=group;r<plan->end;++r){
            if(!fit && !wrap){fallback_table_row(article.table_row+r);continue;}
            if(pictures && (article.table_row[r].flags&TB_ROW_PICTURE)){
                const TbTableRow *row=article.table_row+r;
                unsigned stop=table_tabs[table_tab_begin[r]].stop;
                int right=plan->width-8-plan->divider;
                text_tabs[stop]=FALLBACK_SPACE;
                grid[r].divider=plan->divider; /* width=0: no simple-row strip grid */
                const struct Bounds base=article_box[row->box];
                unsigned index=flow_float_count++;
                while(index && flow_floats[index-1].begin>row->begin){flow_floats[index]=flow_floats[index-1];--index;}
                flow_floats[index]=(TbFlowFloat){row->begin,(unsigned short)(stop+2),(unsigned short)picture_row_end(row),
                    (unsigned short)(base.x+plan->divider),0,0,(short)right,plan->divider};
                continue;
            }
            if(table_tab_begin[r]==table_tab_begin[r+1] && article.table_row[r].begin==article.table_row[r].end)continue;
            grid[r].width=(unsigned short)(wrap || parallel?available:plan->width-4);
            grid[r].divider=wrap?plan->divider:0;
            if(parallel){
                grid[r].tracks=plan->tracks;
                grid[r].edges=TB_GRID_WRAPPED;
                grid[r].shade=(unsigned short)((r-group)>0 && !((r-group)&1));
                grid[r].header=article.table_row[r].header;
            }else if(plan->tracks && !pictures){
                grid[r].tracks=plan->tracks;
                grid[r].cover=table_edges[r].cover;
                grid[r].edges=table_edges[r].edges;
            }else{
                grid[r].shade=(unsigned short)((r-group)>0 && !((r-group)&1));
                grid[r].header=article.table_row[r].header;
            }
            unsigned flags=parallel?TB_TAB_CELL:wrap?TB_TAB_WRAP:0;
            if(plan->compact && article.table_row[r].font>plan->compact)
                flags|=plan->compact==TB_TABLE_SMALL_FONT?TB_TAB_SMALL:TB_TAB_COMPACT;
            for(unsigned c=table_tab_begin[r];c<table_tab_begin[r+1];++c){
                const TbTableStop *tab=table_tabs+c;
                unsigned x=parallel?table_tracks[plan->tracks-1].x[tab->x]:tab->x;
                text_tabs[tab->stop]=(unsigned short)(x | flags);
            }
        }
    }
}
/* Convert disjoint spans only once. Offsets are native EDIT indices AFTER
 * DBCS/UTF-16 conversion and insertion of reserved picture rows. */
static int figure_owns_box(unsigned outer,unsigned inner)
{
    while(inner>outer)inner=article.box[inner-1].parent;
    return inner==outer;
}

/* Locate one disjoint source range and its one resolved image. All ordinary
 * geometry is still available if this optional plan cannot be published. */
static int figure_range(const TbFloatFigure *f,unsigned bands,unsigned *first,unsigned *end)
{
    if(f->begin>=f->after || f->after-f->begin>1536 || f->after>f->limit || f->limit>article.len ||
       (f->begin && article.text[f->begin-1]!='\n') || (f->after<article.len && article.text[f->after-1]!='\n'))return -1;
    unsigned g=0;
    while(g<bands && article.band[g].offset<f->begin)++g;
    if(g==bands || article.band[g].offset!=f->begin)return -1;
    unsigned last=g;
    while(last<bands && article.band[last].offset<f->after && !article_lane[last] && !article_inner[last] &&
          figure_owns_box(f->box,article.band[last].box))++last;
    if(last==g || (last<bands && article.band[last].offset<f->after))return -1;
    int image=-1;
    for(unsigned j=0;j<article.count;++j){
        const TbArticleMark *m=article.mark+j;
        if(m->kind==TB_ART_IMAGE && m->offset>=f->begin && m->offset<f->after){
            if(image>=0 || picture_slot[j]<0 || !figure_owns_box(f->box,m->box))return -1;
            image=(int)j;
        }
    }
    *first=g;*end=last;
    return image;
}

static int figure_inline_insets(const TbColumn *css,int parent,int *left,int *right)
{
    *left=tb_css_pixels(css->ml,parent)+tb_css_pixels(css->pl,parent);
    *right=tb_css_pixels(css->mr,parent)+tb_css_pixels(css->pr,parent);
    return *left>=0 && *right>=0;
}

/* A decoded image plus ordinary caption lines is the safe auto-width case.
 * Reuse the existing worker glyph probe instead of estimating from bytes.
 * The surface is already fitted; reject dependencies on the provisional
 * box width rather than downloading, resizing or measuring the page twice. */
static void prepare_intrinsic_figures(void)
{
    for(unsigned i=0;i<article.figures && !stop(NULL);++i){
        TbFloatFigure *f=article.figure+i;
        const TbBox *owner=article.box+f->box-1;
        const TbColumn *css=&owner->value;
        if((css->width && css->width!=TB_CSS_AUTO) || css->ml>=TB_CSS_PERCENT || css->mr>=TB_CSS_PERCENT ||
           css->pl>=TB_CSS_PERCENT || css->pr>=TB_CSS_PERCENT)continue;
        unsigned g,last;
        int image=figure_range(f,article.bands,&g,&last);
        if(image<0)continue;
        const TbArticleMark *m=article.mark+image;
        if(m->box!=f->box || m->offset!=f->begin || m->alt_end>f->after ||
           (m->width>=TB_CSS_PERCENT && m->width!=TB_CSS_AUTO) ||
           (m->height>=TB_CSS_PERCENT && m->height!=TB_CSS_AUTO) ||
           (m->max_width>=TB_CSS_PERCENT && m->max_width!=TB_CSS_PERCENT+100 && m->max_width!=TB_CSS_AUTO))continue;
        unsigned band=g;
        for(;band<last;++band){
            unsigned box=article.band[band].box;
            struct Bounds v=article_box[box],outer=article_box[f->box];
            if(v.x!=outer.x || v.w!=outer.w)break;
            while(box!=f->box){
                const TbBox *nested=article.box+box-1;
                const TbColumn *s=&nested->value;
                if((s->width && s->width!=TB_CSS_AUTO) || (s->max_width && s->max_width!=TB_CSS_AUTO) ||
                   s->ml>1 || s->mr>1 || s->pl>1 || s->pr>1)break;
                box=nested->parent;
            }
            if(box!=f->box)break;
        }
        if(band!=last)continue;
        /* Do not narrow a geometry box also used by later visible blocks. */
        while(band<article.bands && !figure_owns_box(f->box,article.band[band].box))++band;
        if(band!=article.bands)continue;
        /* Backgrounds on nested blocks must describe the same content box;
         * otherwise narrowing the outer width would leave stale paint bounds. */
        unsigned surface=0;
        for(;surface<article.surfaces;++surface){
            unsigned id=article.surface[surface].box&~TB_SURFACE_OWN_BOX;
            if(id==f->box || !figure_owns_box(f->box,id))continue;
            struct Bounds child=article_box[id],outer=article_box[f->box];
            if(child.x!=outer.x || child.w!=outer.w ||
               article.box[id-1].value.pl>1 || article.box[id-1].value.pr>1)break;
        }
        if(surface!=article.surfaces)continue;
        int parent=article_box[owner->parent].w,left,right;
        if(!figure_inline_insets(css,parent,&left,&right))continue;
        int max=parent-left-right-96;
        if(max>article_box[f->box].w)max=article_box[f->box].w;
        int width=article_views[picture_slot[image]].w;
        if(width<32)width=32;
        if(css->max_width && css->max_width!=TB_CSS_AUTO){
            int cap=tb_css_pixels(css->max_width,parent);
            if(css->border_box)cap-=tb_css_pixels(css->pl,parent)+tb_css_pixels(css->pr,parent);
            if(max>cap)max=cap;
        }
        if(width>max)continue;
        if(m->alt_end<f->after){
            int measured=article_measure_range(g,last,m->alt_end,f->after,f->box,max+1,1,m);
            if(!measured || measured-1>max)continue;
            if(measured-1>width)width=measured-1;
        }
        f->intrinsic=(unsigned short)width;
#ifdef TB_AUTO_DEBUG
        TB_DEBUG_LOG("figure-intrinsic","image=%u width=%d parent=%d",(unsigned)article_views[picture_slot[image]].w,width,parent);
#endif
    }
}

static void publish_figure_plans(unsigned bands)
{
    flow_float_count=0;
    if(!bands)return;
    for(unsigned i=0;i<article.figures;++i){
        const TbFloatFigure *f=article.figure+i;
        unsigned g,last;
        if(figure_range(f,bands,&g,&last)<0)continue;
        const TbBox *owner=article.box+f->box-1;
        struct Bounds parent=article_box[owner->parent],box=article_box[f->box];
        const TbColumn *css=&owner->value;
        int left,right;
        if(!figure_inline_insets(css,parent.w,&left,&right))continue;
        int automatic=!css->width || css->width==TB_CSS_AUTO;
        int width=automatic?f->intrinsic:box.w;
        int outside=left+width+right;
        if(width<=0 || outside>parent.w-96)continue;
        int align_right=f->side==TB_FLOAT_RIGHT;
        int origin=align_right?parent.x+parent.w-width-right:parent.x+left;
        int edge=align_right?parent.x+parent.w-outside:parent.x+outside;
        unsigned b;
        for(b=g;b<last;++b){const struct Bounds v=article_box[article.band[b].box];
            if(v.x<box.x || v.x+v.w>box.x+box.w)break;
        }
        if(b<last)continue;
        flow_floats[flow_float_count++]=(TbFlowFloat){f->begin,f->after,f->limit,(unsigned short)edge,
            f->box,(unsigned short)align_right,(short)(origin-box.x),f->intrinsic};
    }
}

static void publish_surfaces(unsigned count)
{
    flow_surface_count=count;
    for(unsigned i=0;i<count;++i){
        const TbArticleSurface *s=article.surface+i;
        unsigned id=s->box&~TB_SURFACE_OWN_BOX;
        struct Bounds inner=article_box[id];
        int l=inner.x,r=l+inner.w;
        if(s->box&TB_SURFACE_OWN_BOX){
            const TbBox *box=article.box+id-1;
            struct Bounds base=article_box[box->parent];
            l-=tb_css_pixels(box->value.pl,base.w);
            r+=tb_css_pixels(box->value.pr,base.w);
            if(l<base.x)l=base.x;
            if(r>base.x+base.w)r=base.x+base.w;
        }
        for(unsigned f=0;f<flow_float_count;++f)if(flow_floats[f].box && figure_owns_box(flow_floats[f].box,id)){
            const TbFlowFloat *figure=flow_floats+f;
            if(figure->width)r-=inner.w-figure->width;
            l+=figure->shift;r+=figure->shift;break;
        }
        flow_surfaces[i]=(TbFlowSurface){(unsigned short)l,(unsigned short)r,s->parent,0,s->color,s->invisible};
    }
}
enum { LINK_URL=-1, LINK_VIDEO=-2, LINK_LATE_SECTION=-3, LINK_SEARCH=-4 };
static struct {
    unsigned binding;
    char name[40],initial[TB_SEARCH_INITIAL];
    TbSearchFields fields;
} reader_search[TB_READER_SEARCHES];
static unsigned reader_search_count;
static unsigned bind_article_target(const char *url,int action)
{
    if(link_count==LINK_LIMIT || !store_target(link_count,url))return 0;
    /* Republish can follow a details toggle without the download reset. */
    jumps[link_count]=action;
    return ++link_count;
}
static unsigned bind_reader_search(const char *url,const TbArticleMark *mark)
{
    if(reader_search_count==TB_READER_SEARCHES)return 0;
    const char *action=mark->value+1;
    const char *name=action+strlen(action)+1;
    const char *initial=name+strlen(name)+1;
    const char *fixed=initial+strlen(initial)+1,*end=fixed;
    unsigned before=(unsigned)(mark->value[0]-'0'),offset=0,count=0;
    while(*end){
        if(count==TB_SEARCH_FIXED_COUNT)return 0;
        const char *value=end+strlen(end)+1;
        end=value+strlen(value)+1;
        if(++count==before)offset=(unsigned)(end-fixed);
    }
    size_t fixed_bytes=(size_t)(end-fixed);
    if(before>count || fixed_bytes>TB_SEARCH_FIXED_BYTES)return 0;
    char resolved[TB_ADDRESS_LIMIT+1];
    if(!*action)action=url;
    if(!tb_web_resolve(url,action,resolved) || !tb_web_same_origin(url,resolved))return 0;
    unsigned id=bind_article_target(resolved,LINK_SEARCH);
    if(id){
        unsigned index=reader_search_count++;
        reader_search[index].binding=id;
        strcpy(reader_search[index].name,name);
        strcpy(reader_search[index].initial,initial);
        reader_search[index].fields.size=(unsigned)fixed_bytes;
        reader_search[index].fields.query_offset=offset;
        memcpy(reader_search[index].fields.bytes,fixed,fixed_bytes);
    }
    return id;
}
static unsigned bind_article_url(const char *base,const char *href)
{
    char dest[TB_ADDRESS_LIMIT+1];
    if(link_count==LINK_LIMIT || !tb_web_resolve(base,href,dest))return 0;
    return bind_article_target(dest,LINK_URL);
}
static int picture_in_cell_pair(unsigned at)
{
    for(unsigned r=0;r<article.table_rows;++r){
        const TbTableRow *row=article.table_row+r;
        if(row->begin>at)break;
        if(at<row->end && !grid[r].width && grid[r].divider)return 1;
    }
    return 0;
}

/* Only compact ordinary source rows. Paired columns, tables, float ranges
 * and styled surfaces retain their original reserved geometry. */
static int empty_picture_row(const TbArticleMark *m)
{
    return m->kind==TB_ART_IMAGE && !m->owner && !m->surface && m->offset==m->alt_end &&
        m->offset+2<=article.len && !memcmp(article.text+m->offset,"\r\n",2);
}

static unsigned short projected_sum(unsigned term)
{
    return (unsigned short)(term>65535u?65535u:term);
}

/* The axis did not fit horizontally. Insert its edge outside the
 * existing row edge, keeping CSS padding/margin separation and paint. */
static void fold_axis_edge(unsigned short *inside,unsigned short *outside,unsigned char *paint,
                           unsigned extent,unsigned outer,unsigned head)
{
    if(!extent){if(outer>*outside)*outside=(unsigned short)outer;return;}
    unsigned child=*inside+*outside,last=0;
    for(unsigned i=head;i;i=flow_pad_paint[i-1].next){
        TbPadPaint *p=flow_pad_paint+i-1;
        p->extent=projected_sum(p->extent+child);
        last=i;
    }
    if(last){flow_pad_paint[last-1].next=*paint;*paint=(unsigned char)head;}
    *inside=projected_sum(extent+child);
    *outside=(unsigned short)outer;
}

static void project_margin(TbBlockMargin m)
{
    if(m.axis && article_axis_band[m.axis-1]){
        TbBlockMargin *axis=flow_axes+m.axis-1;
        if(m.top || m.inside_top || m.gap){axis->top=m.top;axis->inside_top=m.inside_top;
            axis->paint_top=m.paint_top;axis->gap=m.gap;}
        if(m.bottom || m.inside_bottom){axis->bottom=m.bottom;axis->inside_bottom=m.inside_bottom;
            axis->paint_bottom=m.paint_bottom;}
        return;
    }
    TbBlockMargin *last=flow_margin_count?flow_margins+flow_margin_count-1:NULL;
    if(!last || last->at!=m.at){m.axis=0;flow_margins[flow_margin_count++]=m;return;}
    last->gap=projected_sum(last->gap+m.gap);
    if(m.axis){
        fold_axis_edge(&last->inside_top,&last->top,&last->paint_top,m.inside_top,m.top,m.paint_top);
        fold_axis_edge(&last->inside_bottom,&last->bottom,&last->paint_bottom,m.inside_bottom,m.bottom,m.paint_bottom);
        return;
    }
    if(m.top>last->top)last->top=m.top;
    if(m.bottom>last->bottom)last->bottom=m.bottom;
    /* Alt text removal can project more than one source edge here. */
    if(m.inside_top>last->inside_top){last->inside_top=m.inside_top;last->paint_top=m.paint_top;}
    if(m.inside_bottom>last->inside_bottom){last->inside_bottom=m.inside_bottom;last->paint_bottom=m.paint_bottom;}
}

/* Insert geometrical events at an existing hard boundary. No synthetic
 * text or EDIT row is needed, including when several grids share an offset. */
static void project_paint_grid(const TbPaintGrid *grid,unsigned at)
{
    if(!grid->n || grid->n>grid->rows)return;
    struct Bounds box=article_box[grid->box];
    if(box.w<grid->width)return;
    int occupied=(grid->rows-1)*grid->gap;
    for(unsigned i=0;i<grid->rows;++i)occupied+=grid->track[i];
    int slack=grid->height-occupied,top=0;
    TbFlowPack pack=tb_flow_pack(grid->mode,grid->rows,slack,0);
    const TbPaintItem *row[TB_PAINT_GRID_ROWS]={0};
    for(unsigned i=0;i<grid->n;++i)row[grid->item[i].row-1]=grid->item+i;
    TbFlowBand *head=flow_bands+flow_count++;
    *head=(TbFlowBand){.at=(unsigned short)at,.lane=TB_FLOW_PAINT_GRID,
                       .line_height=(unsigned short)(slack<0?occupied:grid->height),.surface=grid->surface};
    for(unsigned i=0;i<grid->rows;++i){
        const TbPaintItem *item=row[i];
        if(item && item->surface){
            TbFlowSurface *s=flow_surfaces+item->surface-1;
            s->left=(unsigned short)box.x;
            s->right=(unsigned short)(box.x+(item->width?item->width:grid->width));
            flow_bands[flow_count++]=(TbFlowBand){.at=(unsigned short)at,.lane=TB_FLOW_PAINT_ITEM,
                .gap=(unsigned short)(top+(pack.share?pack.share/pack.divisor:0)),
                .line_height=item->height?item->height:grid->track[i],.surface=item->surface};
            ++head->center;
        }
        top+=grid->track[i]+grid->gap;
        pack.share+=pack.step;
    }
}

/* Verify that each ordinary edge belongs to exactly one source item. If a
 * wrapper shares an edge, keep ordinary flow and its original margin records. */
static int single_grid_fits(const TbPaintGrid *grid,unsigned margin,int available,int tracks[3])
{
    int width=grid->width?grid->width:available;
    if(width>available)return 0;
    if(margin && article.margin[margin-1].at==grid->at)--margin;
    for(unsigned i=0;i<grid->n;++i){
        const TbPaintItem *item=grid->item+i;
        if(width<32+(item->width&255)+(item->width>>8))return 0;
        unsigned end=item->end;
        while(end>item->begin && (article.text[end-1]=='\r' || article.text[end-1]=='\n'))--end;
        unsigned seen=0;
        while(margin<article.margins && article.margin[margin].at<item->end){
            const TbBlockMargin *edge=article.margin+margin++;
            if(edge->gap || edge->axis)return 0;
            if(edge->at==item->begin && edge->top==item->zero &&
               edge->inside_top==(item->height&255u) && !edge->bottom && !edge->inside_bottom)seen|=1;
            else if(edge->at==end && edge->bottom==item->margin_bottom &&
                    edge->inside_bottom==(item->height>>8) && !edge->top && !edge->inside_top)seen|=2;
            else return 0;
        }
        if(((item->zero || (item->height&255u)) && !(seen&1)) ||
           ((item->margin_bottom || (item->height>>8)) && !(seen&2)))return 0;
    }
    tracks[0]=width;
    return 1;
}

static void project_repeat_paint(const TbPaintGrid *grid,unsigned at)
{
    TbRepeatCell plan[TB_PAINT_GRID_CELLS];
    const struct Bounds box=article_box[grid->box];
    if(!repeat_plan(grid,box.w,plan))return;
    flow_bands[flow_count++]=(TbFlowBand){.at=(unsigned short)at,.lane=TB_FLOW_TEXT_GRID,
        .center=grid->n,.gap=grid->gap,.surface=grid->surface,.x=TB_PAINT_GRID_REPEAT,
        .pad_left=grid->marks&255u,.pad_right=grid->marks>>8};
    for(unsigned i=0;i<grid->n;++i){
        const TbPaintItem *item=grid->item+i;
        unsigned x=box.x+plan[i].x,width=plan[i].w;
        flow_bands[flow_count++]=(TbFlowBand){.at=(unsigned short)at,.lane=TB_FLOW_TEXT_ITEM,
            .gap=plan[i].slot,.w=(unsigned short)width,.pad_left=item->height,.inner=item->surface};
        if(item->surface){
            TbFlowSurface *surface=flow_surfaces+item->surface-1;
            surface->left=(unsigned short)x;
            surface->right=(unsigned short)(x+width);
            surface->positioned=plan[i].slot==0;
        }
    }
}

static uint32_t repeat_rows_mask(unsigned start,unsigned span)
{
    return (UINT32_MAX>>(GRID_REPEAT_COLS-span))<<start;
}

static void project_repeat_rows(const TbPaintGrid *grid,unsigned at)
{
    const struct Bounds box=article_box[grid->box];
    unsigned track=grid->track[0],step=track+grid->gap;
    if(!grid->n || !track || grid->height<track || box.w<=0 || grid->width>box.w)return;
    unsigned repetitions=(grid->height+grid->gap)/step;
    if(repetitions>GRID_REPEAT_COLS)return;
    unsigned char first[TB_PAINT_GRID_CELLS],last[TB_PAINT_GRID_CELLS];
    uint32_t occupied=0;
    for(unsigned i=0;i<grid->n;++i){
        const TbPaintItem *item=grid->item+i;
        unsigned lines=tb_repeat_item_lines(item);
        unsigned a=lines&127u,b=lines>>7;
        int start=repeat_line_index(a,repetitions),end=repeat_line_index(b,repetitions);
        unsigned span_line=a>=TB_REPEAT_LINE_SPAN?a:b;
        unsigned span=span_line>=TB_REPEAT_LINE_SPAN?span_line-TB_REPEAT_LINE_SPAN+1u:1u;
        if(start>end){
            if(start!=REPEAT_AUTO_LINE){int swap=start;start=end;end=swap;}
            else if(!item->margin_bottom)start=end-(int)span;
        }
        if(item->margin_bottom){
            first[i]=(unsigned char)(start>=0 && start<=(int)repetitions?start:REPEAT_AUTO_LINE);
            last[i]=(unsigned char)(end>=0 && end<=(int)repetitions && end!=start?end:REPEAT_AUTO_LINE);
            continue;
        }
        if(start!=REPEAT_AUTO_LINE){
            if(end==REPEAT_AUTO_LINE || end==start)end=start+(int)span;
            if(start<0 || end>(int)repetitions)return; /* Would need implicit rows. */
            uint32_t mask=repeat_rows_mask((unsigned)start,(unsigned)(end-start));
            if(occupied&mask)return; /* Auto columns would need another track. */
            occupied|=mask;
        }else end=(int)span;
        first[i]=(unsigned char)start;
        last[i]=(unsigned char)end;
    }
    unsigned cursor=0;
    for(unsigned i=0;i<grid->n;++i){
        if(grid->item[i].margin_bottom || first[i]!=REPEAT_AUTO_LINE)continue;
        unsigned span=last[i];
        while(cursor+span<=repetitions && (occupied&repeat_rows_mask(cursor,span)))++cursor;
        if(cursor+span>repetitions)return;
        first[i]=(unsigned char)cursor;
        last[i]=(unsigned char)(cursor+span);
        occupied|=repeat_rows_mask(cursor,span);
        cursor+=span;
    }
    uint32_t kept=(grid->track[1]&TB_PAINT_REPEAT_FIT)?occupied:repeat_rows_mask(0,repetitions);
    unsigned count=repeat_rank(kept,repetitions);
    unsigned flexible=(grid->track[1]&TB_PAINT_REPEAT_FLEX) && count?grid->height-(count-1u)*grid->gap:0;
    TbFlowBand *head=flow_bands+flow_count++;
    *head=(TbFlowBand){.at=(unsigned short)at,.lane=TB_FLOW_PAINT_GRID,.x=TB_PAINT_GRID_REPEAT_ROWS,
        .line_height=grid->height,.surface=grid->surface,.pad_left=grid->marks&255u,.pad_right=grid->marks>>8};
    for(unsigned i=0;i<grid->n;++i){
        const TbPaintItem *item=grid->item+i;
        if(!item->surface)continue;
        int overlay=item->margin_bottom==TB_REPEAT_PAINT_OVERLAY;
        unsigned start=first[i]==REPEAT_AUTO_LINE?0:repeat_rank(kept,first[i]);
        unsigned end=last[i]==REPEAT_AUTO_LINE?0:repeat_rank(kept,last[i]);
        unsigned top=repeat_prefix(start,0,count,0,track,flexible)+(start && start==count?start-1u:start)*grid->gap;
        unsigned bottom=last[i]==REPEAT_AUTO_LINE?grid->height:
            repeat_prefix(end,0,count,0,track,flexible)+(end?end-1u:0)*grid->gap;
        if(bottom<=top)continue;
        unsigned width=overlay || !grid->width?(unsigned)box.w:grid->width;
        TbFlowSurface *surface=flow_surfaces+item->surface-1;
        surface->left=(unsigned short)box.x;
        surface->right=(unsigned short)(box.x+width);
        surface->positioned=(unsigned char)overlay;
        flow_bands[flow_count++]=(TbFlowBand){.at=(unsigned short)at,.lane=TB_FLOW_PAINT_ITEM,
            .gap=(unsigned short)top,.line_height=(unsigned short)(bottom-top),.surface=item->surface};
        ++head->center;
    }
}

/* Only nonempty items consume source bands. Empty items borrow the next
 * boundary and use the same track geometry without emitting an EDIT row. */
static int text_grid_fits(const TbPaintGrid *grid,unsigned band,unsigned bands,unsigned margin,int tracks[3],
                          TbRepeatCell plan[TB_PAINT_GRID_CELLS],const TbPaintGrid *tail_parent)
{
    int available=article_box[grid->box].w,stack_child=0;
    unsigned peer_index=media_peer_index(grid);
    if(grid->tail_peer && (!tail_parent || tail_parent->tail_box!=grid->box || tail_parent->end!=grid->at))return 0;
    if(grid->mode==TB_PAINT_GRID_SINGLE){
        if(!single_grid_fits(grid,margin,available,tracks))return 0;
    }else{
        if(grid->mode==TB_PAINT_GRID_REPEAT){
            if(!repeat_plan(grid,available,plan))return 0;
        }else if(grid->height?available<grid->width:!natural_grid_tracks(grid,available,tracks)){
            if(!grid->tail_peer)return 0;
            stack_child=1;
        }
        if((margin && article.margin[margin-1].at==grid->at) ||
           (margin<article.margins && article.margin[margin].at<grid->end))return 0;
    }
    unsigned first_band=band;
    for(unsigned i=0;i<grid->n;++i){
        const TbPaintItem *item=grid->item+i;
        if(stack_child && i!=peer_index && available<32+(item->width&255)+(item->width>>8))return 0;
        if(item->begin!=item->end && ((grid->height && (item->width?item->width:grid->width)<32) || band==bands ||
           article.band[band++].offset!=item->begin))return 0;
    }
    if(!(band<bands?article.band[band].offset==grid->end:grid->end==article.len))return 0;
    if(grid->mode==TB_PAINT_GRID_MEDIA){
        int image=picture_slot[grid->marks-1u];
        unsigned col=grid->track[0]?0:1;
        if(grid->tail_peer){
            const TbPaintItem *peer=grid->item+peer_index;
            tracks[2]=article_box[tail_parent->box].w-available-tail_parent->width;
            if(tracks[2]<32+(peer->width&255)+(peer->width>>8))return 0;
            if(stack_child){
                if(image>=0 && (int)article_views[image].w>available)return 0;
                tracks[0]=0;
                tracks[1]=available;
                return 1;
            }
        }
        if(image>=0){
            int width=article_views[image].w;
            if(width>tracks[col])return 0;
            if(!grid->tail_box){
                int cap=tracks[col];
                for(unsigned i=0;i<grid->n && width<cap;++i){
                    const TbPaintItem *item=grid->item+i;
                    int content=item->begin!=item->end;
                    if(item->row==7u+col){
                        int padding=(item->width&255)+(item->width>>8);
                        int measured=content?article_measure_range(first_band,first_band+1,
                            item->begin,item->end,grid->box,cap-padding,1,NULL):1;
                        int wanted=measured?measured-1+padding:cap;
                        if(wanted<32+padding)wanted=32+padding;
                        if(wanted>width)width=wanted;
                    }
                    first_band+=content;
                }
                tracks[1u-col]+=cap-width;
                tracks[col]=width;
            }
        }
#ifdef TB_AUTO_DEBUG
        if(grid->tail_box)TB_DEBUG_LOG("nested-media-grid","start=%u tail=%u track=%d",grid->at,grid->end,tracks[0]);
#endif
    }
    return 1;
}

static void project_text_item(const TbPaintGrid *grid,unsigned i,TbFlowBand *band,const int tracks[3],
                              const TbRepeatCell plan[TB_PAINT_GRID_CELLS])
{
    const TbPaintItem *item=grid->item+i;
    if(!grid->height){
        int single=grid->mode==TB_PAINT_GRID_SINGLE;
        int stack_child=grid->tail_peer && !tracks[0];
        if(!i)flow_bands[flow_count++]=(TbFlowBand){.at=band->at,.lane=TB_FLOW_TEXT_GRID,
            .center=grid->n,.gap=stack_child?0:grid->gap,.surface=grid->surface,.w=stack_child?3:grid->rows,
            .x=single?TB_PAINT_GRID_SINGLE:grid->mode==TB_PAINT_GRID_MEDIA?TB_PAINT_GRID_MEDIA:0,
            .align=grid->tail_peer,.pad_left=grid->mode==TB_PAINT_GRID_MEDIA?grid->track[2]:0,
            .pad_right=grid->tail_box?grid->gap:0};
        unsigned x=article_box[grid->box].x,width,slot=item->row,span=single?0:item->zero;
        if(i==media_peer_index(grid)){
            const struct Bounds *parent=article_box+article.box[grid->box-1].parent;
            width=tracks[2];
            x=(unsigned)parent->x;
            if(grid->tail_peer==TB_GRID_PEER_LAST)x+=(unsigned)parent->w-width;
        }else if(stack_child){
            unsigned child_item=i-(grid->tail_peer==TB_GRID_PEER_FIRST);
            width=tracks[1];
            slot=1+3*child_item;
            span=0;
        }else if(grid->mode==TB_PAINT_GRID_REPEAT){
            x+=plan[i].x;
            width=plan[i].w;
            slot=plan[i].slot;
            span=0;
        }else{
            unsigned col=single?0:(item->row-1u)%3u;
            for(unsigned k=0;k<col;++k)x+=tracks[k]+grid->width;
            width=tracks[col];
            if(!single)for(unsigned k=1;k<=(span&3u);++k)width+=grid->width+tracks[col+k];
        }
        band->lane=TB_FLOW_TEXT_ITEM;
        band->x=(unsigned short)(x+(item->width&255u));
        band->w=(unsigned short)(width-(item->width&255u)-(item->width>>8));
        band->gap=(unsigned short)slot;
        band->center=(unsigned short)span;
        if(single)band->axes=(unsigned short)(item->zero|((unsigned)item->margin_bottom<<8));
        band->pad_left=item->height&255u;band->pad_right=item->height>>8;
        band->inner=item->surface;
        if(item->surface){
            TbFlowSurface *s=flow_surfaces+item->surface-1;
            s->left=(unsigned short)x;s->right=(unsigned short)(x+width);
        }
        return;
    }
    int occupied=(grid->rows-1)*grid->gap;
    for(unsigned k=0;k<grid->rows;++k)occupied+=grid->track[k];
    int height=occupied>grid->height?occupied:grid->height;
    if(!i)flow_bands[flow_count++]=(TbFlowBand){.at=band->at,.lane=TB_FLOW_TEXT_GRID,
        .center=grid->n,.line_height=(unsigned short)height,.surface=grid->surface};
    unsigned row=item->row-1;
    TbFlowPack pack=tb_flow_pack(grid->mode,grid->rows,height-occupied,0);
    int top=(pack.share+(int)row*pack.step)/pack.divisor;
    for(unsigned k=0;k<row;++k)top+=grid->track[k]+grid->gap;
    band->lane=TB_FLOW_TEXT_ITEM;
    band->x=(unsigned short)article_box[grid->box].x;
    band->w=item->width?item->width:grid->width;
    band->gap=(unsigned short)top;
    band->center=item->height?item->height:grid->track[row];
    band->inner=item->surface;
    if(item->surface){
        TbFlowSurface *s=flow_surfaces+item->surface-1;
        s->left=band->x;s->right=(unsigned short)(band->x+band->w);
    }
}

static int publish_article(HWND edit,const char *url,int native_images)
{
    if(page_wide)tb_scroll_widen(edit);
    unsigned from=0,bytes=0,units=0,omit_until=0;
    unsigned image_owners[TB_ART_IMAGE_VIEWS],image_count=0;
    int unicode=IsWindowUnicode(edit);
    unsigned i=0,r=0,bound=0,bindings[TB_ART_MARKS]={0};
    /* Merge mark and run boundaries in source order. A closing run precedes
     * a picture gap at the same offset; an opening run follows that gap. */
    static TbTextRun mapped[TB_ART_RUNS];
    unsigned gr=0,ge=0,g=0,ng=native_images || article.band_overflow?0:article.bands;
    const struct Bounds *box=article_box;
    flow_count=flow_image_count=link_count=target_used=0;
    reader_search_count=0;
    publish_figure_plans(ng);
    article_table(native_images);
    unsigned paint=0,paints=!native_images && article_paint_grids(ng)?article.paint_grids:0;
    publish_surfaces(ng || paints?article.surfaces:0);
    unsigned figure_event=0;
    const TbPaintGrid *text_grid=NULL,*tail_parent=NULL;
    int grid_tracks[3];
    TbRepeatCell repeat_cells[TB_PAINT_GRID_CELLS];
    unsigned text_item=0;
    int compact=ng && !paints && !article.table_rows && !article.pairs && !article.figures && !article.multicol;
    unsigned missing_end=~0u,last_image_end=~0u,last_image_small=0;
    flow_inset_count=flow_tab_count=flow_margin_count=0;
    tb_scroll_image(NULL,0);
    unsigned margin=0,margin_count=ng?article.margins:0,fragment=~0u;
    unsigned short axes[TB_ART_BANDS];
    flow_axis_count=0;
    if(margin_count){
        uint32_t used=0;
        if(article.pad_paints)memcpy(flow_pad_paint,article.pad_paint,article.pad_paints*sizeof(*flow_pad_paint));
        for(unsigned k=0;k<margin_count;++k){
            unsigned axis=article.margin[k].axis;
            if(axis && article_axis_band[axis-1]){used|=UINT32_C(1)<<(axis-1);if(axis>flow_axis_count)flow_axis_count=axis;}
        }
        if(used){
            memset(axes,0,ng*sizeof(*axes));
            memset(flow_axes,0,flow_axis_count*sizeof(*flow_axes));
            for(unsigned k=0;k<flow_axis_count;++k)if(used&(UINT32_C(1)<<k)){
                unsigned band=article_axis_band[k];
                unsigned end=article_axis_end[k];
                axes[(band&~TB_AXIS_INNER)-1]|=(unsigned short)((k+1)<<(band&TB_AXIS_INNER?TB_FLOW_AXIS_INNER_SHIFT:0));
                if(end)axes[end-1]|=(unsigned short)((k+1)<<TB_FLOW_AXIS_END_SHIFT);
            }
        }
    }
    published_fragment=-1;
    if(initial_fragment && article.fragment_at>=0){
        unsigned start=(unsigned)article.fragment_at;
        fragment=start;
        while(article.text[fragment]=='\r' || article.text[fragment]=='\n')++fragment;
        /* Blank anchors belong to the following row; an image owns its row
         * even when its alt text is removed from the publication. */
        for(unsigned k=0;k<article.count && article.mark[k].offset<fragment;++k)
            if(article.mark[k].offset>=start && (picture_slot[k]>=0 || (compact && empty_picture_row(article.mark+k)))){fragment=article.mark[k].offset;break;}
        if(fragment>=article.len)fragment=~0u;
    }
    while(i<article.count || r<article.runs || g<ng || ge<article.table_rows || gr<article.table_rows || margin<margin_count || figure_event<3*flow_float_count || fragment!=~0u || paint<paints || text_grid) {
        unsigned mo=i<article.count?article.mark[i].offset:~0u;
        unsigned ro=r<article.runs?(bound?article.run[r].end:article.run[r].begin):~0u;
        unsigned off=mo<ro?mo:ro;
        unsigned bo=g<ng?article.band[g].offset:~0u;if(bo<off)off=bo;
        unsigned go=gr<article.table_rows?article.table_row[gr].begin:~0u;if(go<off)off=go;
        unsigned eo=ge<gr?article.table_row[ge].end:~0u;if(eo<from)eo=from;if(eo<off)off=eo;
        unsigned gap_at=margin<margin_count?article.margin[margin].at:~0u;
        if(gap_at<off)off=gap_at;
        unsigned paint_at=paint<paints?article.paint_grid[paint].at:~0u;
        if(paint_at<off)off=paint_at;
        const TbPaintItem *pending=text_grid?text_grid->item+text_item:NULL;
        unsigned empty_at=pending && pending->begin==pending->end?pending->begin:~0u;
        if(empty_at<off)off=empty_at;
        if(fragment<off)off=fragment;
        unsigned short *figure_at=NULL;
        if(figure_event<3*flow_float_count){
            TbFlowFloat *f=flow_floats+figure_event/3;
            switch(figure_event%3){case 0:figure_at=&f->begin;break;
                case 1:figure_at=&f->after;break;default:figure_at=&f->limit;break;}
            if(*figure_at<off)off=*figure_at;
        }
        if(off==~0u)goto bad;
        unsigned begin=from<omit_until?omit_until:from;
        if(begin<off && !article_span(begin,off,&bytes,&units))goto bad;
        from=off;
        if(figure_at && *figure_at==off){*figure_at=(unsigned short)(unicode?units:bytes);++figure_event;continue;}
        if(fragment==off){missing_end=~0u;published_fragment=(int)(unicode?units:bytes);fragment=~0u;continue;}
        if(eo==off){grid[ge++].end=(unsigned short)(unicode?units:bytes);continue;}
        if(gap_at==off){
            missing_end=~0u;
            TbBlockMargin gap=article.margin[margin++];
            gap.at=(unsigned short)(unicode?units:bytes);
            project_margin(gap);
            continue;
        }
        if(go==off){grid[gr++].at=(unsigned short)(unicode?units:bytes);continue;}
        if(empty_at==off){
            TbFlowBand band={.at=(unsigned short)(unicode?units:bytes)};
            project_text_item(text_grid,text_item++,&band,grid_tracks,repeat_cells);
            flow_bands[flow_count++]=band;
            if(text_item==text_grid->n)text_grid=NULL;
            continue;
        }
        if(paint_at==off){
            unsigned first=paint;
            do{++paint;}while(paint<paints && article.paint_grid[paint].at==off);
            /* One resume band after all same-offset grids, never an empty
             * ordinary band between consecutive paint events. */
            TbFlowBand normal={0};
            int resume=bo!=off && off<article.len;
            unsigned before=flow_count;
            if(resume){
                if(!before)continue;
                normal=flow_bands[before-1];
                if(normal.lane || normal.inner || normal.axes || normal.at>=(unicode?units:bytes))continue;
            }
            if(off<omit_until)continue;
            for(unsigned j=first;j<paint;++j){
                const TbPaintGrid *grid=article.paint_grid+j;
                if(grid->end==grid->at){
                    if(grid->mode==TB_PAINT_GRID_REPEAT)project_repeat_paint(grid,unicode?units:bytes);
                    else if(grid->mode==TB_PAINT_GRID_REPEAT_ROWS)project_repeat_rows(grid,unicode?units:bytes);
                    else project_paint_grid(grid,unicode?units:bytes);
                }else if(bo==off && text_grid_fits(grid,g,ng,margin,grid_tracks,repeat_cells,tail_parent)){
                    text_grid=grid;text_item=0;
                    tail_parent=grid->tail_box?grid:NULL;
                }
            }
            if(resume && flow_count!=before){normal.at=(unsigned short)(unicode?units:bytes);flow_bands[flow_count++]=normal;}
            continue;
        }
        if(bo==off){missing_end=~0u;unsigned lane=article_lane[g],align=article.band[g].align;struct Bounds v=box[article.band[g].box];
            int multi=(lane&MULTICOL_LANE)!=0;
            if(multi){lane&=~MULTICOL_LANE;v=(struct Bounds){article_gap[g],article_center[g]};}
            unsigned gap=lane==TB_FLOW_WRAP_START || (article_inner[g]&TB_FLOW_PACK_DISTRIBUTE)?article_gap[g]:0;
            unsigned center=!multi && (lane==TB_FLOW_WRAP_START || lane==TB_FLOW_LEFT)?article_center[g]:0;
            if(lane>=TB_FLOW_LABEL_FIRST && lane<=TB_FLOW_LABEL_LAST){
                v=box[article.box[article.band[g].box-1].parent];gap=article_gap[g];center=article_center[g];}
            unsigned short size=article.band[g].font_size,leading=article.band[g].line_height,inner=article_inner[g];
            if(g+1==ng && article.viewport_tail==bo+1 && !lane && !inner)
                inner=(unsigned short)(TB_FLOW_VIEWPORT_TAIL|(article.viewport_surface<<TB_FLOW_CARD_SHIFT));
            unsigned short keys=flow_axis_count?axes[g]:0;
            ++g;
            TbFlowBand band={(unsigned short)(unicode?units:bytes),(unsigned short)v.x,(unsigned short)v.w,(unsigned short)lane,(unsigned short)align,(unsigned short)gap,(unsigned short)center,0,0,size,leading,inner,article.band[g-1].surface,keys,article.band[g-1].tab_size};
            if(text_grid){
                project_text_item(text_grid,text_item++,&band,grid_tracks,repeat_cells);
                flow_bands[flow_count++]=band;
                if(text_item==text_grid->n)text_grid=NULL;
                continue;
            }
            const TbFlowBand *last=flow_count?flow_bands+flow_count-1:NULL;
            if(multi && last && (lane==TB_FLOW_LEFT_MORE || lane==TB_FLOW_RIGHT_MORE || lane==TB_FLOW_THIRD_MORE))
                continue; /* Proven uniform: one measure/publish chunk per column. */
            if(!last || lane || last->lane || last->align!=align || last->x!=v.x || last->w!=v.w ||
               last->font_size!=size || last->line_height!=leading || last->tab_size!=band.tab_size || inner!=last->inner || keys || article.band[g-1].surface!=last->surface)
                flow_bands[flow_count++]=band;
            continue;}
        if(ro==off && bound){mapped[r++].end=(unsigned short)(unicode?units:bytes);bound=0;continue;}
        if(mo==off) {
            mark_index[i]=unicode?units:bytes;
            /* Reserve active search links during the existing mark pass. */
            if(article.mark[i].kind==TB_ART_SEARCH_READY)
                bindings[i]=bind_reader_search(url,article.mark+i);
            /* The fallback has no author block paint. Do not blit pixels
             * flattened on a different matte; leave their replacement text. */
            unsigned surface=article.mark[i].surface;
            unsigned visible_surface=surface;
            while(visible_surface && article.surface[visible_surface-1].invisible)
                visible_surface=article.surface[visible_surface-1].parent;
            if(picture_slot[i]>=0 && (!native_images || article.band_overflow || !visible_surface ||
                article.surface[visible_surface-1].color==tb_ui_background())){
                const TbImageView *thumb=article_views+picture_slot[i];
                unsigned rows=1;
                if(ng){
                    const TbArticleMark *m=article.mark+i;
                    const TbFlowBand *last=flow_count?flow_bands+flow_count-1:NULL;
                    int grid_image=last && last->lane==TB_FLOW_TEXT_ITEM && last->at==mark_index[i];
                    unsigned flags=!m->box && !m->surface && !grid_image && !picture_in_cell_pair(off)?TB_FLOW_IMAGE_ROOT:0;
                    if(m->picture_flags&TB_PICTURE_INVISIBLE)flags|=TB_FLOW_IMAGE_HIDDEN;
                    unsigned small=thumb->w<=64 && thumb->h<=64;
                    if(compact && small && last_image_small && off==last_image_end)
                        flags|=m->picture_flags&(TB_PICTURE_JOIN|TB_PICTURE_SPACE);
                    flow_images[flow_image_count++]=(TbFlowImage){mark_index[i],thumb,flags,0};
                    last_image_end=m->alt_end+2u;last_image_small=small;
                }
                else rows=tb_scroll_add_image(thumb,mark_index[i],(article.mark[i].picture_flags&TB_PICTURE_INVISIBLE)!=0);
                if(rows){
                    image_owners[image_count++]=article.mark[i].owner;
                    if(article.mark[i].alt_end>off)omit_until=article.mark[i].alt_end;
                    /* The parser supplies the first row in either layout. */
                    --rows;
                    if(2*rows>=VIEW_LIMIT-bytes)goto bad;
                    for(unsigned j=0;j<rows;++j){display[bytes++]='\r';display[bytes++]='\n';}
                    units+=2*rows;
                }
            }
            /* Missing decorative rows otherwise produce screens of blank space.
             * Emit a single honest notice for consecutive unavailable images in
             * the same band; source offsets still drive all boundary events. */
            if(compact && picture_slot[i]<0 && empty_picture_row(article.mark+i)){
                if(missing_end==off)omit_until=off+2;
                else{
                    static const char notice[]="[Image unavailable]";
                    unsigned n=sizeof(notice)-1;
                    if(n>=VIEW_LIMIT-bytes)goto bad;
                    memcpy(display+bytes,notice,n);bytes+=n;units+=n;
                }
                missing_end=off+2;
            }else missing_end=~0u;
            ++i;
        }else {mapped[r]=article.run[r];mapped[r].begin=(unsigned short)(unicode?units:bytes);bound=1;}
    }
    if(from<omit_until)from=omit_until;
    if (!article_span(from,article.len,&bytes,&units)) goto bad;
    display[bytes]=0;
    if (article.truncated && bytes+32<VIEW_LIMIT)
        strcat(display,article.next_range && article_stamp?"\r\n[Scroll down to continue]":"\r\n[End of reading preview]");
    /* Prioritize section navigation even on a page with hundreds of URLs. */
    for(unsigned pass=0;pass<2;++pass)for(unsigned i=0;i<article.count && link_count<LINK_LIMIT;++i){
        TbArticleMark *m=article.mark+i;
        if(m->kind!=(pass?TB_ART_NAMED_SECTION:TB_ART_SECTION))continue;
        char dest[TB_ADDRESS_LIMIT+1];
        int w=MultiByteToWideChar(CP_UTF8,0,m->value,-1,wide,VIEW_LIMIT);
        dest[0]='#';if(!w || !WideCharToMultiByte(CP_ACP,0,wide,w,dest+1,TB_ADDRESS_LIMIT,NULL,NULL))continue;
        if(!store_target(link_count,dest))continue;
        unsigned at=m->offset;
        /* Empty anchors just before a heading belong to its row, not the
         * previous paragraph's terminator. Don't skip an image placeholder. */
        while(article.text[at]=='\r' || article.text[at]=='\n')++at;
        int destination=-1;
        for(unsigned j=i+1;j<article.count && article.mark[j].offset<at;++j)
            if(picture_slot[j]>=0 || (compact && empty_picture_row(article.mark+j))){destination=(int)mark_index[j];break;}
        jumps[link_count]=destination>=0?destination:(int)(mark_index[i]+at-m->offset);bindings[i]=++link_count;
    }
    /* On a clipped main lane the retained rail provides the way out of
     * the preview. Let its first external destinations share the URL pool. */
    if(article.rail_mark){
        unsigned promised=0;
        for(unsigned k=article.rail_mark-1;k<article.count && link_count<LINK_LIMIT && promised<8;++k){
            const TbArticleMark *m=article.mark+k;
            if(m->kind!=TB_ART_LINK || !m->nav_link || m->local_target || m->value[0]=='#')continue;
            bindings[k]=bind_article_url(url,m->value);
            promised+=bindings[k]!=0;
        }
    }
    /* Keep reading links ahead of sidebar URLs in the same resolved target
     * slots/pool. Ordinary pages do not need another mark traversal. */
    unsigned char nav_marks[TB_ART_NAV_LINKS];unsigned nav_count=0,top_target=0;
    for(unsigned k=0;k<article.count;++k){
        TbArticleMark *m=article.mark+k;
        if(m->kind==TB_ART_DISCLOSURE){bindings[k]=TB_WEB_DISCLOSURE_ACTION+m->owner;continue;}
        if(m->kind==TB_ART_VIDEO){bindings[k]=bind_article_target(m->value,LINK_VIDEO);continue;}
        if(bindings[k] || (m->kind!=TB_ART_LINK && m->kind!=TB_ART_IMAGE))continue;
        if(m->kind==TB_ART_LINK && (m->value[0]=='#' || m->local_target)){
            const char *name=strchr(m->value,'#')+1;
            int top=!*name || !_stricmp(name,"top");
            const char *raw=strchr(m->value,'#');
            int late=0;
            char decoded[TB_ART_FRAGMENT_MAX+1];
            for(unsigned pass=0;*name && pass<2 && !bindings[k];++pass){
                unsigned fallback=0;
                for(unsigned j=0;j<article.count;++j){
                    unsigned kind=article.mark[j].kind;
                    if(kind==TB_ART_LATE_SECTION){
                        late|=!strcmp(article.mark[j].value,name);
                    }else if((kind==TB_ART_SECTION || kind==TB_ART_NAMED_SECTION) && !strcmp(article.mark[j].value,name)){
                        if(kind==TB_ART_SECTION){bindings[k]=bindings[j];break;}
                        if(!fallback)fallback=bindings[j];
                    }
                }
                if(!bindings[k])bindings[k]=fallback;
                if(bindings[k] || pass || !tb_article_fragment_decode(name,decoded))break;
                name=decoded;
                top|=!_stricmp(name,"top");
            }
            if(!bindings[k] && top){
                if(!top_target && link_count<LINK_LIMIT && store_target(link_count,"#")){
                    jumps[link_count]=0;top_target=++link_count;
                }
                bindings[k]=top_target;
            }
            if(!bindings[k] && late){
                char dest[TB_ADDRESS_LIMIT+1];
                if(tb_web_resolve(url,raw,dest))bindings[k]=bind_article_target(dest,LINK_LATE_SECTION);
            }
        }
        /* An alias without a published target (e.g. beyond the demand cap)
         * keeps the old navigable URL rather than becoming inert text. A
         * literal fragment has no independent URL to fall back to. */
        if(!bindings[k] && m->value[0]!='#'){
            if(!m->nav_link)bindings[k]=bind_article_url(url,m->value);
            else if(nav_count<TB_ART_NAV_LINKS && link_count<LINK_LIMIT)nav_marks[nav_count++]=(unsigned char)k;
        }
    }
    for(unsigned j=0;j<nav_count && link_count<LINK_LIMIT;++j){
        unsigned k=nav_marks[j];bindings[k]=bind_article_url(url,article.mark[k].value);
    }
    for(unsigned j=0;j<image_count;++j){
        unsigned owner=image_owners[j],link=owner?bindings[owner-1]:0;
        if(ng)flow_images[j].link=link;
        if(link)tb_scroll_bind_image(j,link);
    }
    /* Empty projected replacement runs must not produce a hit target or
     * keep the padding/button ink of the alternate text. */
    unsigned visible_runs=article.runs;
    if(omit_until){
        visible_runs=0;
        for(unsigned j=0;j<article.runs;++j)if(mapped[j].begin<mapped[j].end){
            if(visible_runs!=j)mapped[visible_runs]=mapped[j];
            ++visible_runs;
        }
    }
    for(unsigned k=0;k<visible_runs;){
        unsigned next=k+1,link=mapped[k].link;
        while(link && next<visible_runs && mapped[next].link==link && mapped[next-1].end==mapped[next].begin)++next;
        if(link && (mapped[k].pad_left || mapped[next-1].pad_right) && flow_inset_count<TB_ART_MARKS){
            flow_insets[flow_inset_count++]=(TbFlowInset){mapped[k].begin,mapped[next-1].end,mapped[k].pad_left,mapped[next-1].pad_right};
        }
        for(unsigned j=k;j<next;++j){
            if(j!=k)mapped[j].pad_left=0;
            if(j+1!=next)mapped[j].pad_right=0;
            if(link)mapped[j].link=(unsigned short)bindings[link-1];
        }
        k=next;
    }
    if(column_changed || page_wide)tb_scroll_column(edit,&column_rect);
    tb_scroll_grid(grid,article.table_rows,table_tracks);
    for(unsigned j=0;j<flow_count;++j)if(flow_bands[j].lane>=TB_FLOW_LABEL_FIRST && flow_bands[j].lane<=TB_FLOW_LABEL_LAST){
        unsigned at=flow_bands[j].at;
        for(unsigned k=0;k<visible_runs;++k)if(mapped[k].link && mapped[k].begin<=at && mapped[k].end>at){
            flow_bands[j].pad_left=mapped[k].pad_left;flow_bands[j].pad_right=mapped[k].pad_right;break;}}
    tb_scroll_runs(mapped,visible_runs,article.palette,article.colors,article.disclosures);
    return 1;
bad: tb_scroll_image(NULL,0);return 0;
}
static int tag_is(const char *tag, size_t len, const char *name)
{
    return strlen(name)==len && !_strnicmp(tag,name,len);
}
static void collect_link(const char *p,const char *end,const char *base,int image,unsigned offset)
{
    if (link_count==LINK_LIMIT) return;
    while (p<end) {
        const char *attr,*value;
        size_t n;
        char quote,raw[TB_ADDRESS_LIMIT+1];
        while (p<end && isspace((unsigned char)*p)) ++p;
        attr=p;
        while (p<end && !isspace((unsigned char)*p) && *p!='=') ++p;
        n=(size_t)(p-attr);
        while (p<end && isspace((unsigned char)*p)) ++p;
        if (p==end || *p!='=') continue;
        ++p;
        while (p<end && isspace((unsigned char)*p)) ++p;
        quote=p<end && (*p=='\'' || *p=='"')?*p++:0;
        value=p;
        while (p<end && (quote?*p!=quote:!isspace((unsigned char)*p))) ++p;
        if (((image && n==3 && !_strnicmp(attr,"src",3)) || (!image && n==4 && !_strnicmp(attr,"href",4))) && p>value && *value!='#' && p-value<=TB_ADDRESS_LIMIT) {
            memcpy(raw,value,(size_t)(p-value)); raw[p-value]=0;
            char resolved[TB_ADDRESS_LIMIT+1];
            if (tb_web_resolve(base,raw,resolved) && store_target(link_count,resolved)) {
                if (image && !inline_url[0]) { strcpy(inline_url,targets[link_count]); inline_offset=offset; }
                ++link_count;
            }
            return;
        }
        if (quote && p<end) ++p;
    }
}
/* Strip markup in place. Preserve paragraph breaks without constructing a tree. */
static void extract_text(TbWebPage *page,char *body,int local)
{
    char *s=body,*out=s;
    int hidden=0;
    while (*s) {
        if (*s=='<') {
            char quote=0, *tag;
            int empty_block=local && !hidden && tb_js_boundary((unsigned)(s-body),(unsigned)(out-body),0);
            tag=++s;
            size_t len;
            if (!strncmp(tag,"!--",3)) { char *end=strstr(tag+3,"-->"); if (!end) break; s=end+3; continue; }
            len=strcspn(tag," \t\r\n>");
            while (*s) {
                char c=*s++;
                if (quote) { if (c==quote) quote=0; }
                else if (c=='\'' || c=='\"') quote=c;
                else if (c=='>') break;
            }
            /* Keep a separator outside an empty block's writable range. The
             * closing tag has already been consumed by the in-place scanner. */
            if (empty_block) *out++='\n';
            /* No policy interpreter or base/template model in this reader.
             * Prefer an explicit user-opened link to an incorrect passive GET. */
            if (tag_is(tag,len,"base") || tag_is(tag,len,"template") || tag_is(tag,len,"noscript") || tag_is(tag,len,"iframe")) passive_ok=0;
            else if (tag_is(tag,len,"meta")) {
                for (const char *k=tag+len;s-k>=10;++k) if (!_strnicmp(k,"http-equiv",10)) { passive_ok=0; break; }
            }
            /* HTML may omit </head> before body content. */
            if (hidden==3 && (tag_is(tag,len,"body") || tag_is(tag,len,"h1") || tag_is(tag,len,"p") || tag_is(tag,len,"div"))) hidden=0;
            if (hidden) {
                if ((hidden==1 && tag_is(tag,len,"/script")) || (hidden==2 && tag_is(tag,len,"/style")) ||
                    (hidden==3 && tag_is(tag,len,"/head"))) hidden=0;
            } else if (tag_is(tag,len,"a") && s>tag+len && s[-1]=='>') collect_link(tag+len,s-1,page->url,0,0);
            else if (tag_is(tag,len,"img") && s>tag+len && s[-1]=='>') collect_link(tag+len,s-1,page->url,1,(unsigned)(out-body));
            else if (tag_is(tag,len,"script")) hidden=1;
            else if (tag_is(tag,len,"style")) hidden=2;
            else if (tag_is(tag,len,"head")) hidden=3;
            else if (tag_is(tag,len,"p") || tag_is(tag,len,"br") || tag_is(tag,len,"br/") ||
                     tag_is(tag,len,"li") || tag_is(tag,len,"div") || (len==3 && tag[0]=='/' && tolower((unsigned char)tag[1])=='h')) {
                if (out>body && out[-1]!='\n') *out++='\n';
            }
            if (local && !hidden) tb_js_boundary((unsigned)(s-body),(unsigned)(out-body),1);
            if (local && (hidden==1 || (hidden==3 && tag_is(tag,len,"script")))) {
                while (*s && _strnicmp(s,"</script>",9)) ++s;
            }
        } else if (hidden) ++s;
        else if (isspace((unsigned char)*s)) {
            ++s;
            if (out>body && out[-1]!=' ' && out[-1]!='\n') *out++=' ';
        } else if (*s=='&') {
            unsigned char bytes[TB_ENTITY_UTF8_MAX];unsigned size;
            size_t n=tb_html_entity(s,(size_t)-1,bytes,&size);
            /* Rare two-codepoint references can expand. Never overwrite
             * unread input while stripping the original page in place. */
            if(n && size<=n+(size_t)(s-out)){memcpy(out,bytes,size);out+=size;s+=n;}
            else *out++=*s++;
        } else *out++=*s++;
    }
    *out=0;
}
/* Network-source normalization only. The HTTP response cap bounds this
 * temporary allocation; no converted source survives article parsing. */
static char *legacy_source(const char *body,unsigned length,unsigned cp)
{
    WCHAR block[2048];unsigned used=0,pos=0;
    if((cp!=936 && cp!=1252) || !length || length>TB_IMAGE_CAP)return NULL;
    unsigned cap=3u*length;
    char *out=(char *)HeapAlloc(GetProcessHeap(),0,cap+1u);
    if(!out)return NULL;
    while(pos<length){
        unsigned n=length-pos;
        if(n>2048){n=2048;
            /* A GBK trail may itself look like a lead byte. Walk forwards
             * from a known boundary, never infer it from the last byte. */
            if(cp==936){unsigned at=0;while(at<2047){unsigned c=(unsigned char)body[pos+at];at+=c>=0x81 && c<=0xfe?2:1;}n=at;}}
        int w=MultiByteToWideChar(cp,0,body+pos,(int)n,block,2048);
        int b=w?WideCharToMultiByte(CP_UTF8,0,block,w,out+used,(int)(cap-used),NULL,NULL):0;
        if(!b || stop(NULL)){HeapFree(GetProcessHeap(),0,out);return NULL;}
        pos+=n;used+=(unsigned)b;
    }
    out[used]=0;return out;
}
/* Private in-process history, not an HTTP cache. The two slots contain the
 * prepared article before it is mapped to EDIT coordinates. Mark pointers
 * are valid only after copying back into the same static article.refs arena.
 * No socket, script, HWND or pointers to downloaded bytes are retained. */
typedef struct {unsigned id,source,stamp; RECT base; int unicode,details; unsigned char *bytes;} ReadingCopy;
static ReadingCopy history[2];
static unsigned replace_copy;

/* Only pages with a published disclosure retain input. Keep at most two
 * in-process sources, capped independently of the transport/body arenas. */
#define DISCLOSURE_INPUT_LIMIT (256u*1024u)
typedef struct {
    unsigned id,html_bytes,url_bytes,policy_bytes,sheets;
    int block_css;
    char url[TB_ADDRESS_LIMIT+1], policy[TB_WEB_CSP_CAP];
    struct {unsigned name,offset,length;unsigned char present,anonymous;} sheet[TB_CSS_FETCHES];
    char bytes[]; /* terminated normalized HTML, normalized CSS URLs, compact CSS */
} DisclosureSource;
static DisclosureSource *detail_history[2],*detail_job;
static unsigned uncached_details_document;
static unsigned detail_action,detail_focus;
static int detail_relative_row;
static HWND detail_focus_owner;
static uint32_t detail_next,detail_touched;
static DisclosureSource *find_details(unsigned id)
{
    for(unsigned i=0;i<2;++i)if(detail_history[i] && detail_history[i]->id==id)return detail_history[i];
    return NULL;
}
static void forget_details(unsigned id)
{
    for(unsigned i=0;i<2;++i)if(detail_history[i] && detail_history[i]->id==id){
        HeapFree(GetProcessHeap(),0,detail_history[i]); detail_history[i]=NULL;
    }
}
static int keep_details(const TbWebPage *p,const char *source,unsigned bytes)
{
    if(!article.disclosures)return 1;
    unsigned i=0;while(i<article.count && article.mark[i].kind!=TB_ART_DISCLOSURE)++i;
    if(i==article.count)return 1; /* no controls, no retained raw source */
    unsigned total=bytes+css_url_used+css_used;
    if(total>DISCLOSURE_INPUT_LIMIT || p->no_history || stop(NULL))return 0;
    DisclosureSource *d=HeapAlloc(GetProcessHeap(),0,sizeof(*d)+total);
    if(!d)return 0;
    d->id=worker_document;d->html_bytes=bytes;d->url_bytes=css_url_used;
    d->policy_bytes=p->css_policy_length;d->sheets=css_count;d->block_css=p->block_linked_css;
    strcpy(d->url,p->url);memcpy(d->policy,p->css_policy,d->policy_bytes);
    for(i=0;i<css_count;++i){TbCssSource s=css_files[i].source;
        d->sheet[i].name=css_files[i].offset;d->sheet[i].present=s.text!=NULL;
        d->sheet[i].anonymous=css_files[i].anonymous;
        d->sheet[i].offset=s.text?(unsigned)(s.text-css_pool):0;d->sheet[i].length=(unsigned)s.length;
    }
    memcpy(d->bytes,source,bytes);memcpy(d->bytes+bytes,css_urls,css_url_used);
    memcpy(d->bytes+bytes+css_url_used,css_pool,css_used);
    unsigned slot=replace_copy;
    for(i=0;i<2;++i)if(!detail_history[i] || detail_history[i]->id==history[replace_copy].id){slot=i;break;}
    if(detail_history[slot])HeapFree(GetProcessHeap(),0,detail_history[slot]);
    detail_history[slot]=d;
    return 1;
}
static TbCssSource replay_detail_sheet(void *ctx,const char *parent,const char *ref,int anonymous,int more_external)
{
    const DisclosureSource *d=ctx;
    char url[TB_ADDRESS_LIMIT+1];(void)more_external;
    int local;
    if(tb_web_css_url(&response_page,parent,ref,url,&local)){
        const char *names=d->bytes+d->html_bytes;
        anonymous=!local && anonymous;
        for(unsigned i=0;i<d->sheets;++i)if(d->sheet[i].present && d->sheet[i].anonymous==anonymous &&
           !strcmp(names+d->sheet[i].name,url))
            return (TbCssSource){names+d->url_bytes+d->sheet[i].offset,d->sheet[i].length,local?names+d->sheet[i].name:NULL};
    }
    return (TbCssSource){0};
}

static size_t history_transfer(unsigned char *data,int restore)
{
    size_t offset=0;
#define TRANSFER(ptr,n) do {size_t size_=(n); if(data){if(restore)memcpy((ptr),data+offset,size_); else memcpy(data+offset,(ptr),size_);} offset+=size_;}while(0)
#define FIELD(v) TRANSFER(&(v),sizeof(v))
#define ROWS(v,n) TRANSFER(v,sizeof((v)[0])*(n))
    FIELD(article); FIELD(page_wide); FIELD(column_rect); FIELD(column_changed);
    ROWS(article_box,article.boxes+1); ROWS(article_lane,article.bands); ROWS(article_inner,article.bands);
    ROWS(article_gap,article.bands); ROWS(article_center,article.bands); ROWS(article_axis_band,article.pairs); ROWS(article_axis_end,article.pairs);
    if(article.table_rows){
        ROWS(table_columns,article.table_rows);ROWS(table_tab_begin,article.table_rows+1);
        ROWS(table_tabs,table_tab_begin[article.table_rows]);
        if(article.long_table.group)FIELD(long_stops);
        FIELD(table_track_count);
        if(table_track_count){
            ROWS(table_tracks,table_track_count);ROWS(table_edges,article.table_rows);
        }
    }
    ROWS(picture_slot,article.count);
    int count=0;
    for(unsigned i=0;i<article.count;++i)if(picture_slot[i]>=count)count=picture_slot[i]+1;
    unsigned filled[TB_ART_PICS]={0};
    for(int i=0;i<count;++i){
        TbImageView *t=article_views+i;
        FIELD(t->w);FIELD(t->h);FIELD(article_view_pool[i]);
        unsigned pool=article_view_pool[i],n=t->w*t->h;
        uint32_t *pixels=article_pics[pool].pixels+filled[pool];
        ROWS(pixels,n);filled[pool]+=n;
        if(restore)t->pixels=pixels;
    }
#undef ROWS
#undef FIELD
#undef TRANSFER
    return offset;
}

static void save_history_copy(void)
{
    ReadingCopy *slot=history+replace_copy;
    for(unsigned i=0;i<2;++i)if(history[i].bytes && history[i].id==worker_document){slot=history+i;break;}
    if(slot->bytes){
        if(slot->id!=worker_document)forget_details(slot->id);
        HeapFree(GetProcessHeap(),0,slot->bytes);
    }
    slot->bytes=HeapAlloc(GetProcessHeap(),0,history_transfer(NULL,0));
    if(!slot->bytes)return;
    history_transfer(slot->bytes,0);
    slot->id=worker_document;slot->source=article_source;slot->stamp=article_stamp;
    slot->details=find_details(worker_document)!=NULL;slot->base=reader_base;slot->unicode=reader_unicode;replace_copy=(unsigned)(slot-history)^1u;
}

typedef struct {const char *url;TbUrl doc;int known;} DocumentAliases;
static int same_document(void *ctx,const char *ref)
{
    DocumentAliases *current=ctx;
    if(!current->known)current->known=tb_web_document_address(current->url,&current->doc)?1:-1;
    return current->known>0 && tb_web_document_alias(&current->doc,ref);
}
#ifdef TB_NETWORK_VIDEO
/* Resolve and authorize against this response before saving the article.
 * A Back snapshot keeps the exact target even after another policy is loaded. */
static void prepare_article_videos(const TbWebPage *page)
{
    if(!article.passive)return;
    for(unsigned i=0;i<article.count;++i){
        TbArticleMark *mark=article.mark+i;
        if(mark->kind!=TB_ART_VIDEO_CANDIDATE)continue;
        TbArticleMark *option=mark;
        do {
            if(option->value[0]=='#' || !tb_web_resolve(page->url,option->value,live_page.url) ||
               !tb_web_allows_article_video(page,live_page.url))continue;
            size_t bytes=strlen(live_page.url)+1;
            char *target=option->value;
            if(bytes>strlen(target)+1){
                if(bytes>sizeof(article.refs)-article.ref_used)continue;
                target=article.refs+article.ref_used;
                article.ref_used+=(unsigned)bytes;
            }
            memcpy(target,live_page.url,bytes);
            mark->value=target;
            mark->kind=TB_ART_VIDEO;
            break;
        } while(++option<article.mark+article.count && option->kind==TB_ART_VIDEO_ALTERNATE);
    }
}
#endif

static void authorize_reader_searches(const TbWebPage *page)
{
    if(!article.passive || !tb_web_allows_search_form(page))return;
    for(unsigned i=0;i<article.count;++i)
        if(article.mark[i].kind==TB_ART_SEARCH)article.mark[i].kind=TB_ART_SEARCH_READY;
}

static unsigned reading_stamp(const char *source,unsigned length)
{
    unsigned hash=2166136261u;
    for(unsigned i=0;i<length;++i)hash=(hash^(unsigned char)source[i])*16777619u;
    return hash?hash:1;
}

static int parse_network_article(TbWebPage *page,const char *source,unsigned profile,TbCssLoad load,
                                 int disclosures,uint32_t changed,uint32_t touched)
{
    DocumentAliases ctx;ctx.url=page->url;ctx.known=0;
    const char *hash=strchr(page->url,'#');
    const int windows=!profile && !page->no_history && page->charset==CP_UTF8;
    unsigned stamp=0,at=0;
    if(windows && worker_range){
        stamp=reading_stamp(source,page->length);
        if(stamp==worker_stamp)at=worker_range;
    }
    TbArticleNavigation nav={.arrival=hash?hash+1:NULL,.same_doc=same_document,.ctx=&ctx,
                             .range_at=at,.reading_windows=windows};
    int read=tb_article_navigate(profile,source,&article,load,page,TB_UI_WIDTH,disclosures,changed,touched,&nav);
    if(at && !read){
        nav.range_at=0;
        read=tb_article_navigate(profile,source,&article,load,page,TB_UI_WIDTH,disclosures,changed,touched,&nav);
    }
    if(read && article.next_range && (page->no_history || article.disclosures)){
        nav.range_at=0;
        nav.reading_windows=0;
        read=tb_article_navigate(profile,source,&article,load,page,TB_UI_WIDTH,disclosures,changed,touched,&nav);
    }
    article_stamp=read && article.next_range?(stamp?stamp:reading_stamp(source,page->length)):0;
    return read;
}

static DWORD WINAPI run_disclosure(void *unused)
{
    DisclosureSource *d=detail_job;TbWebPage *p=&response_page;(void)unused;
    if(stop(NULL))return 1;
    source_document=article_source=article_stamp=0;
    strcpy(p->url,d->url);p->css_policy_length=d->policy_bytes;
    memcpy(p->css_policy,d->policy,d->policy_bytes);
    p->block_linked_css=d->block_css;p->script_policy=d->policy_bytes!=0 || d->block_css;p->no_history=0;
    DocumentAliases ctx;ctx.url=d->url;ctx.known=0;
    const TbArticleNavigation nav={.same_doc=same_document,.ctx=&ctx};
    if(tb_article_navigate(0,d->bytes,&article,d->block_css?NULL:replay_detail_sheet,d,TB_UI_WIDTH,1,detail_next,detail_touched,&nav)){
#ifdef TB_NETWORK_VIDEO
        prepare_article_videos(p);
#endif
        authorize_reader_searches(p);
        prepare_article_images(p);
        return stop(NULL)?1:6;
    }
    for(unsigned i=0;i<2;++i)if(history[i].bytes && history[i].id==worker_document){
        history_transfer(history[i].bytes,1);return 8;
    }
    strcpy(p->error,"Could not update details");return 1;
}
static DWORD WINAPI download(void *unused)
{
    TbWebPage *p=&response_page;
    unsigned i,n=0;
    int chars,bytes,local=0;
    (void)unused;
    late_picture.attempts=late_picture.used=0;late_picture.spent=0;
    memset(late_picture.waiting,0,sizeof(late_picture.waiting));
    for (i=0;i<LINK_LIMIT;++i) jumps[i]=-1;
    link_count=target_used=0; passive_ok=1; inline_url[0]=0; gap_byte=gap_wide=0;
    article_source=article_stamp=0;
    for(unsigned k=0;k<2;++k){ReadingCopy *slot=history+k;
        if(slot->bytes && slot->id==worker_document && (!slot->details || find_details(worker_document)) &&
           slot->unicode==reader_unicode && EqualRect(&slot->base,&reader_base)){
            history_transfer(slot->bytes,1);article_source=slot->source;article_stamp=slot->stamp;replace_copy=k^1;return 8;
        }
    }
    forget_details(worker_document);
    if(!worker_reuse){
        source_document=0;
        char source[TB_ADDRESS_LIMIT+1], endpoint[TB_ADDRESS_LIMIT+1];
        size_t end=strcspn(p->url,"?#");
        int route=worker_search?TB_SEARCH_DIRECT:tb_web_local_search_route(p->url);
        if (route==TB_SEARCH_HOME) strcpy(p->url,"https://www.baidu.com/baidu.html");
        else if (route==TB_SEARCH_DEFAULT && !(end>=4 && !_strnicmp(p->url+end-4,".tbp",4)) && converter_endpoint(endpoint)) {
            strcpy(source,p->url);
            strcpy(p->url,endpoint);
            publish_phase(TB_LOAD_LAYOUT);
            if (tb_web_convert(p,source,NULL,stop) && tb_package_load(p,stop,NULL,asset_progress)) {
                strcpy(live_endpoint,endpoint);
                strcpy(p->url,source);
                return 2;
            }
            if (stop(NULL)) return 1;
            strcpy(p->url,source);
            publish_phase(TB_LOAD_FETCH);
        }
#ifdef TB_AUTO_DEBUG
        if(tb_debug_enabled()){nav_trace_start=GetTickCount();nav_trace_bucket=0;}
#endif
        NAV_TRACE("fetch",0,0);
        if (!tb_web_fetch(p,stop,NULL,progress,worker_search)) {
            if(!stop(NULL))RESOURCE_TRACE("DOC",p->url,p->error,p->length);
            return 1;
        }
        NAV_TRACE("received",p->length,p->length);
    }else{
#ifdef TB_AUTO_DEBUG
        if(tb_debug_enabled()){nav_trace_start=GetTickCount();nav_trace_bucket=0;}
#endif
        NAV_TRACE("reuse",p->length,p->length);
    }
    publish_phase(TB_LOAD_LAYOUT);
    p->refresh_seconds=0; /* Direct package URLs use manual refresh. */
    if (p->package) return tb_package_load(p,stop,NULL,asset_progress) ? 2 : 1;
    if (p->image) {
        display[0]=0;
        if (decode_image(p)) return 5;
        strcpy(p->error,"Unsupported, oversized or incomplete image"); return 1;
    }
    char *body=tb_web_text(p);
    if (p->html && !worker_reuse) {
        if(p->charset==CP_UTF8){
            int home_path=tb_web_home_path(p->url);
            if(home_path && prepare_home(p,body,home_path==2))return 7;
        }
        local=!p->large_text && !p->script_policy && p->charset==CP_UTF8 && tb_js_prepare(body);
    }
    if (p->markdown || (p->html && !local)) {
        char *converted=NULL;const char *source=body;int read=0;
        if(p->charset!=CP_UTF8 && !tb_article_ascii(body,p->length))source=converted=legacy_source(body,p->length,p->charset);
        if(source && p->markdown){tb_markdown_read(source,&article);read=1;}
        else if(source && worker_reuse){
            read=parse_network_article(p,source,0,p->block_linked_css?NULL:reuse_sheet,0,0,0);
            if(read)article_source=source_document;
        }else if(source){
            unsigned profile=tb_web_profile(p->url);
            css_count=css_url_used=css_used=css_received=0;
            TbCssLoad load=p->block_linked_css?NULL:load_sheet;
            unsigned bytes=0;
            if(!profile && !p->no_history && !p->large_text && p->length<128u*1024u){
                size_t n=strlen(source)+1;
                if(n<=128u*1024u)bytes=(unsigned)n;
            }
            if(bytes){
                read=parse_network_article(p,source,0,load,1,0,0);
                if(read && !keep_details(p,source,bytes))
                    read=parse_network_article(p,source,0,load,0,0,0);
            }else read=(profile && parse_network_article(p,source,profile,NULL,0,0,0)) ||
                parse_network_article(p,source,0,load,0,0,0);
            tb_web_resource_end();
            if(read && !profile && !p->no_history && !article.disclosures)
                article_source=source_document=worker_document;
        }
        if(converted)HeapFree(GetProcessHeap(),0,converted);
        NAV_TRACE(read?"parsed":"parse-fallback",read?article.len:0,p->length);
        if(read){
#ifdef TB_NETWORK_VIDEO
            if(p->html)prepare_article_videos(p);
#endif
            if(p->html)authorize_reader_searches(p);
            prepare_article_images(p);
            if(p->no_history)article_stamp=0;
            NAV_TRACE("prepared",article.len,p->length);
            return 6;
        }
    }
    source_document=article_source=0;
    if(p->html)extract_text(p,body,local);
    /* Native Win9x multiline EDIT has a small text limit. Size the preview
     * before converting to the active ANSI code page and expanding CRLF. */
    unsigned prefix=0;
    for (i=0;body[i] && n<VIEW_LIMIT/2-2;++i) {
        if (inline_url[0] && i==inline_offset) prefix=n;
        if (body[i]=='\n' && (!n || display[n-1]!='\r')) display[n++]='\r';
        display[n++]=body[i];
    }
    if (inline_url[0] && i==inline_offset) prefix=n;
    if (!n && !inline_url[0]) { strcpy(display,p->html?"No readable content in the returned HTML. Script-only navigation is not followed.":"(Empty page)"); return 0; }
    gap_wide=prefix?(unsigned)MultiByteToWideChar(p->charset,0,display,(int)prefix,NULL,0):0;
    chars=MultiByteToWideChar(p->charset,0,display,(int)n,wide,VIEW_LIMIT);
    bytes=chars?WideCharToMultiByte(CP_ACP,0,wide,chars,display,VIEW_LIMIT,NULL,NULL):0;
    if (n && !bytes) { strcpy(p->error,"Text encoding could not be converted"); return 1; }
    display[bytes]=0;
    if (local && !body[i] && bytes<24000 && tb_js_map(body,i,p->charset,(unsigned)bytes)) return 4;
    if (body[i] && bytes<VIEW_LIMIT-30) strcat(display,"\r\n[End of reading preview]");
    if (!local && passive_ok && !p->script_policy && inline_url[0] && inline_offset<=i && !stop(NULL)) {
        /* Map the break to both EDIT index conventions before publishing it. */
        gap_byte=gap_wide?(unsigned)WideCharToMultiByte(CP_ACP,0,wide,(int)gap_wide,NULL,0,NULL,NULL):0;
        strcpy(live_page.url,inline_url);
        if (tb_web_image_fetch(&live_page,p->url,stop) && decode_image(&live_page)) return 5;
    }
    if (!n) strcpy(display,"(Image unavailable)");
    return 0;
}
static void quiet_progress(unsigned done,unsigned total,int hit)
{
    (void)done; (void)total; (void)hit;
}

static DWORD WINAPI update_live(void *unused)
{
    int result;
    (void)unused;
    strcpy(live_page.url,live_endpoint);
    result=tb_web_convert(&live_page,live_source,live_version,stop);
    if (result==3) return 3;
    if (result!=1 || live_page.length<14 || live_page.body[10] || live_page.body[11]) return 1;
    return tb_package_load(&live_page,stop,NULL,quiet_progress) ? 2 : 1;
}

void tb_web_menu(int open)
{
    menu_open=open;
    tb_scroll_menu(open || seek_fragment);
    if (viewer) ShowWindow(viewer,(open || loading)?SW_HIDE:SW_SHOWNA);
    if (links) ShowWindow(links,(open || seek_fragment)?SW_HIDE:SW_SHOWNA);
    if (home_panel) ShowWindow(home_panel,open?SW_HIDE:SW_SHOWNA);
}
int tb_web_scroll(void) { return viewer?(int)SendMessageA(viewer,EM_GETFIRSTVISIBLELINE,0,0):0; }
void tb_web_leave(void)
{
    if(uncached_details_document && !worker){
        forget_details(uncached_details_document);uncached_details_document=0;
    }
    /* Store the completed page once, not a fresh heap snapshot per image.
     * The worker can only be writing an unpublished surface at this point. */
    if(late_picture.dirty && !response_page.no_history && viewer)save_history_copy();
    late_picture.armed=late_picture.ready=late_picture.dirty=0;
    if(home_panel){DestroyWindow(home_panel);home_panel=NULL;}
    tb_js_close();
    live_seconds=0; live_changed=0; live_stale=0; retry_seconds=0;
    if (owner && !worker) KillTimer(owner,TB_WEB_TIMER);
    loading=seek_fragment=initial_fragment=range_reset=0; packaged=0; tb_folio_select(NULL);
    pending[0]=0; pending_reuse=0; pending_range=pending_stamp=0; last_received=0;
    if (worker) InterlockedExchange(&cancelled,1);
    if (ws_ack) SetEvent(ws_ack);
    tb_scroll_detach();
    if (viewer) { DestroyWindow(viewer); viewer=NULL; }
    if (links) { DestroyWindow(links); links=NULL; }
}
/* One bounded mailbox with an acknowledgement. Worker never enters JS or
 * touches EDIT; navigation signals cancellation even if the mailbox is full. */
static DWORD ws_generation;
static TbUrl ws_target;
static char ws_origin[TB_ADDRESS_LIMIT+1];
static TbWsBatch ws_batch;
static volatile LONG ws_type;
static int ws_emit(int type,const TbWsBatch *batch)
{
    if (stop(NULL)) return 0;
    if (batch) {
        ws_batch.count=batch->count;
        memcpy(ws_batch.end,batch->end,batch->count*sizeof(*batch->end));
        memcpy(ws_batch.text,batch->text,batch->end[batch->count-1]);
    }
    InterlockedExchange(&ws_type,type);
    if (!PostMessageA(owner,TB_WS_NOTIFY,ws_generation,0)) return 0;
    return WaitForSingleObject(ws_ack,INFINITE)==WAIT_OBJECT_0 && !stop(NULL);
}
static DWORD WINAPI ws_run(void *unused)
{
    (void)unused;
    int clean=tb_ws_receive(&ws_target,ws_origin,stop,ws_emit);
    if (!stop(NULL)) ws_emit(clean?TB_WS_CLOSE:TB_WS_ABORT,NULL);
    PostMessageA(owner,TB_WS_NOTIFY,ws_generation,1);
    return 0;
}
void tb_web_ws_notify(HWND window,WPARAM generation,LPARAM finished)
{
    if (!ws_ack || generation!=ws_generation) return;
    if (finished) { SetTimer(window,TB_WEB_TIMER,50,NULL); return; }
    LONG type=InterlockedExchange(&ws_type,0);
    if (type && !stop(NULL)) {
        int delivered=tb_js_ws_event(type,&ws_batch);
        if (!delivered) InterlockedExchange(&cancelled,1);
        else if (delivered==2) {
            /* A message may enqueue a timeout while the idle WS has no
             * WM_TIMER. Recompute only on timer changes, not every packet. */
            DWORD delay=tb_js_delay(viewer);
            if (delay) SetTimer(window,TB_WEB_TIMER,delay,NULL);
            else KillTimer(window,TB_WEB_TIMER);
        }
    }
    if (type) SetEvent(ws_ack);
}
static void toggle_details(unsigned slot)
{
    if(worker || loading || !viewer || !slot || slot>TB_ART_DISCLOSURES)return;
    DisclosureSource *d=find_details(worker_document);
    if(!d || worker_document!=pending_document || !SetTimer(owner,TB_WEB_TIMER,25,NULL))return;
    if(!tb_article_toggle(&article,slot,&detail_next,&detail_touched))return;
    detail_job=d;
    DWORD thread;
    worker=CreateThread(NULL,0,run_disclosure,NULL,CREATE_SUSPENDED,&thread);
    if(!worker){detail_job=NULL;KillTimer(owner,TB_WEB_TIMER);return;}
    requested_line=tb_web_scroll();
    detail_action=TB_WEB_DISCLOSURE_ACTION+slot;
    detail_focus=tb_scroll_disclosure_focus();
    int row=tb_scroll_disclosure_row(detail_action);
    detail_relative_row=row>=0?row-requested_line:0;
    loading=1;
    publish_phase(TB_LOAD_LAYOUT);loading_since=GetTickCount();
    ShowWindow(viewer,SW_HIDE);detail_focus_owner=GetFocus();tb_scroll_detach();
    if(links){DestroyWindow(links);links=NULL;}
    SetWindowPos(viewer,NULL,TB_UI_READING_X,TB_UI_BODY_Y+20,TB_UI_READING_W,
                 TB_UI_STATUS_Y-TB_UI_BODY_Y-60,SWP_NOZORDER|SWP_NOACTIVATE);
    ResumeThread(worker);
}
int tb_web_selected(HWND control,unsigned pressed,char *url)
{
    if(viewer && control==viewer && pressed>TB_WEB_DISCLOSURE_ACTION){
        toggle_details(pressed-TB_WEB_DISCLOSURE_ACTION);return 0;
    }
    int item;
    if(home_panel){
        int hit=tb_home_target(control,url);
        if(hit==TB_HOME_SUBMIT)return TB_WEB_SEARCH;
        return hit==TB_HOME_LINK?TB_WEB_FOLLOW:0;
    }
    if(control && control==viewer && pressed)item=(int)pressed;
    else if(links && control==links)item=(int)SendMessageA(links,CB_GETCURSEL,0,0);
    else return 0;
    if (item<=0 || (unsigned)item>link_count) return 0;
    if (jumps[item-1]>=0 && viewer) {
        if(!tb_flow_ready_at(jumps[item-1]))tb_web_finish_layout();
        int line=(int)SendMessageA(viewer,EM_LINEFROMCHAR,(WPARAM)jumps[item-1],0);
        if(tb_flow_count())line=tb_flow_y(line);
        tb_scroll_step(line-tb_web_scroll());SendMessageA(links,CB_SETCURSEL,0,0);return TB_WEB_SECTION;
    }
    if(jumps[item-1]==LINK_VIDEO && (control!=viewer || !pressed))return 0;
    if(jumps[item-1]==LINK_SEARCH){
        if(control!=viewer || !pressed)return 0;
        for(unsigned i=0;i<reader_search_count;++i)if(reader_search[i].binding==(unsigned)item){
            char query[TB_ADDRESS_LIMIT+1],action[TB_ADDRESS_LIMIT+1],name[40],initial[TB_SEARCH_INITIAL];
            strcpy(action,targets[item-1]);
            strcpy(name,reader_search[i].name);
            strcpy(initial,reader_search[i].initial);
            TbSearchFields fields=reader_search[i].fields;
            if(!tb_reader_query(owner,initial,query) || viewer!=control)return 0;
            if(tb_search_query(action,name,query,&fields,url))return TB_WEB_SEARCH;
            MessageBoxA(owner,"Search URL is too long.","TimeBridge",MB_OK);
            return 0;
        }
        return 0;
    }
    strcpy(url,targets[item-1]);
    if(jumps[item-1]==LINK_VIDEO)return TB_WEB_PLAY_VIDEO;
    if(jumps[item-1]==LINK_LATE_SECTION)return TB_WEB_LATE_SECTION;
    return TB_WEB_FOLLOW;
}
/* Recover the native layout if the measuring control or row arena fails. */
static int native_article_fallback(void)
{
#ifdef TB_AUTO_DEBUG
    TB_DEBUG_LOG("native-fallback","bands=%u images=%u tables=%u overflow=%d",flow_count,flow_image_count,article.table_rows,article.band_overflow);
#endif
    tb_flow_clear();
    if(!flow_image_count && !article.table_rows)return 1; /* The native EDIT already owns the text. */
    if(!publish_article(viewer,response_page.url,1)){
        strcpy(response_page.error,"Article text conversion failed");
        SetWindowTextA(viewer,response_page.error);
        return 0;
    }
    reader_breaks(viewer);
    SetWindowTextA(viewer,display);
    tb_scroll_place_image();
    return 1;
}

static int late_picture_stop(void *ctx)
{
    DWORD elapsed=GetTickCount()-late_picture.started;
    return stop(ctx) || elapsed>=LATE_PICTURE_MS || elapsed+late_picture.spent>=LATE_PICTURE_TOTAL_MS;
}

static DWORD WINAPI run_late_picture(void *unused)
{
    (void)unused;
    const TbArticleMark *m=article.mark+late_picture.mark;
    live_page.error[0]=0;live_page.length=0;
    int ok=tb_web_resolve(response_page.url,m->value,live_page.url) &&
        tb_web_article_image_small(&live_page,&response_page,late_picture_stop);
    if(ok){
        thumbnail_kind=0;
        ok=tb_image_decode_fit(live_page.image,tb_web_image_bytes(),live_page.length,
            late_picture.matte,&thumbnail,late_picture.fit,late_picture_stop,NULL);
        if(ok && (thumbnail.w>LATE_PICTURE_EDGE || thumbnail.h>LATE_PICTURE_EDGE))ok=0;
        const char *result="decode or size rejected";
        if(ok){
            unsigned offset,n=thumbnail.w*thumbnail.h;
            unsigned pool=picture_tail(late_picture.used,n,&offset);
            ok=pool<TB_ART_PICS;
            result=ok?"decoded":"surface tail exhausted";
            if(ok){
                uint32_t *pixels=article_pics[pool].pixels+offset;
                memcpy(pixels,thumbnail.pixels,n*sizeof(*pixels));
                late_picture.view=(TbImageView){thumbnail.w,thumbnail.h,pixels};
                late_picture.pool=pool;
            }
        }
        RESOURCE_TRACE("LATE",m->value,result,live_page.length);
        (void)result;
    }else RESOURCE_TRACE("LATE",m->value,live_page.error[0]?live_page.error:"invalid URL or policy denied",live_page.length);
    tb_web_resource_end();
    return ok && !late_picture_stop(NULL)?0:1;
}

void tb_web_picture_scrolled(int top)
{
    if(top>0 && late_picture.armed && !late_picture.job && !loading && !stop(NULL))
        SetTimer(owner,TB_WEB_TIMER,100,NULL);
}

static int late_picture_idle(void)
{
    if(!late_picture.armed || !viewer || loading || menu_open || !IsWindowVisible(viewer) || GetCapture())return 0;
    DWORD a,b;SendMessageA(viewer,EM_GETSEL,(WPARAM)&a,(LPARAM)&b);
    return a==b;
}

static int start_late_picture(void)
{
    if(!late_picture_idle() || late_picture.ready)return 0;
    int count=tb_flow_count(),top=tb_web_scroll();
    unsigned tail;
    if(count>LATE_PICTURE_ROWS || late_picture.spent>=LATE_PICTURE_TOTAL_MS ||
       late_picture.attempts>=TB_ART_PICS || late_picture.used>=TB_ART_IMAGE_VIEWS ||
       picture_tail(late_picture.used,1,&tail)==TB_ART_PICS){late_picture.armed=0;return 0;}
    if(top<=0 || top>=tb_flow_height())return 0;
    RECT r;SendMessageA(viewer,EM_GETRECT,0,(LPARAM)&r);
    int start=tb_flow_offset(top),end=start+r.bottom-r.top;
    int w=page_wide?TB_UI_PAGE_W:reader_base.right-reader_base.left;
    for(unsigned i=0;i<article.count;++i)if(late_picture.waiting[i]){
        int row=tb_flow_line((int)mark_index[i]),y=tb_flow_y(row);
        int py=tb_flow_offset(y);
        if(py>=end || py+tb_flow_row_height(row)<=start)continue;
        late_picture.waiting[i]=0;
        for(unsigned j=i+1;j<article.count;++j)if(late_picture.waiting[j] &&
            !strcmp(article.mark[i].value,article.mark[j].value))late_picture.waiting[j]=0;
        if(!article_image_fit(article.mark+i,w,&late_picture.fit,&late_picture.matte) ||
           late_picture.fit.width>LATE_PICTURE_EDGE || late_picture.fit.height>LATE_PICTURE_EDGE)continue;
        if(late_picture.fit.limit>LATE_PICTURE_EDGE)late_picture.fit.limit=LATE_PICTURE_EDGE;
        late_picture.mark=i;late_picture.started=GetTickCount();
        DWORD id;
        worker=CreateThread(NULL,0,run_late_picture,NULL,0,&id);
        if(!worker)return 0;
        late_picture.job=1;++late_picture.attempts;
        SetTimer(owner,TB_WEB_TIMER,100,NULL);
        return 1;
    }
    return 0;
}

static void rebuild_picture_flow(void)
{
    reader_breaks(viewer);
    SetWindowTextA(viewer,display);
    if(!tb_flow_begin(viewer,response_page.url,flow_bands,flow_count,flow_images,flow_image_count,
                      flow_insets,flow_inset_count,flow_tabs,flow_tab_count,flow_margins,flow_margin_count,flow_pad_paint,flow_axes,flow_axis_count,
                      flow_surfaces,flow_surface_count,flow_floats,flow_float_count,
                      display,wide,IsWindowUnicode(viewer)) || tb_flow_continue(0,0)<0)tb_flow_clear();
}

static int picture_rebased_offset(int offset,int at,int next,int removed)
{
    if(offset<at)return offset;
    return offset>=at+removed?offset-removed:next;
}

static void commit_late_picture(void)
{
    if(!late_picture.ready || !late_picture_idle())return;
    late_picture.ready=0;
    int visual=tb_web_scroll();
    if(!tb_flow_count() || visual>=tb_flow_height())return;
    int row=tb_flow_pick(visual,0),anchor=row>=0?tb_flow_start(row):0;
    int relative=row>=0?tb_flow_y(row)-visual:0;
    int unicode=IsWindowUnicode(viewer);
    int old_units=unicode?GetWindowTextLengthW(viewer):GetWindowTextLengthA(viewer);
    DWORD caret=0;SendMessageA(viewer,EM_GETSEL,(WPARAM)&caret,0);
#ifdef TB_AUTO_DEBUG
    DWORD publish_started=GetTickCount();
#endif
    unsigned i=late_picture.mark,slot=late_picture.used,pool=late_picture.pool;
    int at=(int)mark_index[i],ok;
    const TbImageView *t=&late_picture.view;
    article_views[slot]=*t;article_view_pool[slot]=(unsigned char)pool;
    picture_slot[i]=(int)slot;
    SendMessageA(viewer,WM_SETREDRAW,FALSE,0);
    ok=publish_article(viewer,response_page.url,0);
    if(ok){rebuild_picture_flow();ok=tb_flow_count()!=0;}
    if(ok){
        int units=unicode?GetWindowTextLengthW(viewer):GetWindowTextLengthA(viewer);
        int removed=old_units-units;
        anchor=picture_rebased_offset(anchor,at,(int)mark_index[i],removed);
        caret=(DWORD)picture_rebased_offset((int)caret,at,(int)mark_index[i],removed);
        ++late_picture.used;
        late_picture.dirty=1;
        if(live_page.no_history){
            response_page.no_history=1;
            for(unsigned j=0;j<2;++j)if(history[j].bytes && history[j].id==worker_document){
                HeapFree(GetProcessHeap(),0,history[j].bytes);history[j].bytes=NULL;
            }
        }
#ifdef TB_AUTO_DEBUG
        TB_DEBUG_LOG("late-picture","mark=%u surface=%u width=%u height=%u publish=%lu ms",
            i,pool,t->w,t->h,(unsigned long)(GetTickCount()-publish_started));
#endif
    }else{
        /* Failed projection restores the original alternate text and links. */
        picture_slot[i]=-1;late_picture.armed=0;
        if(publish_article(viewer,response_page.url,0))rebuild_picture_flow();
        if(!tb_flow_count())native_article_fallback();
    }
    SendMessageA(viewer,EM_SETSEL,(WPARAM)caret,(LPARAM)caret);
    tb_scroll_place_image();tb_scroll_sync();
    int target=tb_flow_count()?tb_flow_y(tb_flow_line(anchor))-relative:visual;
    tb_scroll_step(target-tb_web_scroll());
    SendMessageA(viewer,WM_SETREDRAW,TRUE,0);
    InvalidateRect(viewer,NULL,FALSE);
}

static void continue_article_layout(unsigned chunks)
{
    int previous_end=tb_flow_offset(tb_flow_height());
    int visual=tb_web_scroll();
    int row=tb_flow_pick(visual,0);
    int anchor=row>=0?tb_flow_start(row):0;
    int state=tb_flow_continue(0,chunks);
    if(state<0){
        if(!native_article_fallback())published_fragment=-1;
        if(!seek_fragment){
            tb_scroll_sync();
            int native_line=(int)SendMessageA(viewer,EM_LINEFROMCHAR,(WPARAM)anchor,0);
            tb_scroll_step(native_line-tb_web_scroll());
            InvalidateRect(viewer,NULL,FALSE);
        }
    }else if(!seek_fragment && tb_flow_offset(tb_flow_height())>previous_end)tb_scroll_extend();
    /* A synchronous End or section jump leaves the next timer tick to clear
     * its footer. The timer path can clear it in the current dispatch. */
    if(state<=0 && chunks && !worker && !seek_fragment){
        KillTimer(owner,TB_WEB_TIMER);
        tb_web_picture_scrolled(tb_web_scroll());
    }
}

void tb_web_finish_layout(void)
{
    if(viewer && tb_flow_pending())continue_article_layout(0);
}

/* A deep link needs the target and enough geometry below it to show the
 * requested viewport. Continue in normal timer slices while it is hidden. */
static int fragment_row(void)
{
    if(published_fragment<0)return 0;
    if(!tb_flow_ready_at(published_fragment))return -1;
    int row=(int)SendMessageA(viewer,EM_LINEFROMCHAR,published_fragment,0);
    if(row<0)return tb_flow_pending()?-1:0;
    if(tb_flow_count()){
        row=tb_flow_y(row);
        if(tb_flow_pending()){
            RECT format;
            SendMessageA(viewer,EM_GETRECT,0,(LPARAM)&format);
            if(tb_flow_offset(tb_flow_height())-tb_flow_offset(row)<format.bottom-format.top)return -1;
        }
    }
    return row;
}
static void reveal_fragment(int row)
{
    seek_fragment=loading=initial_fragment=0;
    tb_scroll_sync();
    tb_scroll_step(row-tb_web_scroll());
    tb_scroll_menu(menu_open);
    if(!menu_open){ShowWindow(viewer,SW_SHOWNA);if(links)ShowWindow(links,SW_SHOWNA);}
}

#ifdef TB_AUTO_DEBUG
int tb_web_debug_complete(void){return !loading && !tb_flow_pending();}

int tb_web_debug_height(int pixels)
{
    RECT format,client;
    if(!viewer || !flow_count || !(flow_bands[flow_count-1].inner&TB_FLOW_VIEWPORT_TAIL) ||
       !IsWindowVisible(viewer) || !GetClientRect(viewer,&client))return -1;
    SendMessageA(viewer,EM_GETRECT,0,(LPARAM)&format);
    if(format.top+pixels>client.bottom)return -1;
    format.bottom=format.top+pixels;
    SendMessageA(viewer,EM_SETRECTNP,0,(LPARAM)&format);
    rebuild_picture_flow();
    SendMessageA(viewer,EM_GETRECT,0,(LPARAM)&format);
    tb_scroll_sync();
    InvalidateRect(viewer,NULL,FALSE);
    TB_DEBUG_LOG("reader-height","requested=%d actual=%ld",pixels,format.bottom-format.top);
    return tb_flow_count()?1:-1;
}

static int debug_position_visible(int offset,const RECT *rect)
{
    LRESULT pos=SendMessageA(viewer,EM_POSFROMCHAR,(WPARAM)offset,0);
    int x=(short)LOWORD(pos),y=(short)HIWORD(pos);
    return pos!=-1 && x>=rect->left && x<rect->right && y>=rect->top && y<rect->bottom;
}

/* -2 means probe failure; -1 means a successful search found no match. */
static int debug_find_offset(const char *utf8,int visible_only)
{
    WCHAR needle[256];
    wchar_t *found_w=NULL;
    char *found_a=NULL;
    int count=MultiByteToWideChar(CP_UTF8,0,utf8,-1,needle,256);
    if(!viewer || !IsWindowVisible(viewer) || count<2)return -2;
    RECT rect;
    if(visible_only)SendMessageA(viewer,EM_GETRECT,0,(LPARAM)&rect);
    int unicode=IsWindowUnicode(viewer),read=0;
    /* EDIT owns published text. Never search worker scratch or invoke layout. */
    unsigned bytes=(unsigned)(unicode?GetWindowTextLengthW(viewer):GetWindowTextLengthA(viewer));
    if(!bytes || bytes>VIEW_LIMIT)return -2;
    void *buffer=HeapAlloc(GetProcessHeap(),0,(bytes+1)*(unicode?sizeof(WCHAR):1));
    if(!buffer)return -2;
    if(unicode){
        read=GetWindowTextW(viewer,buffer,(int)bytes+1);
        if(read>0){
            found_w=wcsstr(buffer,needle);
            while(visible_only && found_w && !debug_position_visible((int)(found_w-(WCHAR *)buffer),&rect))
                found_w=wcsstr(found_w+1,needle);
        }
    }else{
        char ansi[512];BOOL substituted=FALSE;
        if(WideCharToMultiByte(CP_ACP,0,needle,-1,ansi,sizeof(ansi),NULL,&substituted) && !substituted){
            read=GetWindowTextA(viewer,buffer,(int)bytes+1);
            if(read>0){
                /* Match only at complete ANSI character boundaries. */
                size_t n=strlen(ansi);
                for(char *p=buffer;*p;p=CharNextA(p)){
                    if(strncmp(p,ansi,n) || (visible_only && !debug_position_visible((int)(p-(char *)buffer),&rect)))continue;
                    found_a=p;
                    break;
                }
            }
        }
    }
    int at=read<=0?-2:found_w?(int)(found_w-(WCHAR *)buffer):found_a?(int)(found_a-(char *)buffer):-1;
    HeapFree(GetProcessHeap(),0,buffer);
    return at;
}

static int debug_pointer(const char *arg,int drag)
{
    RECT r;int p[4];
    if(!viewer || !IsWindowVisible(viewer) || !GetClientRect(viewer,&r) || !tb_debug_points(arg,p,drag?4:2))return -1;
    for(int i=0;i<(drag?4:2);i+=2)if(p[i]>=r.right || p[i+1]>=r.bottom)return -1;
    LPARAM start=MAKELPARAM(p[0],p[1]),end=drag?MAKELPARAM(p[2],p[3]):start;
    SendMessageA(viewer,WM_LBUTTONDOWN,MK_LBUTTON,start);
    if(drag)SendMessageA(viewer,WM_MOUSEMOVE,MK_LBUTTON,end);
    SendMessageA(viewer,WM_LBUTTONUP,0,end);
    return 1;
}
int tb_web_debug_text(const char *utf8,TbDebugAction action)
{
    static struct {unsigned document; int at,top,rows; LRESULT pos;} mark;
    if(action==TB_DEBUG_SEARCH_ENTER || action==TB_DEBUG_SEARCH_CLICK)
        return tb_home_debug_submit(utf8,action==TB_DEBUG_SEARCH_CLICK);
    if(action==TB_DEBUG_CLICK_READER || action==TB_DEBUG_DRAG_READER)
        return debug_pointer(utf8,action==TB_DEBUG_DRAG_READER);
    if(action==TB_DEBUG_READER_KEY){
        if(!viewer || !IsWindowVisible(viewer))return -1;
        if(!strcmp(utf8,"TAB")){
            if(GetFocus()!=viewer)return tb_scroll_key(VK_TAB)?1:-1;
            SendMessageA(viewer,WM_KEYDOWN,VK_TAB,0);
        }else{
            if(GetFocus()!=viewer || !tb_scroll_disclosure_focus())return -1;
            SendMessageA(viewer,WM_KEYDOWN,!strcmp(utf8,"ENTER")?VK_RETURN:VK_SPACE,0);
        }
        return tb_scroll_disclosure_focus()?1:-1;
    }
    int at=debug_find_offset(utf8,action==TB_DEBUG_CLICK_TEXT);
    if(action==TB_DEBUG_WAIT_TEXT){
        if(at==-1 || at==-2)return 0;
        if(at<0)return -1;
        tb_debug_log("text-ready","%s offset=%d",utf8,at);
        return 1;
    }
    if(action==TB_DEBUG_WAIT_ABSENT){
        if(at>=0 || at==-2)return 0;
        if(at!=-1)return -1;
        tb_debug_log("absent-ready","%s",utf8);return 1;
    }
    if(action==TB_DEBUG_ABSENT){
        tb_debug_log("absent","%s offset=%d",utf8,at);
        return at==-1?1:-1;
    }
    if(at<0){tb_debug_log("text","%s offset=%d",utf8,at);return -1;}
    if(action==TB_DEBUG_ASSERT)return 1;
    if(action==TB_DEBUG_SELECTED){
        DWORD a=0,b=0;WCHAR word[256];
        int n=MultiByteToWideChar(CP_UTF8,0,utf8,(int)strlen(utf8),word,256);
        if(n && !IsWindowUnicode(viewer))n=WideCharToMultiByte(CP_ACP,0,word,n,NULL,0,NULL,NULL);
        SendMessageA(viewer,EM_GETSEL,(WPARAM)&a,(LPARAM)&b);
        tb_debug_log("selection","%s offset=%d start=%lu end=%lu",utf8,at,(unsigned long)a,(unsigned long)b);
        return n>0 && a<=(unsigned)at && b>=(unsigned)(at+n)?1:-1;
    }
    int line=(int)SendMessageA(viewer,EM_LINEFROMCHAR,(WPARAM)at,0);
    int rows=tb_flow_count(),pending=tb_flow_pending(),top=tb_web_scroll();
    if(action==TB_DEBUG_JUMP){
        if(line<0)return -1;
        tb_scroll_step((rows?tb_flow_y(line):line)-top);
        return 1;
    }
    LRESULT pos=SendMessageA(viewer,EM_POSFROMCHAR,(WPARAM)at,0);
    int x=(short)LOWORD(pos),y=(short)HIWORD(pos);
    RECT r;
    SendMessageA(viewer,EM_GETRECT,0,(LPARAM)&r);
    int visible=line>=0 && pos!=-1 && x>=r.left && x<r.right && y>=r.top && y<r.bottom;
    tb_debug_log("layout-probe","%s rows=%d pending=%d top=%d line=%d x=%d y=%d visible=%d",
                 utf8,rows,pending,top,line,x,y,visible);
    switch(action){
    case TB_DEBUG_UNLAID:return rows && pending && line==-1 && pos==-1?1:-1;
    case TB_DEBUG_VISIBLE:return visible?1:-1;
    case TB_DEBUG_MARK_VIEW:
        if(!visible || !pending || !top)return -1;
        mark.document=pending_document;mark.at=at;mark.top=top;mark.rows=rows;mark.pos=pos;
        return 1;
    case TB_DEBUG_ASSERT_VIEW:
        return visible && !pending && mark.document==pending_document && mark.at==at &&
               rows>mark.rows && top==mark.top && pos==mark.pos?1:-1;
    case TB_DEBUG_CLICK_PENDING:
    case TB_DEBUG_CLICK_TEXT:
        if(!visible || (action==TB_DEBUG_CLICK_PENDING && (!pending || !rows)) || x+1>=r.right || y+1>=r.bottom)return -1;
        /* Deliver a real reader click, not a direct jump or navigation call. */
        pos=MAKELPARAM(x+1,y+1);
        SendMessageA(viewer,WM_LBUTTONDOWN,MK_LBUTTON,pos);
        SendMessageA(viewer,WM_LBUTTONUP,0,pos);
        return 1;
    default:return -1;
    }
}
#endif

#ifdef TB_NETWORK_VIDEO
/* UI-thread arbitration for the development player. The shared TLS stack
 * is intentionally still single-owner (cancel, CA and PRNG state). Do not
 * cancel an active page/WS merely to take this lease. */
static int media_owns_network;
int tb_web_claim_network(void)
{
    if (media_owns_network || worker || loading || pending[0]) return 0;
    media_owns_network = 1;
    if (owner) KillTimer(owner, TB_WEB_TIMER);
    return 1;
}
void tb_web_return_network(void)
{
    media_owns_network = 0;
    if (owner && (viewer || packaged)) SetTimer(owner, TB_WEB_TIMER, 1, NULL);
}
#endif

const char *tb_web_tick(HWND window)
{
    DWORD code,id;
    const char *final_url=NULL;
#ifdef TB_NETWORK_VIDEO
    if (media_owns_network) return NULL;
#endif
    if(seek_fragment){
        if(tb_flow_pending())continue_article_layout(FLOW_TIMER_CHUNKS);
        int row=fragment_row();
        if(row<0)return NULL;
        reveal_fragment(row);
        if(!tb_flow_pending()){
            KillTimer(window,TB_WEB_TIMER);
            tb_web_picture_scrolled(tb_web_scroll());
        }
        return response_page.url;
    }
    if(tb_flow_pending()){
        continue_article_layout(FLOW_TIMER_CHUNKS);
        return NULL;
    }
    if (worker) {
        if (WaitForSingleObject(worker,0)==WAIT_TIMEOUT) {
            if (ws_ack) {
                if (!stop(NULL)) {
                    DWORD delay=tb_js_tick(viewer);
                    if (delay) SetTimer(window,TB_WEB_TIMER,delay,NULL);
                    else KillTimer(window,TB_WEB_TIMER);
                }
                return NULL;
            }
            LONG bytes=InterlockedCompareExchange(&received,0,0);
            if (viewer && !stop(NULL) && bytes!=last_received) {
                last_received=bytes;
                sprintf(status,"Downloading ... %ld bytes",bytes);
            }
            return NULL;
        }
        GetExitCodeThread(worker,&code); CloseHandle(worker); worker=NULL;
        DisclosureSource *changed_details=detail_job; detail_job=NULL;
        if(late_picture.job){
            late_picture.job=0;
            late_picture.spent+=GetTickCount()-late_picture.started;
            late_picture.ready=viewer && !stop(NULL) && !code;
            commit_late_picture();
            goto schedule;
        }
        if(stop(NULL)){
            forget_details(worker_document);uncached_details_document=0;
        }else if(code==6 && response_page.no_history && find_details(worker_document)){
            /* The active document can still be toggled, but never survives
             * navigation if a newly visible response forbids history. */
            uncached_details_document=worker_document;
        }
        if (ws_ack) { CloseHandle(ws_ack); ws_ack=NULL; }
        else if (polling) {
            polling=0;
            if (packaged && !stop(NULL)) {
                last_check=GetTickCount();
                live_stale=code==1;
                if (code==2) {
                    tb_package_commit();
                    live_changed=1;
                    strcpy(live_version,live_page.etag);
                }
                if (live_stale) {
                    retry_seconds=retry_seconds ? retry_seconds*2 : live_seconds*2;
                    if (retry_seconds>300) retry_seconds=300;
                } else {
                    live_seconds=live_page.refresh_seconds;
                    if (!live_version[0]) live_seconds=0;
                    retry_seconds=0;
                }
            }
        } else if (viewer && !stop(NULL) && code==7) {
            home_panel=tb_home_panel(window,&home,home_image?article_pics:NULL);
            loading=0;
            if(home_panel) {
                tb_scroll_detach();DestroyWindow(viewer);viewer=NULL;
                if(!menu_open)ShowWindow(home_panel,SW_SHOWNA);
                final_url=response_page.url;
            } else {SetWindowTextA(viewer,"Could not open search form");if(!menu_open)ShowWindow(viewer,SW_SHOWNA);}
        } else if (viewer && !stop(NULL) && code==2) {
            tb_scroll_detach(); DestroyWindow(viewer); viewer=NULL;
            tb_package_commit(); packaged=1; loading=0;
            if (response_page.refresh_seconds && response_page.etag[0] && !tb_package_scene()->word_count) {
                live_seconds=response_page.refresh_seconds;
                strcpy(live_source,response_page.url);
                strcpy(live_version,response_page.etag);
                last_check=GetTickCount();
            }
            final_url=response_page.url;
        } else if (viewer && !stop(NULL)) {
            if(changed_details)tb_scroll_attach(viewer,owner);
            int local=code==4;
            int with_image=code==5;
            int restored=code==8;
            int styled=code==6 || restored;
            if(!changed_details && worker_stamp && (!styled || article.range_at!=worker_range ||
               (!worker_range && article_stamp!=worker_stamp))){
                /* Rows from another response cannot restore this visit. */
                range_reset=1;
                requested_line=0;
                initial_fragment=0;
            }
            if (styled) {
                if (publish_article(viewer,response_page.url,0)) code=0;
                else {code=1;strcpy(response_page.error,"Article text conversion failed");}
            }
            if (with_image) {
                int leading=gap_byte && display[gap_byte-1]!='\n';
                unsigned rows=tb_scroll_image(&thumbnail,(IsWindowUnicode(viewer)?gap_wide:gap_byte)+(leading?2:0));
                unsigned add=2*(rows+(unsigned)leading), len=(unsigned)strlen(display);
                if (gap_byte<=len && add<=VIEW_LIMIT-len) {
                    memmove(display+gap_byte+add,display+gap_byte,len-gap_byte+1);
                    for (unsigned k=0;k<add;k+=2) { display[gap_byte+k]='\r'; display[gap_byte+k+1]='\n'; }
                } else tb_scroll_image(NULL,0);
                code=0;
            }
            if (local) code=0;
            loading=0;
            if(styled && !code)reader_breaks(viewer);
            SetWindowTextA(viewer,code?response_page.error:display);
            if(styled && !code && flow_count && (article.table_rows || flow_image_count || flow_inset_count || flow_count>1 || flow_bands[0].align ||
                flow_bands[0].font_size!=TB_READER_FONT_SIZE || flow_bands[0].line_height || flow_bands[0].tab_size || flow_margin_count || flow_surface_count || strlen(display)>=4096)){
                int layout=-1;
#ifdef TB_AUTO_DEBUG
                DWORD flow_started=GetTickCount();
#endif
                int flow_ready=tb_flow_begin(viewer,response_page.url,flow_bands,flow_count,flow_images,flow_image_count,
                                 flow_insets,flow_inset_count,flow_tabs,flow_tab_count,
                                 flow_margins,flow_margin_count,flow_pad_paint,flow_axes,flow_axis_count,flow_surfaces,flow_surface_count,flow_floats,flow_float_count,
                                 display,wide,IsWindowUnicode(viewer));
                if(flow_ready){
                    RECT format;
                    SendMessageA(viewer,EM_GETRECT,0,(LPARAM)&format);
                    /* History stores a visual scroll position. Finish the target
                     * geometry before restoring it and showing the window. */
                    int target=requested_line?0:format.bottom-format.top;
                    layout=tb_flow_continue(target,0);
                }
#ifdef TB_AUTO_DEBUG
                TB_DEBUG_LOG("flow-first","bands=%u bytes=%u ready=%d result=%d pending=%d rows=%d elapsed=%lu",
                    flow_count,(unsigned)strlen(display),flow_ready,layout,tb_flow_pending(),tb_flow_count(),
                    (unsigned long)(GetTickCount()-flow_started));
#endif
                if(layout<0 && !native_article_fallback())code=1;
            }
            if(styled && !code && initial_fragment && published_fragment>=0){
                int row=fragment_row();
                if(row<0){seek_fragment=loading=1;publish_phase(TB_LOAD_LAYOUT);}
                else requested_line=row;
            }
            if(!seek_fragment)initial_fragment=0;
            if (with_image || styled) tb_scroll_place_image();
            if (!menu_open && !seek_fragment) ShowWindow(viewer,SW_SHOWNA);
            if (!code && !seek_fragment) final_url=response_page.url;
            if(styled && !code && !restored){
                if(!response_page.no_history && uncached_details_document!=worker_document)save_history_copy();
            }
            if (!code && link_count) {
                unsigned i;
                links=CreateWindowExA(0,"COMBOBOX","",WS_CHILD|CBS_DROPDOWNLIST|WS_VSCROLL,
                    styled && page_wide?TB_UI_PAGE_X:TB_UI_READING_X,TB_UI_STATUS_Y-34,styled && page_wide?TB_UI_PAGE_W:TB_UI_READING_W,200,window,NULL,GetModuleHandleA(NULL),NULL);
                if (links) {
                    SendMessageA(links,WM_SETFONT,(WPARAM)tb_ui_font(),FALSE);
                    SendMessageA(links,CB_ADDSTRING,0,(LPARAM)"Open a page link ...");
                    for (i=0;i<link_count;++i) SendMessageA(links,CB_ADDSTRING,0,(LPARAM)targets[i]);
                    SendMessageA(links,CB_SETCURSEL,0,0);
                    if (!menu_open && !seek_fragment) ShowWindow(links,SW_SHOWNA);
                }
            }
            if (local && tb_js_start(viewer,response_page.url,&ws_target,ws_origin)) {
                ++ws_generation; InterlockedExchange(&ws_type,0);
                ws_ack=CreateEventA(NULL,FALSE,FALSE,NULL);
                if (ws_ack) worker=CreateThread(NULL,0,ws_run,NULL,0,&id);
                if (!worker) {
                    if (ws_ack) CloseHandle(ws_ack);
                    ws_ack=NULL; tb_js_ws_event(TB_WS_ABORT,NULL);
                }
            }
            if(!seek_fragment)tb_scroll_sync();
            if(changed_details && !code){
                int row=tb_scroll_disclosure_row(detail_action);
                if(row<0 && tb_flow_pending()){
                    /* A late authored summary can shift beyond the prefix
                     * when the content preceding it becomes visible. */
                    tb_web_finish_layout();
                    row=tb_scroll_disclosure_row(detail_action);
                }
                if(row>=0)requested_line=row-detail_relative_row;
            }
            if(styled && !restored && !changed_details && !code){
                for(unsigned j=0;j<article.count;++j)if(late_picture.waiting[j]){late_picture.armed=1;break;}
            }
            if(!seek_fragment)tb_scroll_step(requested_line);
            if(changed_details && !code && detail_focus && GetFocus()==detail_focus_owner)
                tb_scroll_focus_disclosure(detail_focus);
        }
    }
schedule:
    if (pending[0] && viewer) {
        strcpy(response_page.url,pending); pending[0]=0;
        worker_document=pending_document;
        worker_reuse=pending_reuse;
        worker_search=pending_search;
        worker_range=pending_range;
        worker_stamp=pending_stamp;
        InterlockedExchange(&cancelled,0); InterlockedExchange(&received,0); last_received=0;
        publish_phase(TB_LOAD_FETCH);
        SendMessageA(viewer,EM_GETRECT,0,(LPARAM)&reader_base);
        reader_unicode=IsWindowUnicode(viewer);
        worker=CreateThread(NULL,0,download,NULL,0,&id);
        if (!worker) { loading=0; ShowWindow(viewer,SW_SHOWNA); SetWindowTextA(viewer,"Network worker could not start"); }
    }
    if(tb_flow_pending()){
        begin_layout_status();
        if(!SetTimer(window,TB_WEB_TIMER,FLOW_TIMER_MS,NULL)){
            tb_web_finish_layout();
            if(seek_fragment)return tb_web_tick(window);
        }
    }else if (!worker && packaged && live_seconds) {
        DWORD delay=(retry_seconds ? retry_seconds : live_seconds)*1000u;
        DWORD elapsed=GetTickCount()-last_check;
        if (elapsed>=delay) {
            worker=CreateThread(NULL,0,update_live,NULL,0,&id);
            polling=worker!=NULL;
            last_check=GetTickCount();
        }
        SetTimer(window,TB_WEB_TIMER,worker ? 100u : (elapsed<delay ? delay-elapsed : delay),NULL);
    } else if (!worker || ws_ack) {
        if(!worker && late_picture.armed && !stop(NULL)){
            commit_late_picture();
            if(start_late_picture())return final_url;
        }
        DWORD delay=tb_js_tick(viewer);
        if (delay) SetTimer(window,TB_WEB_TIMER,delay,NULL);
        else KillTimer(window,TB_WEB_TIMER);
    }
    return final_url;
}
int tb_web_take_range_reset(void)
{
    int reset=range_reset;
    range_reset=0;
    return reset;
}

int tb_web_next_range(unsigned *at,unsigned *stamp)
{
    if(!viewer || worker || loading || packaged || !article_stamp || !article.next_range)return 0;
    *at=article.next_range;
    *stamp=article_stamp;
    return 1;
}

void tb_web_show(HWND window,const char *url,int scroll,unsigned document_id,int reuse_source,
                 unsigned at,unsigned stamp,int same_origin_search)
{
    tb_web_leave(); owner=window;
    pending_search=same_origin_search;
    pending_range=at;
    pending_stamp=stamp;
    pending_reuse=reuse_source && !worker && article_source && article_source==source_document && !response_page.no_history;
    initial_fragment=scroll==TB_SCROLL_FRESH;requested_line=initial_fragment?0:scroll;
    /* The legacy ANSI multiline EDIT can wrap between UTF-8 bytes on NT.
     * Win9x uses the existing ACP reader and its measured byte positions. */
    if (GetACP()==CP_UTF8 && !(GetVersion() & 0x80000000u))
        viewer=CreateWindowExW(0,L"EDIT",L"Connecting ...",WS_CHILD|ES_MULTILINE|ES_READONLY|ES_AUTOVSCROLL,
            TB_UI_READING_X,TB_UI_BODY_Y+20,TB_UI_READING_W,TB_UI_STATUS_Y-TB_UI_BODY_Y-60,
            owner,NULL,GetModuleHandleA(NULL),NULL);
    else viewer=CreateWindowExA(0,"EDIT","Connecting ...",WS_CHILD|ES_MULTILINE|ES_READONLY|ES_AUTOVSCROLL,
        TB_UI_READING_X,TB_UI_BODY_Y+20,TB_UI_READING_W,TB_UI_STATUS_Y-TB_UI_BODY_Y-60,
        owner,NULL,GetModuleHandleA(NULL),NULL);
    if (!viewer) return;
    SendMessageA(viewer,WM_SETFONT,(WPARAM)tb_ui_reader_font(),FALSE);
    tb_scroll_attach(viewer,owner);
    tb_js_measure_edit(viewer);
    loading_since=GetTickCount(); displayed_word=0x7fffffffL;
    loading=1;
    strcpy(pending,url);
    pending_document=document_id;
    if (!SetTimer(owner,TB_WEB_TIMER,100,NULL)) { pending[0]=0; loading=0; ShowWindow(viewer,SW_SHOWNA); SetWindowTextA(viewer,"Network timer unavailable"); return; }
    tb_web_tick(owner);
}

