#include "local_js.h"
#ifdef TB_AUTO_DEBUG
#include "auto_debug.h"
#endif
#include "../third_party/duktape/duktape.h"
#include <ctype.h>
#include <stdlib.h>
#include <stdint.h>
#include "web_scroll.h"
#include <string.h>

#define SLOT_COUNT 32
#define VALUE_BYTES 512
#define SCRIPT_BYTES 16384
#define SCRIPT_LIMIT 8
#define HEAP_BYTES (2u * 1024u * 1024u)
#define TIMER_COUNT 8
#define TIMER_ARGS 8
#define TIMER_MIN 100u
#define TIMER_MAX 60000u

typedef struct {
    char id[64], value[VALUE_BYTES], pending[VALUE_BYTES];
    unsigned begin,end,offset,length;
    int pos,len,mapped,block;
} TextSlot;
static TextSlot slots[SLOT_COUNT];
static unsigned slot_count, next_slot;
typedef struct { uint16_t end; uint8_t visible_slots; } InlineScript;
static char source[SCRIPT_BYTES];
static InlineScript scripts[SCRIPT_LIMIT];
static unsigned script_count;
static duk_context *js;
/* Only the UI thread owns JS. All deadlines share the existing web wakeup;
 * the heap stash roots callbacks/arguments, never native window handles. */
typedef struct { DWORD id, due, repeat; unsigned nargs; } JsTimer;
static JsTimer timers[TIMER_COUNT];
static DWORD timer_serial, timer_revision, started;
static unsigned live_timers;
static unsigned heap_used;
static HWND reader;
static int running;
static uint32_t dirty_slots;

typedef union { double alignment; unsigned size; } Header;
static void *allocate(void *unused, duk_size_t size)
{
    Header *block;
    (void)unused;
    if (!size || size > HEAP_BYTES-heap_used) return NULL;
    block=malloc(sizeof(*block)+size);
    if (!block) return NULL;
    block->size=(unsigned)size; heap_used+=block->size;
    return block+1;
}
static void release(void *unused, void *ptr)
{
    (void)unused;
    if (ptr) { Header *block=(Header *)ptr-1; heap_used-=block->size; free(block); }
}
static void *resize(void *unused, void *ptr, duk_size_t size)
{
    Header *block; unsigned old;
    if (!ptr) return allocate(unused,size);
    if (!size) { release(unused,ptr); return NULL; }
    block=(Header *)ptr-1; old=block->size;
    if (size>HEAP_BYTES-(heap_used-old)) return NULL;
    block=realloc(block,sizeof(*block)+size);
    if (!block) return NULL;
    block->size=(unsigned)size; heap_used=heap_used-old+block->size;
    return block+1;
}
int tb_js_expired(void *unused) { (void)unused; return GetTickCount()-started >= 100u; }

/* Bounded classic inline scripts and flat text slots. Record parser order
 * before opening the heap. Unsupported pages retain the normal reader. */
static int name_eq(const char *p,size_t n,const char *word)
{ return n==strlen(word) && !_strnicmp(p,word,n); }
static int leaf(const char *p,size_t n)
{ return name_eq(p,n,"p") || name_eq(p,n,"span") || name_eq(p,n,"div") ||
    (n==2 && tolower((unsigned char)*p)=='h' && p[1]>='1' && p[1]<='6'); }
static int attrs(const char *p,const char **end,char *id)
{
    while (*p) {
        const char *key,*val; size_t n,len; char quote;
        while (isspace((unsigned char)*p)) ++p;
        if (*p=='>') { *end=p+1; return 1; }
        if (*p=='/' && p[1]=='>') { *end=p+2; return 1; }
        key=p;
        while (*p && !strchr(" \r\n\t/=>",*p)) ++p;
        n=(size_t)(p-key); if (!n) return 0;
        while (isspace((unsigned char)*p)) ++p;
        if (*p!='=') continue;
        ++p; while (isspace((unsigned char)*p)) ++p;
        quote=(*p=='\'' || *p=='"')?*p++:0;
        val=p;
        while (*p && (quote ? *p!=quote : !isspace((unsigned char)*p) && *p!='>')) ++p;
        len=(size_t)(p-val);
        if (name_eq(key,n,"id")) {
            if (len==0 || len>=64 || id[0]) return 0;
            memcpy(id,val,len); id[len]=0;
        }
        if (quote && *p) ++p;
    }
    return 0;
}
int tb_js_prepare(char *html)
{
    const char *p=html;
    unsigned size=0;
    slot_count=next_slot=script_count=0;
    while ((p=strchr(p,'<'))!=NULL) {
        const char *name,*after,*text; size_t n;
        char id[64]="";
        ++p;
        if (!strncmp(p,"!--",3)) { p=strstr(p+3,"-->"); if (!p) return 0; p+=3; continue; }
        name=p; while (isalnum((unsigned char)*p)) ++p;
        n=(size_t)(p-name);
        if (!n) continue;
        if (name_eq(name,n,"style") || name_eq(name,n,"template") || name_eq(name,n,"noscript") ||
            name_eq(name,n,"textarea") || name_eq(name,n,"iframe") || name_eq(name,n,"xmp") ||
            name_eq(name,n,"plaintext") || name_eq(name,n,"noembed") || name_eq(name,n,"noframes") ||
            name_eq(name,n,"svg") || name_eq(name,n,"math")) return 0;
        if (!attrs(p,&after,id)) return 0;
        if (name_eq(name,n,"title")) {
            /* RCDATA is inert even when it contains a literal script tag. */
            const char *close=strchr(after,'<');
            if (!close || _strnicmp(close,"</title>",8)) return 0;
            p=close+8; continue;
        }
        if (name_eq(name,n,"meta")) {
            const char *k;
            for (k=p;k<after;++k) if (!_strnicmp(k,"http-equiv",10)) return 0;
        }
        if (name_eq(name,n,"script")) {
            const char *close=after; size_t bytes;
            if (p+1!=after) return 0;
            while ((close=strchr(close,'<'))!=NULL && _strnicmp(close,"</script>",9)) ++close;
            if (!close) return 0;
            bytes=(size_t)(close-after); p=close+9;
            if (!bytes) continue;
            if (script_count==SCRIPT_LIMIT || bytes>SCRIPT_BYTES-size) return 0;
            memcpy(source+size,after,bytes); size+=(unsigned)bytes;
            scripts[script_count++]=(InlineScript){(uint16_t)size,(uint8_t)slot_count};
            continue;
        }
        p=after;
        if (!id[0] || !leaf(name,n)) continue;
        text=strchr(after,'<');
        if (!text || text[1]!='/' || _strnicmp(text+2,name,n) || text[2+n]!='>') continue;
        if (slot_count==SLOT_COUNT || text-after>=VALUE_BYTES) return 0;
        {
            TextSlot *s=slots+slot_count++; unsigned i;
            for (i=0;i+1<slot_count;++i) if (!strcmp(slots[i].id,id)) return 0;
            memset(s,0,sizeof(*s)); strcpy(s->id,id);
            s->block=!name_eq(name,n,"span");
            s->begin=(unsigned)(after-html); s->end=(unsigned)(text-html);
        }
    }
    return script_count && slot_count;
}
int tb_js_boundary(unsigned input,unsigned output,int opening)
{
    TextSlot *s;
    if (next_slot>=slot_count) return 0;
    s=slots+next_slot;
    if (opening && input==s->begin) { s->offset=output; s->mapped=1; }
    if (!opening && s->mapped && input==s->end) {
        s->length=output-s->offset;
        ++next_slot;
        return s->block && !s->length;
    }
    return 0;
}
/* The legacy multiline ANSI EDIT can index bytes even on NT. Calibrate once
 * on the actual hidden reader, before any document or selection exists. */
static int byte_positions=-1;
void tb_js_measure_edit(HWND edit)
{
    static const WCHAR sample[]={0x65e5,0x672c,0xd55c,0x00e9,0};
    char text[32]; DWORD end=0;
    int bytes;
    if (byte_positions>=0) return;
    bytes=WideCharToMultiByte(CP_ACP,0,sample,-1,text,sizeof(text),NULL,NULL);
    byte_positions=1;
    if (bytes<=0 || MultiByteToWideChar(CP_ACP,0,text,bytes,NULL,0)==bytes) return;
    SetWindowTextA(edit,text);
    SendMessageA(edit,EM_SETSEL,0,-1);
    SendMessageA(edit,EM_GETSEL,0,(LPARAM)&end);
    byte_positions=end==(DWORD)(bytes-1);
    SetWindowTextA(edit,"Connecting ...");
}
static int edit_units(const char *buf,int bytes);
static int ansi(const char *utf8,int bytes,char *out,int cap)
{
    WCHAR wide[VALUE_BYTES]; int n;
    if (!bytes) { out[0]=0; return 0; }
    n=MultiByteToWideChar(CP_UTF8,0,utf8,bytes,wide,VALUE_BYTES);
    if (!n) return -1;
    n=WideCharToMultiByte(CP_ACP,0,wide,n,out,cap-1,NULL,NULL);
    if (!n) return -1;
    out[n]=0; return n;
}
int tb_js_map(const char *plain,unsigned bytes,unsigned charset,unsigned display_bytes)
{
    WCHAR wide[512]; unsigned i,pos=0; int ansi_pos=0;
    if (charset!=CP_UTF8 || next_slot!=slot_count ||
        display_bytes + slot_count*(VALUE_BYTES-1u) >= 30000u) return 0;
    for (i=0;i<slot_count;++i) {
        TextSlot *s=slots+i; unsigned end=s->offset+s->length;
        if (!s->mapped || end>bytes || pos>s->offset) return 0;
        while (pos<s->offset) {
            unsigned stop=pos+400<s->offset ? pos+400 : s->offset, j; int n;
            while (stop>pos && ((unsigned char)plain[stop]&0xc0)==0x80) --stop;
            if (stop==pos) return 0;
            n=MultiByteToWideChar(CP_UTF8,0,plain+pos,(int)(stop-pos),wide,512);
            if (!n) return 0;
            { char tmp[1024]; int k=WideCharToMultiByte(CP_ACP,0,wide,n,tmp,sizeof(tmp),NULL,NULL);
              if (!k) return 0;
              ansi_pos+=edit_units(tmp,k); }
            for (j=pos;j<stop;++j) if (plain[j]=='\n') ++ansi_pos;
            pos=stop;
        }
        s->pos=ansi_pos;
        memcpy(s->value,plain+pos,end-pos); s->value[end-pos]=0;
        memcpy(s->pending,s->value,end-pos+1);
        { char buf[VALUE_BYTES]; s->len=ansi(s->value,(int)(end-pos),buf,sizeof(buf));
          if (s->len>=0) s->len=edit_units(buf,s->len); }
        if (s->len<0) return 0;
        ansi_pos+=s->len; pos=end;
    }
    return 1;
}
static duk_ret_t write_value(duk_context *ctx)
{
    duk_int_t index=duk_require_int(ctx,0); duk_size_t n;
    const char *value=duk_require_lstring(ctx,1,&n);
    if (index<0 || (unsigned)index>=slot_count || n>=VALUE_BYTES || memchr(value,0,n) ||
        memchr(value,'\n',n) || memchr(value,'\r',n)) return DUK_RET_RANGE_ERROR;
    memcpy(slots[index].pending,value,n); slots[index].pending[n]=0;
    dirty_slots |= UINT32_C(1) << index;
    return 0;
}
static duk_ret_t schedule(duk_context *ctx)
{
    duk_idx_t nargs=duk_get_top(ctx);
    if (!duk_is_callable(ctx,0) || nargs>2+TIMER_ARGS) return DUK_RET_TYPE_ERROR;
    /* Coercion can itself execute JS. Do it before finding/assigning a slot. */
    duk_double_t ms=nargs<2?0:duk_to_number(ctx,1);
    if (ms>TIMER_MAX || timer_serial==INT32_MAX) return DUK_RET_RANGE_ERROR;
    DWORD delay=ms>=TIMER_MIN?(DWORD)ms:TIMER_MIN; /* includes NaN and omitted delay */
    if (live_timers==TIMER_COUNT) return DUK_RET_RANGE_ERROR;
    unsigned i=0;
    while (timers[i].id) ++i;
    duk_push_heap_stash(ctx); duk_get_prop_string(ctx,-1,"timers");
    duk_push_bare_array(ctx); duk_dup(ctx,0); duk_put_prop_index(ctx,-2,0);
    for (duk_idx_t arg=2;arg<nargs;++arg) {
        duk_dup(ctx,arg); duk_put_prop_index(ctx,-2,(duk_uarridx_t)(arg-1));
    }
    duk_put_prop_index(ctx,-2,i);
    timers[i]=(JsTimer){++timer_serial,GetTickCount()+delay,
                        duk_get_current_magic(ctx)?delay:0,(unsigned)(nargs>2?nargs-2:0)};
    ++live_timers; ++timer_revision;
    duk_push_uint(ctx,timers[i].id); return 1;
}
static void retire_timer(unsigned i)
{
    timers[i].id=0; --live_timers; ++timer_revision;
}
static duk_ret_t clear_timer(duk_context *ctx)
{
    duk_double_t number=duk_to_number(ctx,0);
    if (!(number>=1 && number<=INT32_MAX)) return 0;
    DWORD id=(DWORD)number;
    if (id!=number || !live_timers) return 0;
    for (unsigned i=0;i<TIMER_COUNT;++i) if (timers[i].id==id) {
        duk_push_heap_stash(ctx); duk_get_prop_string(ctx,-1,"timers");
        duk_del_prop_index(ctx,-1,i); retire_timer(i); break;
    }
    return 0;
}
static unsigned first_timer(void)
{
    unsigned best=TIMER_COUNT;
    if (live_timers) for (unsigned i=0;i<TIMER_COUNT;++i) if (timers[i].id &&
        (best==TIMER_COUNT || (LONG)(timers[i].due-timers[best].due)<0 ||
         (timers[i].due==timers[best].due && timers[i].id<timers[best].id))) best=i;
    return best;
}
DWORD tb_js_delay(HWND edit)
{
    if (!running || edit!=reader || !live_timers) return 0;
    unsigned i=first_timer();
    LONG left=(LONG)(timers[i].due-GetTickCount());
    return left>0?(DWORD)left:1;
}
/* One read-only socket, declared at initialization. Do not start I/O until
 * script initialization has completed successfully. */
static const char *initial_page;
static TbUrl *initial_endpoint;
static char *initial_origin;
static int socket_requested;
static duk_ret_t socket_ctor(duk_context *ctx)
{
    duk_size_t n;
    const char *ref=duk_require_lstring(ctx,0,&n);
    if (!duk_is_constructor_call(ctx) || duk_get_top(ctx)!=1 || socket_requested || !initial_page ||
        n!=strlen(ref) || !tb_ws_endpoint(initial_page,ref,initial_endpoint,initial_origin)) return DUK_RET_TYPE_ERROR;
    duk_push_heap_stash(ctx); duk_push_this(ctx);
    duk_push_int(ctx,0); duk_put_prop_string(ctx,-2,"readyState");
    duk_put_prop_string(ctx,-2,"socket"); socket_requested=1; return 0;
}
static const char bootstrap[]=
"(function(write){var table=Object.create(null),define=Object.defineProperty;"
"this.document={getElementById:function(id){return table[id]||null},"
"querySelector:function(sel){return sel[0]==='#'?table[sel.slice(1)]||null:null}};"
"return function(id,value,i){table[id]=define({},'textContent',{get:function(){return value},"
"set:function(v){v=String(v);if(v!==value){write(i,v);value=v}}});};})";
static void expose_slots(duk_context *ctx,duk_idx_t add,unsigned *visible,unsigned end)
{
    for (;*visible<end;++*visible) {
        unsigned i=*visible;
        duk_dup(ctx,add);
        duk_push_string(ctx,slots[i].id);
        duk_push_string(ctx,slots[i].value);
        duk_push_uint(ctx,i);
        duk_call(ctx,3); duk_pop(ctx);
    }
}
static duk_ret_t initialize(duk_context *ctx,void *unused)
{
    unsigned visible=0, offset=0; (void)unused;
    duk_push_global_object(ctx); duk_del_prop_string(ctx,-1,"Duktape"); duk_pop(ctx);
    duk_eval_string(ctx,bootstrap);
    duk_push_c_function(ctx,write_value,2); duk_call(ctx,1);
    duk_idx_t add=duk_get_top_index(ctx);
    duk_push_heap_stash(ctx); duk_push_bare_array(ctx); duk_put_prop_string(ctx,-2,"timers"); duk_pop(ctx);
    duk_push_c_function(ctx,schedule,DUK_VARARGS); duk_put_global_string(ctx,"setTimeout");
    duk_push_c_function(ctx,schedule,DUK_VARARGS); duk_set_magic(ctx,-1,1);
    duk_put_global_string(ctx,"setInterval");
    duk_push_c_function(ctx,clear_timer,1); duk_dup(ctx,-1);
    duk_put_global_string(ctx,"clearTimeout"); duk_put_global_string(ctx,"clearInterval");
    duk_push_c_function(ctx,socket_ctor,DUK_VARARGS); duk_put_global_string(ctx,"WebSocket");
    /* Compile separate global programs. A later declaration or strict-mode
     * directive cannot change what an earlier script saw. */
    for (unsigned i=0;i<script_count;++i) {
        const InlineScript *script=scripts+i;
        expose_slots(ctx,add,&visible,script->visible_slots);
        duk_compile_lstring(ctx,0,source+offset,script->end-offset);
        duk_call(ctx,0); duk_pop(ctx);
        offset=script->end;
    }
    expose_slots(ctx,add,&visible,slot_count);
    return 0;
}
static int edit_units(const char *buf,int bytes)
{
    if (!bytes || byte_positions) return bytes;
    return MultiByteToWideChar(CP_ACP,0,buf,bytes,NULL,0);
}
static void publish(void)
{
    unsigned i; int top,lines,shift=0;
    if (!dirty_slots) return;
    top=(int)SendMessageA(reader,EM_GETFIRSTVISIBLELINE,0,0);
    lines=(int)SendMessageA(reader,EM_GETLINECOUNT,0,0);
    DWORD a,b; int changed=0;
    SendMessageA(reader,EM_GETSEL,(WPARAM)&a,(LPARAM)&b);
    for (i=0;i<slot_count;++i) {
        TextSlot *s=slots+i; char buf[VALUE_BYTES]; int n,delta;
        s->pos+=shift;
        if (!(dirty_slots & (UINT32_C(1)<<i)) || !strcmp(s->pending,s->value)) continue;
        n=ansi(s->pending,(int)strlen(s->pending),buf,sizeof(buf));
        if (n<0) continue;
        n=edit_units(buf,n); delta=n-s->len;
        SendMessageA(reader,EM_SETSEL,s->pos,s->pos+s->len);
        SendMessageA(reader,EM_REPLACESEL,FALSE,(LPARAM)buf);
        if (a>(unsigned)s->pos) a=(unsigned)s->pos+((a>=(unsigned)(s->pos+s->len))?(int)(a-s->pos)+delta:n);
        if (b>(unsigned)s->pos) b=(unsigned)s->pos+((b>=(unsigned)(s->pos+s->len))?(int)(b-s->pos)+delta:n);
        shift+=delta;
        s->len=n; strcpy(s->value,s->pending); changed=1;
    }
    dirty_slots=0;
    if (changed) {
        SendMessageA(reader,EM_SETSEL,a,b);
        SendMessageA(reader,EM_LINESCROLL,0,top-(int)SendMessageA(reader,EM_GETFIRSTVISIBLELINE,0,0));
        if (lines!=(int)SendMessageA(reader,EM_GETLINECOUNT,0,0)) tb_scroll_sync();
    }
}
int tb_js_start(HWND edit,const char *page,TbUrl *endpoint,char *origin)
{
    reader=edit; started=GetTickCount();
    js=duk_create_heap(allocate,resize,release,NULL,NULL);
    if (!js) return 0;
    initial_page=page; initial_endpoint=endpoint; initial_origin=origin;
    int status=duk_safe_call(js,initialize,NULL,0,1);
    initial_page=NULL; initial_endpoint=NULL; initial_origin=NULL;
    if (status!=DUK_EXEC_SUCCESS) { tb_js_close(); return 0; }
    duk_pop(js); publish(); running=1;
    if (!live_timers && !socket_requested) tb_js_close();
    return socket_requested;
}
typedef struct { int type; const unsigned char *data; unsigned n; } SocketEvent;
static duk_ret_t call_socket(duk_context *ctx,void *arg)
{
    SocketEvent *e=(SocketEvent *)arg;
    const char *name=e->type==TB_WS_OPEN?"onopen":e->type==TB_WS_TEXT?"onmessage":e->type==TB_WS_ERROR?"onerror":"onclose";
    duk_push_heap_stash(ctx); duk_get_prop_string(ctx,-1,"socket");
    if (e->type!=TB_WS_TEXT) { duk_push_int(ctx,e->type==TB_WS_OPEN?1:3); duk_put_prop_string(ctx,-2,"readyState"); }
    duk_get_prop_string(ctx,-1,name);
    if (!duk_is_callable(ctx,-1)) return 0;
    duk_dup(ctx,-2); duk_push_object(ctx);
    if (e->type==TB_WS_TEXT) {
        /* Duktape strings use CESU-8 internally. Only astral characters need
         * conversion; the normal ASCII/Chinese score is already compatible. */
        unsigned i=0;
        while (i<e->n && e->data[i]<0xf0) ++i;
        if (i==e->n) duk_push_lstring(ctx,(const char *)e->data,e->n);
        else {
            unsigned char buf[TB_WS_BYTES*3/2]; unsigned out=i;
            memcpy(buf,e->data,i);
            while (i<e->n) {
                unsigned c=e->data[i++];
                if (c<0xf0) { buf[out++]=(unsigned char)c; continue; }
                unsigned v=((c&7)<<18)|((e->data[i]&63)<<12)|((e->data[i+1]&63)<<6)|(e->data[i+2]&63);
                i+=3; v-=0x10000;
                buf[out++]=0xed; buf[out++]=(unsigned char)(0xa0|(v>>16)); buf[out++]=(unsigned char)(0x80|((v>>10)&63));
                buf[out++]=0xed; buf[out++]=(unsigned char)(0xb0|((v>>6)&15)); buf[out++]=(unsigned char)(0x80|(v&63));
            }
            duk_push_lstring(ctx,(char *)buf,out);
        }
        duk_put_prop_string(ctx,-2,"data");
    }
    duk_call_method(ctx,1); return 0;
}
int tb_js_ws_event(int type,const TbWsBatch *batch)
{
    unsigned begin=0, count=type==TB_WS_TEXT?batch->count:type==TB_WS_ABORT?2:1;
    if (!js || !socket_requested) return 0;
    DWORD revision=timer_revision;
    for (unsigned i=0;i<count;++i) {
        SocketEvent e={type==TB_WS_ABORT?(i?TB_WS_CLOSE:TB_WS_ERROR):type,NULL,0};
        if (type==TB_WS_TEXT) {
            e.data=batch->text+begin; e.n=batch->end[i]-begin; begin=batch->end[i];
        }
        started=GetTickCount();
        if (duk_safe_call(js,call_socket,&e,0,1)!=DUK_EXEC_SUCCESS) { tb_js_close(); return 0; }
        duk_pop(js);
    }
    /* Slot getters see preceding writes; only the final displayed values
     * need an EDIT replacement and selection/scroll restoration. */
    publish();
    if (type==TB_WS_CLOSE || type==TB_WS_ABORT) {
        socket_requested=0; if (!live_timers) tb_js_close();
    }
    return revision==timer_revision?1:2;
}
static duk_ret_t call_timer(duk_context *ctx,void *arg)
{
    unsigned i=*(const unsigned *)arg, nargs=timers[i].nargs;
    duk_push_heap_stash(ctx); duk_get_prop_string(ctx,-1,"timers"); duk_get_prop_index(ctx,-1,i);
    if (!timers[i].repeat) {
        /* Keep this invocation on the stack while allowing callback code to
         * reuse its slot, including when every timer was occupied. */
        duk_del_prop_index(ctx,-2,i); retire_timer(i);
    }
    duk_idx_t callback=duk_get_top_index(ctx);
    duk_get_prop_index(ctx,callback,0); duk_push_global_object(ctx);
    for (unsigned j=1;j<=nargs;++j) duk_get_prop_index(ctx,callback,j);
    duk_call_method(ctx,(duk_idx_t)nargs); return 0;
}
DWORD tb_js_tick(HWND edit)
{
    if (!running || !live_timers || edit!=reader) return 0;
    unsigned i=first_timer();
    DWORD now=GetTickCount(); LONG left=(LONG)(timers[i].due-now);
    if (left>0) return (DWORD)left;
    DWORD id=timers[i].id;
    started=now;
    if (duk_safe_call(js,call_timer,&i,0,1)!=DUK_EXEC_SUCCESS) {
#ifdef TB_AUTO_DEBUG
        tb_debug_log("js-timer","callback failed");
#endif
        tb_js_close(); return 0;
    }
    duk_pop(js); publish();
    /* One callback per WM_TIMER. A stalled UI never replays missed periods;
     * callback-side clear/reuse must not move the newly registered deadline. */
    if (timers[i].id==id) timers[i].due=GetTickCount()+timers[i].repeat;
    if (!live_timers && !socket_requested) tb_js_close();
    return tb_js_delay(edit);
}
void tb_js_close(void)
{
    if (js) duk_destroy_heap(js);
    socket_requested=0; js=NULL; reader=NULL; running=0; dirty_slots=0;
    if (timer_serial) memset(timers,0,sizeof(timers));
    live_timers=0; timer_serial=0;
}
