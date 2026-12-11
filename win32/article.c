#include "article.h"
#include "html_entity.h"
#include "search_home.h"
#include <stdlib.h>
#include <ctype.h>
#include <string.h>
#include <stdint.h>
#ifdef TB_AUTO_DEBUG
#include "auto_debug.h"
#endif

enum { BLOCK=1, NONE=2, ITEM=4, BEFORE=8, AFTER=16, PRE=32 };
enum { ROOT_TAG, ID, CLASS }; enum { ROOT=1,TITLE=2,HIDE=4 };
typedef struct { const char *tag; unsigned char flags,font_size; } Rule;
typedef struct { const char *host,*path; unsigned profile; } Route;
typedef struct { unsigned kind; const char *name; unsigned mode; } Selector;
#include "reading_styles.inc"
#define N(a) (sizeof(a)/sizeof((a)[0]))
typedef struct { const char *p; size_t n; } Span;
typedef struct { Span tag; const TbCssScope *css_scope; unsigned paragraph,style,flags,link,list,ordinal,nav_item,nav_number,columns,box,row,cells,table,pair,inside_pair,align,font_size,line_height,background,border_color,border_width,radius,pad_left,pad_right; unsigned short margin_begin,margin_top,margin_bottom,margin_pairs,vertical_top,vertical_bottom,auto_item,tab_size;
    unsigned short column_gap,column_item_gap,menu_item,cell,cell_begin,surface,image_track,track_slot,track_tail,track_cut,image_height_basis;
    unsigned char height_chain,height_basis,viewport_rows,viewport_surface,viewport_flex;
    unsigned char paint_grid,paint_scope,paint_item,grid_columns,grid_rows,grid_areas,position;
    unsigned char track_item,track_mark,multi,multi_role,font_px,column_text,cell_break,nav_wrap,nav_strip,breadcrumb,thin_picture_cell,definition,disclosure,closed,summary_seen,nav_link; int body,active,hidden,pre,nav,list_pending,visibility_hidden; } Frame;
static int eq(Span a,const char *b) { return a.n==strlen(b) && !memcmp(a.p,b,a.n); }
static int ci(Span a,const char *b)
{
    if(a.n!=strlen(b)) return 0;
    for(size_t i=0;i<a.n;++i) if(tolower((unsigned char)a.p[i])!=b[i]) return 0;
    return 1;
}
static int token(Span s,const char *name)
{
    size_t i=0;
    while(i<s.n) {
        size_t j; while(i<s.n && isspace((unsigned char)s.p[i])) ++i;
        j=i; while(i<s.n && !isspace((unsigned char)s.p[i])) ++i;
        if(eq((Span){s.p+j,i-j},name)) return 1;
    }
    return 0;
}
/* ASCII is byte-identical in UTF-8 and our supported legacy code pages.
 * A memcpy load is alignment/alias safe; never read past the supplied length. */
int tb_article_ascii(const char *p,size_t len)
{
    while(len>=4){uint32_t word;memcpy(&word,p,4);if(word&0x80808080u)return 0;p+=4;len-=4;}
    while(len--){if((unsigned char)*p++>=128)return 0;}return 1;
}
unsigned tb_article_profile(const char *host,const char *path)
{
    Span h={host,strlen(host)};
    for(size_t i=0;i<N(routes);++i) if(ci(h,routes[i].host) && !strncmp(path,routes[i].path,strlen(routes[i].path))) return routes[i].profile;
    return 0;
}
static const Rule *style(const char *tag)
{
    size_t lo=0,hi=N(rules);
    while(lo<hi) { size_t mid=lo+(hi-lo)/2; int d=strcmp(tag,rules[mid].tag);
        if(!d) return rules+mid;
        if(d<0) hi=mid; else lo=mid+1;
    } return 0;
}
static unsigned mode(unsigned profile,const char *tag,Span id,Span cls)
{
    unsigned flags=0;
    if(profile>=N(selector_offsets)-1) profile=0;
    for(unsigned i=selector_offsets[profile];i<selector_offsets[profile+1];++i) { const Selector *s=selectors+i;
        if(s->kind==ID?eq(id,s->name):s->kind==CLASS?token(cls,s->name):!strcmp(tag,s->name)) flags|=s->mode;
    } return flags;
}
typedef struct { Span id,cls,href,src,alt,css,type,media,rel,width,height,colspan,rowspan,controls,expanded,aria_label,title,equiv,name; int hidden,skip_sheet,anonymous_sheet,wrap_hint,breadcrumb; unsigned char input_state,open,role;
#ifdef TB_NETWORK_VIDEO
    unsigned char video_controls;
#endif
} Attr;
enum { INPUT_DISABLED=1, INPUT_CHECKED=2 };
enum { ROLE_BUTTON=1, ROLE_NAVIGATION=2, ROLE_MAIN=3 };
typedef struct { Span type,method,action,name,value,width,equiv,label,size,placeholder; int disabled,hidden,override,external,selected,multiple; } FormAttrs;
enum { OPEN_SOURCE, OPEN_TOGGLE, OPEN_CANONICAL, OPEN_REMOVE };
static Attr attrs(const char *p,const char *end,FormAttrs *form,const TbSheet *sheet,TbCssAttrs *css_attrs,
                  unsigned open_mode)
{
    Attr a={0};
    while(p<end) {
        const char *start; Span k,v={"",0}; char q;
        while(p<end && (isspace((unsigned char)*p) || *p=='/')) ++p;
        start=p; while(p<end && !isspace((unsigned char)*p) && *p!='=' && *p!='/') ++p;
        k=(Span){start,(size_t)(p-start)}; while(p<end && isspace((unsigned char)*p)) ++p;
        if(p<end && *p=='=') { ++p; while(p<end && isspace((unsigned char)*p)) ++p;
            q=p<end && (*p=='"'||*p=='\'')?*p++:0; start=p;
            while(p<end && (q?*p!=q:!isspace((unsigned char)*p))) ++p;
            v=(Span){start,(size_t)(p-start)}; if(q && p<end) ++p;
        }
        /* A toggled boolean is removed or recreated, not assigned a string.
         * Do not let a removed attribute take one of the bounded input slots. */
        if(sheet && sheet->attributes && (!open_mode || k.n!=4 || !ci(k,"open")))
            tb_css_note_attr(sheet,css_attrs,k.p,k.n,v.p,v.n);
        if(form) {
            if(ci(k,"type")) form->type=v; else if(ci(k,"method")) form->method=v;
            else if(ci(k,"action")) form->action=v; else if(ci(k,"name")) form->name=v;
            else if(ci(k,"value")){if(!form->value.p)form->value=v;}
            else if(ci(k,"placeholder")){if(!form->placeholder.p)form->placeholder=v;}
            else if(ci(k,"width")) form->width=v;
            else if(ci(k,"http-equiv")) form->equiv=v; else if(ci(k,"disabled")) form->disabled=1;
            else if(ci(k,"hidden")) form->hidden=1;
            else if(ci(k,"form")) form->external=1;
            else if(ci(k,"label")){if(!form->label.p)form->label=v;}
            else if(ci(k,"size")){if(!form->size.p)form->size=v;}
            else if(ci(k,"selected"))form->selected=1;
            else if(ci(k,"multiple"))form->multiple=1;
            else if(ci(k,"formaction") || ci(k,"formmethod") || ci(k,"dirname") ||
                    (ci(k,"accept-charset") && !ci(v,"utf-8"))) form->override=1;
        }
        if(ci(k,"style")) a.css=v; else if(ci(k,"type")){if(!a.type.p)a.type=v;} else if(ci(k,"media"))a.media=v;
        else if(ci(k,"rel"))a.rel=v;
        else if(ci(k,"disabled")){a.skip_sheet=1;a.input_state|=INPUT_DISABLED;}
        else if(ci(k,"integrity"))a.skip_sheet=1;
        else if(ci(k,"crossorigin")){
            if(!v.n || ci(v,"anonymous"))a.anonymous_sheet=1;
            else a.skip_sheet=1;
        }
        else if(ci(k,"id")){if(!a.id.p)a.id=v;} else if(ci(k,"class")) a.cls=v; else if(ci(k,"href")) a.href=v;
        else if(k.n==4 && ci(k,"name")){if(!a.name.p)a.name=v;}
        else if(k.n==4 && ci(k,"open"))a.open=1;
#ifdef TB_NETWORK_VIDEO
        else if(k.n==8 && ci(k,"controls"))a.video_controls=1;
#endif
        else if(ci(k,"aria-controls")){if(!a.controls.p)a.controls=v;}
        else if(ci(k,"aria-expanded")){if(!a.expanded.p)a.expanded=v;}
        else if(ci(k,"aria-label")){
            if(!a.aria_label.p)a.aria_label=v;
            a.breadcrumb=ci(v,"breadcrumb") || ci(v,"breadcrumbs");
        }
        else if(k.n==5 && ci(k,"title")){if(!a.title.p)a.title=v;}
        else if(ci(k,"role"))a.role=ci(v,"button")?ROLE_BUTTON:ci(v,"navigation")?ROLE_NAVIGATION:ci(v,"main")?ROLE_MAIN:0;
        else if(ci(k,"data-overflow-mode"))a.wrap_hint=ci(v,"wrap");
        else if(ci(k,"width"))a.width=v; else if(ci(k,"height"))a.height=v;
        else if(ci(k,"colspan") && !a.colspan.p)a.colspan=v;
        else if(ci(k,"rowspan") && !a.rowspan.p)a.rowspan=v;
        else if(ci(k,"src")){if(!a.src.p)a.src=v;} else if(ci(k,"alt")) a.alt=v; else if(ci(k,"http-equiv") && !a.equiv.p) a.equiv=v;
        else if(ci(k,"hidden") || (ci(k,"aria-hidden") && ci(v,"true"))) a.hidden=1;
        else if(ci(k,"checked"))a.input_state|=INPUT_CHECKED;
    }
    if(open_mode!=OPEN_SOURCE){
        if(open_mode==OPEN_TOGGLE)a.open^=1;
        if(open_mode==OPEN_REMOVE)a.open=0;
        if(a.open && sheet && sheet->attributes)tb_css_note_attr(sheet,css_attrs,"open",4,"",0);
    }
    return a;
}
static int css_clips_content(const TbDecl *style)
{
    return style->value[CSS_CLIP_PATH]==CSS_NONE ||
           (tb_css_out_of_flow(style->value[CSS_POSITION]) && style->value[CSS_CLIP]==CSS_NONE);
}

/* Unknown literal pragma names are metadata. Retain the conservative policy
 * for supported directives and values with unresolved character references. */
static int blocks_passive_meta(Span equiv)
{
    if(!equiv.n)return 0;
    return ci(equiv,"content-security-policy") || ci(equiv,"refresh") ||
           ci(equiv,"default-style") || memchr(equiv.p,'&',equiv.n)!=NULL;
}

static unsigned cell_span(Span attr,unsigned max)
{
    unsigned n=0,i=0;
    while(i<attr.n && isspace((unsigned char)attr.p[i]))++i;
    if(i<attr.n && attr.p[i]=='+')++i;
    if(i==attr.n || attr.p[i]<'0' || attr.p[i]>'9')return 1;
    for(;i<attr.n && attr.p[i]>='0' && attr.p[i]<='9';++i){
        n=n*10+(unsigned)(attr.p[i]-'0');
        if(n>max)return max+1;
    }
    return n;
}
/* HTML image dimensions accept a leading number, with an immediate '%' for
 * a relative length. Quantize once for the reader's integer pixel geometry. */
static int html_space(char c){return c==' ' || c=='\t' || c=='\r' || c=='\n' || c=='\f';}
static int decimal_digit(char c){return c>='0' && c<='9';}
static unsigned image_dimension(Span attr)
{
    size_t i=0;
    while(i<attr.n && html_space(attr.p[i]))++i;
    if(i==attr.n || !decimal_digit(attr.p[i]))return 0;
    unsigned value=0;
    do {
        value=value*10u+(unsigned)(attr.p[i++]-'0');
        if(value>4096)return 0;
    }while(i<attr.n && decimal_digit(attr.p[i]));
    if(i+1<attr.n && attr.p[i]=='.' && decimal_digit(attr.p[i+1])){
        do{++i;}while(i<attr.n && decimal_digit(attr.p[i]));
    }
    if(i<attr.n && attr.p[i]=='%')return value<=100?TB_CSS_PERCENT+value:0;
    return value+1u;
}
static void emit(TbArticle *o,const char *p,size_t n)
{
    if(o->truncated || !n) return;
    if(n>o->text_limit-o->len) { o->truncated=1; return; }
    memcpy(o->text+o->len,p,n); o->len+=(unsigned)n;
}
/* When a new action needs a full pool, reclaim late decoration once.
 * Keep ranges in source order and never extend an action over a gap. */
#define RICH_RUN_PREFIX (TB_ART_RUNS - 128u)
static void action_run(TbArticle *o,unsigned begin,unsigned end,unsigned link,unsigned flags)
{
    unsigned at=RICH_RUN_PREFIX,n=o->runs;
    while(at<n && o->run[at].begin<begin)++at;
    if(at && o->run[at-1].link==link && o->run[at-1].flags==flags && o->run[at-1].end==begin){
        o->run[at-1].end=(unsigned short)end;
        return;
    }
    if(at<n && o->run[at].link==link && o->run[at].flags==flags && end==o->run[at].begin){
        o->run[at].begin=(unsigned short)begin;
        return;
    }
    if(n>=TB_ART_RUNS)return;
    memmove(o->run+at+1,o->run+at,(n-at)*sizeof(*o->run));
    o->run[at]=(TbTextRun){.begin=(unsigned short)begin,.end=(unsigned short)end,.flags=(unsigned short)flags,.link=(unsigned short)link};
    ++o->runs;
}
static void reserve_action_runs(TbArticle *o)
{
    unsigned n=o->runs;
    o->runs=RICH_RUN_PREFIX;
    o->run_pressure=1;
    for(unsigned i=RICH_RUN_PREFIX;i<n;++i){
        TbTextRun r=o->run[i];
        if(r.link || (r.flags&TB_RUN_INVISIBLE))action_run(o,r.begin,r.end,r.link,r.flags&TB_RUN_INVISIBLE);
    }
}
/* Only retain non-default spans; ordinary prose costs no run entries. */
static void text_run(TbArticle *o,Frame f,const char *p,size_t n)
{
    unsigned begin=o->len;emit(o,p,n);
    if(begin==o->len || !(f.flags || f.link || f.background || f.border_width || f.visibility_hidden))return;
    if(f.visibility_hidden){f.flags|=TB_RUN_INVISIBLE;f.link=0;f.flags&=~TB_RUN_BUTTON;}
    if(o->run_pressure){
        if(f.link)action_run(o,begin,o->len,f.link,0);
        if(f.visibility_hidden)action_run(o,begin,o->len,0,TB_RUN_INVISIBLE);
        return;
    }
    TbTextRun *r=o->runs?&o->run[o->runs-1]:NULL;
    if(r && r->end==begin && r->flags==f.flags && r->link==f.link && r->background==f.background && r->border_color==f.border_color && r->border_width==f.border_width && r->radius==f.radius && r->pad_left==f.pad_left && r->pad_right==f.pad_right){r->end=(unsigned short)o->len;return;}
    if(o->runs<TB_ART_RUNS)o->run[o->runs++]=(TbTextRun){(unsigned short)begin,(unsigned short)o->len,(unsigned short)f.flags,(unsigned short)f.link,
        (unsigned short)f.pad_left,(unsigned short)f.pad_right,(unsigned short)f.border_width,(unsigned short)f.radius,f.background,f.border_color};
    else if(f.link){
        reserve_action_runs(o);
        action_run(o,begin,o->len,f.link,0);
    }
}
static unsigned list_number_text(char *digits,unsigned n)
{
    unsigned i=16;digits[--i]=' ';digits[--i]='.';
    do {digits[--i]=(char)('0'+n%10);n/=10;}while(n);
    digits[--i]=' ';digits[--i]=' ';
    unsigned length=16-i;memmove(digits,digits+i,length);return length;
}
static void nav_marker(TbArticle *o,Frame *stack,unsigned item)
{
    if(!item || !stack[item].list_pending)return;
    Frame *owner=stack+item;owner->list_pending=0;
    char marker[16];unsigned length=owner->nav_number?list_number_text(marker,owner->nav_number):4;
    if(!owner->nav_number)memcpy(marker,"  - ",4);
    if(owner->visibility_hidden)text_run(o,*owner,marker,length);else emit(o,marker,length);
}
static void lines(TbArticle *o,unsigned n)
{
    unsigned k=0; if(!o->len) return;
    for(unsigned j=o->len;k<n && j>=2 && o->text[j-1]=='\n';j-=2) ++k;
    while(k++<n) emit(o,"\r\n",2);
}
/* A block edge inside a measured cell is only a line break when content
 * follows in the same cell. Cell separators and row ends own their edges. */
static void block_lines(TbArticle *o,Frame *cell,unsigned n)
{
    if(!cell)lines(o,n);
    else if(o->len>cell->cell_begin && n>cell->cell_break)cell->cell_break=(unsigned char)n;
}

static void flush_cell_break(TbArticle *o,Frame *cell)
{
    if(cell && cell->cell_break){
        lines(o,cell->cell_break);
        cell->cell_break=0;
    }
}

/* Fixed pixel margins and the zero forms the reader can resolve outright. */
static int supported_block_margin(unsigned value)
{
    return (value && value<TB_CSS_PERCENT) || value==TB_CSS_PERCENT || value==TB_CSS_AUTO;
}

static TbBlockMargin *block_edge(TbArticle *o,unsigned at,unsigned axis)
{
    unsigned i=o->margins;
    /* A closing parent can refer back to its first child. Most inserts append. */
    /* At equal offsets, write the row edge first and close axis scopes
     * inside-out so rejected axes can be composed into that row. */
    while(i){
        const TbBlockMargin *m=o->margin+i-1;
        if(m->at<at)break;
        if(m->at==at){
            if(m->axis==axis)return o->margin+i-1;
            if(!m->axis || (axis && m->axis>axis))break;
        }
        --i;
    }
    if(o->margins==TB_ART_MARGINS)return NULL;
    if(i<o->margins)memmove(o->margin+i+1,o->margin+i,(o->margins-i)*sizeof(*o->margin));
    o->margin[i]=(TbBlockMargin){.at=(unsigned short)at,.axis=(unsigned short)axis};
    ++o->margins;
    return o->margin+i;
}

static unsigned short edge_sum(unsigned sum)
{
    return (unsigned short)(sum>65535u?65535u:sum);
}

static void block_margin(TbArticle *o,unsigned at,unsigned top,unsigned bottom,unsigned gap,unsigned axis)
{
    TbBlockMargin *m=(top || bottom || gap)?block_edge(o,at,axis):NULL;
    if(!m)return;
    if(top>m->top)m->top=(unsigned short)top;
    if(bottom>m->bottom)m->bottom=(unsigned short)bottom;
    m->gap=edge_sum(m->gap+gap);
}

/* Frames close inner first. Own padding separates the child's margin from
 * the margin outside this box. A painted ancestor without own padding
 * still encloses the already accumulated inner padding. */
static void block_padding(TbArticle *o,unsigned at,unsigned pad,unsigned surface,int bottom,unsigned axis)
{
    TbBlockMargin *m=pad?block_edge(o,at,axis):NULL;
    if(!m)return;
    unsigned short *inside=bottom?&m->inside_bottom:&m->inside_top;
    unsigned short *outside=bottom?&m->bottom:&m->top;
    *inside=edge_sum(*inside+*outside+pad);
    *outside=0;
    if(surface){
        unsigned char *head=bottom?&m->paint_bottom:&m->paint_top;
        if(*head && o->pad_paint[*head-1].surface==surface)o->pad_paint[*head-1].extent=*inside;
        else{
            o->pad_paint[o->pad_paints]=(TbPadPaint){*inside,(unsigned char)surface,*head};
            *head=(unsigned char)++o->pad_paints;
        }
    }
}

static void finish_block_margin(TbArticle *o,const Frame *f,unsigned last_picture)
{
    if(!(f->style&BLOCK))return;
    int ordinary=f->margin_pairs==o->pairs;
    unsigned pt=f->vertical_top,pb=f->vertical_bottom;
    if(!f->margin_top && !f->margin_bottom && !f->column_item_gap && !pt && !pb && !f->pair)return;
    unsigned begin=f->margin_begin,end=o->len;
    while(end>begin && (o->text[end-1]=='\r' || o->text[end-1]=='\n'))--end;
    if(last_picture<o->len && last_picture>=end && last_picture>=begin){
        /* A trailing image owns an empty source row at this offset. */
        end=last_picture;
    }else if(end==begin)return;
    if(f->pair){
        TbFlexPair *p=o->pair+f->pair-1;
        p->begin=(unsigned short)begin;p->end=(unsigned short)end;
    }
    unsigned mt=f->margin_top,mb=f->margin_bottom,top_axis=0,bottom_axis=0;
    if(pt || pb || mt || mb || f->column_item_gap){
        unsigned first=f->pair?f->pair-1:f->margin_pairs;
        for(unsigned i=first;i<o->pairs;++i){
            const TbFlexPair *p=o->pair+i;
            if(p->disabled || p->n<2 || p->end<=p->begin)continue;
            int supported=!p->menu && (p->n==2 || p->tracks || p->wrap);
            if(!top_axis && p->begin==begin){if(supported)top_axis=i+1;else pt=mt=0;}
            if(!bottom_axis && p->end==end){if(supported)bottom_axis=i+1;else pb=mb=0;}
        }
        if(!ordinary && !top_axis)mt=0;
        if(!ordinary && !bottom_axis)mb=0;
        /* Keep both sides transactional if either sparse arena is full. */
        unsigned sides=(pt!=0)+(pb!=0);
        if(o->margins+sides<=TB_ART_MARGINS && (!f->surface || o->pad_paints+sides<=TB_ART_PAD_PAINT)){
            block_padding(o,begin,pt,f->surface,0,top_axis);
            block_padding(o,end,pb,f->surface,1,bottom_axis);
        }
    }
    /* A column flex gap belongs before this axis, not inside its first lane. */
    block_margin(o,begin,mt,0,f->column_item_gap,top_axis);
    if(mb)block_margin(o,end,0,mb,0,bottom_axis);
}

enum { MULTI_WRAPPER=1, MULTI_LIST, MULTI_ROOT_LIST, MULTI_ITEM };
enum { MULTI_BAD=1, MULTI_HAS_LIST=2, MULTI_DONE=4 };
/* The start of the next visible item proves the previous emitted item owns
 * one nonempty hard row. An empty item cannot cancel out a multiline one. */
static int multicol_item_row(const TbArticle *o,unsigned start,unsigned end)
{
    return end>=start+3 && o->text[end-2]=='\r' && o->text[end-1]=='\n' &&
           !memchr(o->text+start,'\n',end-start-2);
}
static TbTableRow *table_row(TbArticle *o,unsigned row)
{ return row==TB_TABLE_ROWS+1?&o->long_table.row:o->table_row+row-1; }

static int long_table_row(const TbArticle *o,const TbTableRow *r,const TbTableRow *first,unsigned cols)
{
    if(r->unsupported || (r->flags&(TB_ROW_VSPAN|TB_ROW_PICTURE)) || r->box!=first->box || r->font!=first->font || r->cells!=cols ||
       r->begin>=r->end || (r->begin && o->text[r->begin-1]!='\n'))return 0;
    for(unsigned c=0;c<cols;++c)if(tb_table_span(r,c)!=1)return 0;
    return !memchr(o->text+r->begin,'\n',r->end-r->begin);
}

static void finish_table_row(TbArticle *o,unsigned id)
{
    TbTableRow *row=table_row(o,id);
    row->end=(unsigned short)o->len;
    if(id==TB_TABLE_ROWS+1){
        TbLongTable *longer=&o->long_table;
        const TbTableRow *first=o->table_row+longer->group-1;
        longer->end=row->end;
        if(o->truncated || (unsigned)longer->end-first->begin>TB_LONG_TABLE_BYTES ||
           !long_table_row(o,row,first,longer->cols))longer->bad=1;
    }
}

static void finish_image_track(TbArticle *o,const Frame *f)
{
    if(!f->track_mark || f->track_item<3 || f->track_item>4 || o->truncated)return;
    o->mark[f->track_mark-1].height=f->image_track;
    if(f->track_slot && (f->track_item==3 || (f->track_tail && f->track_tail-1u<o->len))){
        unsigned index=f->track_slot-1u;
        o->pair[index/TB_FLEX_ITEMS].child_width[index%TB_FLEX_ITEMS]=
            f->track_item==3?1:(unsigned short)(f->track_tail+1u);
    }
}

static unsigned last_text(const TbArticle *o)
{
    unsigned end=o->len;
    while(end && (o->text[end-1]=='\r' || o->text[end-1]=='\n'))--end;
    return end;
}

/* A single min-height axis can own the entire reading area. The percentage
 * basis only crosses undecorated, in-flow, definite-height block ancestors. */
static int uncapped_height(const unsigned *v)
{
    return !v[CSS_MAX_HEIGHT] || v[CSS_MAX_HEIGHT]==TB_CSS_AUTO;
}

static int clean_unmargined_edges(const unsigned *v)
{
    return v[CSS_BORDER_WIDTH]<=1 &&
           v[CSS_OVERFLOW_X]<=1 && v[CSS_OVERFLOW_Y]<=1 && v[CSS_FLOAT]<=TB_FLOAT_NONE && !tb_css_out_of_flow(v[CSS_POSITION]) &&
           uncapped_height(v);
}
static int clean_block_edges(const unsigned *v)
{
    return v[CSS_MT]<=1 && v[CSS_MB]<=1 && clean_unmargined_edges(v);
}
static int clean_height_box(const unsigned *v)
{
    return v[CSS_PT]<=1 && v[CSS_PB]<=1 && clean_block_edges(v);
}

static int grid_item(const unsigned *v)
{
    return v[CSS_GRID_ITEM] || v[CSS_GRID_ROW_START] || v[CSS_GRID_ROW_END] || v[CSS_GRID_COLUMN_START] || v[CSS_GRID_COLUMN_END];
}

static int attach_media_peer(TbArticle *o,TbPaintGrid *outer,unsigned child_start,const TbPaintItem *peer)
{
    if(peer->end<peer->begin+2u || o->len-outer->end>TB_FLEX_PACK_UNITS)return 0;
    unsigned band=o->bands;
    while(band && o->band[band-1].offset>=peer->end)--band;
    if(!band || o->band[band-1].offset!=peer->begin)return 0;
    for(unsigned i=o->count;i && o->mark[i-1].offset>=peer->begin;--i)
        if(o->mark[i-1].offset<peer->end && o->mark[i-1].kind!=TB_ART_LINK)return 0;
    for(TbPaintGrid *child=outer+1;child<o->paint_grid+o->paint_grids;++child){
        if(child->box!=outer->tail_box || child->at!=child_start)continue;
        unsigned child_end=outer->tail_right?o->len:peer->begin;
        if(child->mode!=TB_PAINT_GRID_MEDIA || child->n!=3 || child->tail_box ||
           child->surface || child->end!=child_end)return 0;
        unsigned index=child->n++;
        if(outer->tail_right){
            memmove(child->item+1,child->item,index*sizeof(*child->item));
            index=0;
        }
        child->item[index]=*peer;
        child->item[index].row=3; /* Reserve the unused column in the slot encoding. */
        child->tail_peer=outer->tail_right?TB_GRID_PEER_FIRST:TB_GRID_PEER_LAST;
        child->at=outer->end;
        child->end=(unsigned short)o->len;
        return 1;
    }
    return 0;
}

static void finish_paint_grid(TbArticle *o,const Frame *f,unsigned limit)
{
    TbPaintGrid *p=o->paint_grid+f->paint_grid-1;
    int natural=!p->height,media=p->mode==TB_PAINT_GRID_MEDIA;
    if(p->tail_box){
        if(p->n==255 || o->truncated)p->n=0;
        if(p->n==4){
            const TbPaintItem *peer=p->item+3;
            p->n=3;
            if(p->tail_right){
                if(peer->begin!=p->end || !attach_media_peer(o,p,peer->end,peer))p->tail_box=0;
            }else if(peer->end==limit)attach_media_peer(o,p,p->end,peer);
        }
        if(p->end==limit)p->tail_box=0;
        return;
    }
    unsigned marks=o->count;
    if(limit<o->len)while(marks && o->mark[marks-1].offset>=limit)--marks;
    if(p->mode==TB_PAINT_GRID_REPEAT_ROWS){
        if(o->truncated || limit!=p->at || marks!=p->marks || p->n>TB_PAINT_GRID_CELLS)p->n=0;
        p->marks=(unsigned short)(f->margin_top|(f->margin_bottom<<8));
        p->end=p->at;
        return;
    }
    int alternate=p->mode==TB_PAINT_GRID_REPEAT && (p->track[1]&TB_PAINT_REPEAT_FLEX) && f->pair;
    /* Keep the existing text grid when the elastic paint candidate needs
     * source rows or when a nested pair has already used a later slot. */
    if(alternate && (limit!=p->at || f->pair!=o->pairs)){p->n=0;return;}
    if(p->n>(natural?TB_PAINT_GRID_CELLS:p->rows) || o->truncated){p->n=0;return;}
    unsigned end=p->at;
    if(limit!=p->at){
        if(p->mode==TB_PAINT_GRID_REPEAT){
            /* These candidates have explicit paint height or outer margins. */
            if(f->margin_top || f->margin_bottom){p->n=0;return;}
            for(unsigned i=0;i<p->n;++i)if(p->item[i].margin_bottom){p->n=0;return;}
        }
        if(limit-p->at>TB_FLEX_PACK_UNITS){p->n=0;return;}
        for(unsigned i=0;i<p->n;++i){
            const TbPaintItem *item=p->item+i;
            if(item->begin!=end){p->n=0;return;}
            if(item->end==end){
                if(p->mode==TB_PAINT_GRID_SINGLE){p->n=0;return;}
                continue;
            }
            if((!natural && item->zero) || item->end<end+2 || (!media && item->end==end+2) || o->text[item->end-1]!='\n' ||
               (!natural && memchr(o->text+end,'\n',item->end-end-1))){p->n=0;return;}
            end=item->end;
        }
        if(end!=limit){p->n=0;return;}
        unsigned j=o->bands;
        if(limit<o->len)while(j && o->band[j-1].offset>=limit)--j;
        for(unsigned i=p->n;i;--i){
            const TbPaintItem *item=p->item+i-1;
            if(item->begin!=item->end && (!j || o->band[--j].offset!=item->begin)){p->n=0;return;}
        }
        if(j && o->band[j-1].offset>=p->at){p->n=0;return;}
        unsigned image=0;
        for(unsigned i=p->marks;i<marks;++i){
            if(o->mark[i].kind==TB_ART_LINK)continue;
            if(!media || image || o->mark[i].kind!=TB_ART_IMAGE){p->n=0;return;}
            image=i+1;
        }
        if(media){
            if(!image || p->n<3){p->n=0;return;}
            unsigned image_col=p->track[0]?1:2,occupied=0;
            const TbArticleMark *mark=o->mark+image-1;
            for(unsigned i=0;i<p->n;++i){
                const TbPaintItem *item=p->item+i;
                if(!item->row && !item->zero)continue; /* Fully auto, after the named areas. */
                unsigned col=item->zero&3u,row=item->row&3u;
                if(!col || col>2 || !row || row>2 || (item->zero&12u)){p->n=0;return;}
                if(col==image_col){
                    if(row!=1 || (item->row&12u)!=4 || item->begin!=mark->offset ||
                       item->end!=mark->alt_end+2u || item->width || item->height){p->n=0;return;}
                }else if(item->row&12u){p->n=0;return;}
                unsigned bit=1u<<((row-1u)*2u+col-1u);
                if(occupied&bit){p->n=0;return;}
                occupied|=bit;
            }
            /* The image owns both rows in its column. The other two named
             * cells must be present before we can place the remaining items. */
            if(occupied!=(15u^(1u<<(image_col+1u)))){p->n=0;return;}
            p->marks=(unsigned short)image;
        }
    }else if(p->marks!=marks || (natural && p->mode!=TB_PAINT_GRID_REPEAT)){p->n=0;return;}
    unsigned used=0;
    if(p->mode==TB_PAINT_GRID_REPEAT){
        if(end==p->at){
            int colored=p->surface!=0,has_height=0,has_overlay=0;
            for(unsigned i=0;i<p->n;++i){
                if(!p->item[i].margin_bottom){p->n=0;return;}
                has_height|=p->item[i].margin_bottom==TB_REPEAT_PAINT_HEIGHT;
                has_overlay|=p->item[i].margin_bottom==TB_REPEAT_PAINT_OVERLAY;
                colored|=p->item[i].surface!=0;
            }
            if(!has_height || !colored || (has_overlay && (p->track[1]&TB_PAINT_REPEAT_STACKING))){p->n=0;return;}
            if(alternate)--o->pairs;
            p->marks=(unsigned short)(f->margin_top|(f->margin_bottom<<8));
        }
        p->end=(unsigned short)end;
        return; /* Resolve placement once the actual content width is known. */
    }
    if(p->mode==TB_PAINT_GRID_SINGLE){
        for(unsigned i=0;i<p->n;++i){
            unsigned row=p->item[i].row;
            if(!row)continue;
            unsigned bit=1u<<(row-1);
            if(used&bit){p->n=0;return;}
            used|=bit;
        }
        if(!used){p->n=0;return;}
        unsigned next=1;
        for(unsigned i=0;i<p->n;++i){
            TbPaintItem *item=p->item+i;
            if(!item->row){
                while(used&(1u<<(next-1)))++next;
                if(next>TB_PAINT_GRID_CELLS){p->n=0;return;}
                used|=1u<<(next-1);
                item->row=(unsigned char)next++;
            }
            if(item->row>p->rows)p->rows=item->row;
        }
        p->end=(unsigned short)end;
        return;
    }
    if(natural){
        /* The slot encoding has three columns. Occupy the unused column
         * in each row so the existing sparse cursor handles media's two. */
        if(media)used=(1u<<2)|(1u<<5)|(1u<<8);
        unsigned char pending[TB_PAINT_GRID_CELLS]={0};
        unsigned locked_rows=0;
        /* Reserve definite rectangles before either auto-placement phase. */
        for(unsigned i=0;i<p->n;++i){
            TbPaintItem *item=p->item+i;
            unsigned col=item->zero&3u,row=item->row&3u;
            item->zero=(unsigned char)((item->row&12u)|(item->zero>>2));
            item->row=0;
            if(!row || !col){pending[i]=(unsigned char)(row*4u+col);locked_rows|=row;continue;}
            unsigned slot=(row-1u)*3u+col,mask=tb_grid_occupancy(slot,item->zero);
            if(!mask || (used&mask)){p->n=0;return;}
            used|=mask;item->row=(unsigned char)slot;
        }
        if(locked_rows){
            /* Each fixed starting row has its own sparse column cursor. */
            unsigned char column[TB_PAINT_GRID_ROWS]={0};
            for(unsigned i=0;i<p->n;++i){
                unsigned row=pending[i]>>2;
                if(!row)continue;
                TbPaintItem *item=p->item+i;
                unsigned start=(row-1u)*3u+1u,at=column[row-1u],mask=0;
                for(;at<3;++at){
                    mask=tb_grid_occupancy(start+at,item->zero);
                    if(mask && !(mask&used))break;
                }
                if(at==3){p->n=0;return;}
                used|=mask;item->row=(unsigned char)(start+at);
                column[row-1u]=(unsigned char)(at+1u+(item->zero&3u));
            }
        }
        unsigned next=1;
        for(unsigned i=0;i<p->n;++i){
            TbPaintItem *item=p->item+i;
            if(!item->row){
                unsigned mask=0,col=pending[i],step=1;
                if(col){
                    unsigned previous=(next-1u)%3u+1u;
                    next=next-previous+col+(col<previous?3u:0u);
                    step=3;
                }
                for(;next<=3*TB_PAINT_GRID_ROWS;next+=step){
                    mask=tb_grid_occupancy(next,item->zero);
                    if(mask && !(used&mask))break;
                }
                if(next>3*TB_PAINT_GRID_ROWS){p->n=0;return;}
                /* The next fixed column compares with the start, not the end. */
                used|=mask;item->row=(unsigned char)next;
            }
            if(media)continue;
            unsigned col=(item->row-1u)%3u,extra=item->zero&3u;
            unsigned width=extra*p->width,automatic=0;
            for(unsigned k=0;k<=extra;++k){width+=p->track[col+k];automatic|=!p->track[col+k];}
            if(!automatic && (item->width&255u)+(item->width>>8)+32u>width){p->n=0;return;}
        }
        p->end=(unsigned short)end;
        return;
    }
    for(unsigned i=0;i<p->n;++i){
        unsigned row=p->item[i].row;
        if(!row)continue;
        if(row>p->rows || (used&(1u<<(row-1)))){p->n=0;return;}
        used|=1u<<(row-1);
    }
    unsigned next=1;
    for(unsigned i=0;i<p->n;++i){
        TbPaintItem *item=p->item+i;
        if(!item->row){
            while(used&(1u<<(next-1)))++next;
            used|=1u<<(next-1);
            item->row=(unsigned char)next++;
        }
        if(item->height>p->track[item->row-1] || item->width>p->width){p->n=0;return;}
    }
    p->end=(unsigned short)end;
}

static void close_paint_item(TbArticle *o,const Frame *f)
{
    TbPaintGrid *p=o->paint_grid+f->paint_scope-1;
    if(p->n<255)p->item[f->paint_item-1].end=(unsigned short)o->len;
}

static int viewport_flex_item(const unsigned *v,unsigned preceding)
{
    unsigned grow=v[CSS_GROW],basis=v[CSS_FLEX_BASIS];
    /* The owner has only a min-height. The shorthand's zero percentage
     * basis is indefinite there and uses content, just like auto sizing. */
    return (preceding==2?grow>1 && grow<=TB_CSS_FLEX_MAX_FACTOR+1u:grow<=1) &&
           (!basis || basis==TB_CSS_AUTO || basis==TB_CSS_PERCENT) &&
           v[CSS_MT]<=1 && v[CSS_MB]<=1 && uncapped_height(v) &&
           v[CSS_OVERFLOW_X]<=1 && v[CSS_OVERFLOW_Y]<=1;
}

static void finish_viewport_rows(TbArticle *o,const Frame *f,unsigned *viewport_end)
{
    if(f->viewport_rows==4 && f->track_tail && last_text(o)>=f->track_tail){
        o->viewport_tail=f->track_tail;
        o->viewport_surface=f->viewport_surface;
        *viewport_end=o->len;
    }
}

static void close_frames(TbArticle *o,Frame *stack,unsigned *depth,unsigned first,int *space,unsigned last_picture,unsigned *viewport_end)
{
    while(*depth>=first){Frame *f=&stack[(*depth)--];
        if(f->image_track)finish_image_track(o,f);
        if(f->viewport_rows)finish_viewport_rows(o,f,viewport_end);
        if(f->paint_grid){
            finish_paint_grid(o,f,o->len);
            const TbPaintGrid *grid=o->paint_grid+f->paint_grid-1;
            if(f->paint_grid==o->paint_grids && !grid->n &&
               (grid->mode==TB_PAINT_GRID_MEDIA || grid->mode==TB_PAINT_GRID_SINGLE || grid->mode==TB_PAINT_GRID_REPEAT_ROWS || (grid->mode==TB_PAINT_GRID_REPEAT &&
                (grid->track[1]&TB_PAINT_REPEAT_FLEX))))--o->paint_grids;
        }
        if(f->row && ci(f->tag,"tr"))finish_table_row(o,f->row);
        if(f->multi && !f->hidden && f->multi_role!=MULTI_ITEM){
            TbMulticol *m=o->multi+f->multi-1;
            if(f->multi_role!=MULTI_WRAPPER)m->end=(unsigned short)o->len;
            if(f->multi_role!=MULTI_LIST)m->state|=MULTI_DONE;
        }
        if(f->active && !f->hidden && (f->style&BLOCK)){
            finish_block_margin(o,f,last_picture);
            if(f->cell!=*depth+1)
                block_lines(o,f->cell?stack+f->cell:NULL,(f->style&AFTER)?2:1);
            *space=0;
        }
        if(f->paint_item)close_paint_item(o,f);
        if(o->figures){
            TbFloatFigure *figure=o->figure+o->figures-1;
            if(!figure->after && *depth==figure->scope)
                figure->after=(unsigned short)o->len;
            else if(figure->after && !figure->limit && *depth<figure->scope)
                figure->limit=(unsigned short)o->len;
        }
    }
}
/* Find the peer in the nearest table only; nested tables cannot close outer cells. */
static unsigned table_peer(Frame *stack,unsigned depth,const char *tag)
{
    int cell=!strcmp(tag,"td") || !strcmp(tag,"th"),row=!strcmp(tag,"tr");
    if(!cell && !row && strcmp(tag,"tbody") && strcmp(tag,"thead") && strcmp(tag,"tfoot"))return 0;
    unsigned first=0;
    for(;depth;--depth){Span t=stack[depth].tag;
        if(ci(t,"table"))return first;
        if(ci(t,"td") || ci(t,"th")){first=depth;continue;}
        if(ci(t,"tr")){if(cell)return first;first=depth;continue;}
        if(ci(t,"tbody") || ci(t,"thead") || ci(t,"tfoot")){if(cell || row)return first;first=depth;}
    }
    return 0;
}
static int copy_attr(char *out,size_t cap,Span v);
static int media_attr_matches(Span v,unsigned width)
{
    if (!v.n) return 1;
    if (!memchr(v.p,'&',v.n)) return tb_css_media_matches(v.p,v.n,width);
    char decoded[512];
    return copy_attr(decoded,sizeof(decoded),v) &&
           tb_css_media_matches(decoded,strlen(decoded),width);
}
static int stylesheet_applies(const Attr *att,unsigned width)
{
    return (!att->type.n || ci(att->type,"text/css")) && media_attr_matches(att->media,width);
}
static int linked_style(const Attr *att,unsigned width)
{
    return !att->skip_sheet && att->href.n && ci(att->rel,"stylesheet") &&
           stylesheet_applies(att,width);
}
/* Without a loader or head sheet, keep the cheap path for plain fragments.
 * This only asks if a literal style tag might occur; the bounded scan checks
 * actual tag, template, comment and raw-text boundaries. */
static int may_have_body_style(const char *p)
{
    while((p=strchr(p,'<'))!=NULL){
        ++p;
        if((*p=='s' || *p=='S') && !_strnicmp(p,"style",5) &&
           (p[5]=='>' || p[5]=='/' || isspace((unsigned char)p[5])))return 1;
    }
    return 0;
}
static void mark_limited(TbArticle *o,unsigned kind,Span val,size_t budget)
{
    if(o->truncated || !val.n || o->count==TB_ART_MARKS)return;
    size_t room=sizeof(o->refs)-o->ref_used;
    if(room>TB_ADDRESS_LIMIT+1)room=TB_ADDRESS_LIMIT+1;
    if(room>budget)room=budget;
    char *dest=o->refs+o->ref_used;
    if(!room || !copy_attr(dest,room,val))return;
    o->mark[o->count++]=(TbArticleMark){.offset=o->len,.kind=kind,.value=dest};
    o->ref_used+=(unsigned)strlen(dest)+1;
}
static void mark(TbArticle *o,unsigned kind,Span val)
{ mark_limited(o,kind,val,TB_ADDRESS_LIMIT+1); }
enum { NAV_LINK_BYTES=16*1024 };
/* A replacement label is plain text, not markup. Decode and fold its
 * whitespace once, making the reserved row start stable for either outcome.
 * Bound presentation text without cutting an entity or UTF-8 codepoint. */
static unsigned compact_label(char *label,unsigned capacity,Span v)
{
    unsigned used=0;int pending=0;
    for(size_t i=0;i<v.n;){
        unsigned char entity[TB_ENTITY_UTF8_MAX];unsigned n=1;
        const char *p=v.p+i;size_t take=(*p=='&')?tb_html_entity(p,v.n-i,entity,&n):0;
        if(take)p=(const char *)entity;
        else{
            n=1;while(i+n<v.n && n<4 && ((unsigned char)p[n]&0xc0)==0x80)++n;
            take=n;
        }
        i+=take;
        if((n==1 && (*p==' ' || *p=='\t' || *p=='\r' || *p=='\n' || *p=='\f')) || (n==2 && (unsigned char)p[0]==0xc2 && (unsigned char)p[1]==0xa0)){
            pending=used!=0;continue;
        }
        if(n+(unsigned)pending>capacity-used)break;
        if(pending)label[used++]=' ';
        pending=0;memcpy(label+used,p,n);used+=n;
    }
    return used;
}
/* Only direct text containing a BMP private-use glyph and simple separators
 * qualifies. Leave nested markup and visible words to the normal parser. */
static const char *icon_text_end(const char *p,const char *tag,size_t tag_length)
{
    unsigned budget=128,icons=0;
    while(budget && *p && *p!='<'){
        if(html_space(*p) || *p=='/'){++p;--budget;continue;}
        unsigned char decoded[TB_ENTITY_UTF8_MAX];unsigned n=3;
        const unsigned char *glyph=(const unsigned char *)p;
        size_t take=3;
        if(*p=='&'){
            take=tb_html_entity(p,budget,decoded,&n);
            if(!take)return NULL;
            glyph=decoded;
        }else if(budget<3 || (glyph[0]!=0xee && glyph[0]!=0xef) || !glyph[1] || !glyph[2])return NULL;
        if(n==1 && (html_space((char)glyph[0]) || glyph[0]=='/')){
            p+=take;budget-=(unsigned)take;continue;
        }
        if(n!=3 || (glyph[0]!=0xee && (glyph[0]!=0xef || glyph[1]>=0xa4)) ||
           (glyph[1]&0xc0)!=0x80 || (glyph[2]&0xc0)!=0x80)return NULL;
        ++icons;p+=take;budget-=(unsigned)take;
    }
    return icons && p[0]=='<' && p[1]=='/' && !_strnicmp(p+2,tag,tag_length) &&
        p[2+tag_length]=='>'?p:NULL;
}
static void image_alt(TbArticle *o,Frame f,Span v)
{
    if(!v.n)return;
    char label[512];unsigned used=compact_label(label,sizeof(label),v);
    /* Reserve the line ending even if this is the last available row. */
    unsigned room=o->text_limit-o->len;
    if(room<2)return;
    if(used>room-2){used=room-2;while(used && ((unsigned char)label[used]&0xc0)==0x80)--used;}
    text_run(o,f,label,used);
}
static int empty(const char *t)
{
    static const char *const names[]={"area","base","br","col","embed","hr","img","input","link","meta","param","source","track","wbr"};
    for(size_t i=0;i<N(names);++i) if(!strcmp(t,names[i])) return 1;
    return 0;
}
/* Shared bounded tag scanner. A zero tag denotes a comment/declaration. */
static int read_tag(const char **cursor,char tag[48],int *closing,const char **attrs_at,const char **attrs_end)
{
    const char *p=*cursor,*start,*a,*end;char quote=0;tag[0]=0;
    if(!strncmp(p,"<!--",4)) {const char *q=strstr(p+4,"-->");if(!q) return 0;*cursor=q+3;return 1;}
    *closing=p[1]=='/'; start=p+1+*closing;a=start;
    while(*a && !isspace((unsigned char)*a) && *a!='>' && *a!='/') ++a;
    for(end=a;*end;++end) {if(quote) {if(*end==quote) quote=0;} else if(*end=='\''||*end=='"') quote=*end;else if(*end=='>') break;}
    if(!*end) return 0;
    *cursor=end+1;*attrs_at=a;*attrs_end=end;
    if(*start=='!'||*start=='?'||a==start) return 1;
    size_t tn=(size_t)(a-start);if(tn>=48) return 0;
    for(size_t j=0;j<tn;++j) tag[j]=(char)tolower((unsigned char)start[j]);
    tag[tn]=0;return 1;
}
/* Keep the optional form probe bounded without adding checks to ordinary HTML scanning. */
static int reader_query_tag_fits(const char *token,size_t remaining)
{
    size_t i=1;
    if(i==remaining || !token[i])return 0;
    if(token[i]=='/')++i;
    for(;i<remaining && token[i] && !isspace((unsigned char)token[i]);++i){
        if(token[i]=='>' || token[i]=='/')break;
        if(token[i]=='\'' || token[i]=='"' || token[i]=='<')return 0;
    }
    char quote=0;
    for(;i<remaining && token[i];++i){
        char c=token[i];
        if(quote){if(c==quote)quote=0;}
        else if(c=='\'' || c=='"')quote=c;
        else if(c=='>')return 1;
        else if(c=='<')return 0;
    }
    return 0;
}

typedef struct {
    const char *input,*submit_input;
    Span name,initial;
    struct { Span name,value; } fixed[TB_SEARCH_FIXED_COUNT];
    unsigned fields,before_query;
} ReaderQuery;

static int raw_text(const char *tag);

/* Inspect the whole form before associating its controls with a GET. */
static int reader_query_field(const char *p,ReaderQuery *query,const char **after)
{
    const char *start=p;
    unsigned submits=0,tags=0,templates=0,foreign=0;
    while((size_t)(p-start)<8192 && tags<64){
        while((size_t)(p-start)<8192 && *p && *p!='<')++p;
        if((size_t)(p-start)>=8192 || !*p)return 0;
        const char *token=p,*a,*end;
        size_t remaining=8192-(size_t)(p-start);
        ++tags;
        if(remaining>=4 && !strncmp(token,"<!--",4)){
            size_t i=4;
            while(i+2<remaining && token[i] && strncmp(token+i,"-->",3))++i;
            if(i+2>=remaining || !token[i])return 0;
            p=token+i+3;
            continue;
        }
        char tag[48];int closing;
        if(!reader_query_tag_fits(token,remaining) || !read_tag(&p,tag,&closing,&a,&end) || !tag[0])return 0;
        if(!strcmp(tag,"svg") || !strcmp(tag,"math")){
            if(closing){if(!foreign)return 0;--foreign;}
            else if(end==a || end[-1]!='/')++foreign;
            continue;
        }
        if(!strcmp(tag,"template")){
            if(foreign)return 0;
            if(closing){if(!templates)return 0;--templates;}
            else ++templates;
            continue;
        }
        if(templates){
            /* Raw text can contain closing-tag spellings. Leave those forms read-only. */
            if(!closing && (raw_text(tag) || !strcmp(tag,"xmp") || !strcmp(tag,"iframe") ||
               !strcmp(tag,"noembed") || !strcmp(tag,"noframes") || !strcmp(tag,"noscript") ||
               !strcmp(tag,"plaintext")))return 0;
            continue;
        }
        if(!strcmp(tag,"form")){
            if(!closing || foreign || !query->input)return 0;
            if(after)*after=p;
            return 1;
        }
        if(!strcmp(tag,"input") || !strcmp(tag,"button")){
            if(closing)continue;
            FormAttrs field={0};
            Attr t=attrs(a,end,&field,NULL,NULL,OPEN_SOURCE);
            if(field.override || field.external || foreign)return 0;
            int input=!strcmp(tag,"input");
            int fixed=input && (ci(t.type,"hidden") || (field.hidden && (!t.type.n || ci(t.type,"text"))));
            if(fixed){
                /* Visibility does not remove a named text field from a GET.
                 * The reader keeps its initial value without exposing it. */
                if(field.disabled || !field.name.n)continue;
            }else if(field.disabled || t.hidden || t.css.n)return 0;
            if(!fixed && input && (ci(t.type,"search") || ((!t.type.n || ci(t.type,"text")) && ci(field.name,"q")))){
                if(query->input || !field.name.n || field.name.n>=40 || field.value.n>=TB_SEARCH_INITIAL)return 0;
                query->input=token;
                query->name=field.name;
                query->initial=field.value;
            }else{
                if(!fixed){
                    if(!ci(t.type,"submit") && (input || t.type.n))return 0;
                    if(++submits>1)return 0;
                    if(input)query->submit_input=token;
                    if(!field.name.n)continue;
                    if(!field.value.p)return 0;
                }
                if(query->fields==TB_SEARCH_FIXED_COUNT || field.name.n>=40 || field.value.n>=128)return 0;
                query->fixed[query->fields].name=field.name;
                query->fixed[query->fields++].value=field.value;
                if(!query->input)++query->before_query;
            }
        }else if(!strcmp(tag,"select") || !strcmp(tag,"textarea") ||
                 !strcmp(tag,"script") || !strcmp(tag,"style") || !strcmp(tag,"object") ||
                 !strcmp(tag,"fieldset") || !strcmp(tag,"iframe") || !strcmp(tag,"noscript"))return 0;
    }
    return 0;
}

static unsigned reader_query_mark(TbArticle *o,Span action,const ReaderQuery *query)
{
    if(o->count==TB_ART_MARKS)return 0;
    char *data=o->refs+o->ref_used;
    size_t room=sizeof(o->refs)-o->ref_used;
    if(!room)return 0;
    /* Query position, action/name/initial strings, then ordered parameter
     * pairs. An empty name terminates the list. */
    *data=(char)('0'+query->before_query);
    size_t used=1;
    Span fields[]={action,query->name,query->initial};
    for(unsigned i=0;i<N(fields);++i){
        if(used>=room || !copy_attr(data+used,room-used,fields[i]))return 0;
        used+=strlen(data+used)+1;
    }
    const size_t fixed_start=used;
    for(unsigned i=0;i<query->fields;++i){
        char name[40],value[128];
        if(!copy_attr(name,sizeof(name),query->fixed[i].name) || !name[0] ||
           !_stricmp(name,"_charset_") || strpbrk(name,"\r\n") ||
           !copy_attr(value,sizeof(value),query->fixed[i].value) || strpbrk(value,"\r\n"))return 0;
        size_t names=strlen(name)+1,values=strlen(value)+1,bytes=names+values;
        if(bytes>room-used || bytes>TB_SEARCH_FIXED_BYTES-(used-fixed_start))return 0;
        memcpy(data+used,name,names);
        memcpy(data+used+names,value,values);
        used+=bytes;
    }
    if(used==room)return 0;
    data[used++]=0;
    o->ref_used+=(unsigned)used;
    o->mark[o->count++]=(TbArticleMark){.offset=o->len,.kind=TB_ART_SEARCH,.value=data};
    return o->count;
}

/* Probe only a short list of plain options. Complex lists fall back to source order. */
static const char *select_label(const char *p,Span *label,TbHome *home)
{
    const char *start=p;
    Span first={0},selected={0};
    FormAttrs option={0};
    int in_option=0,in_group=0,group_disabled=0,eligible=0;
    unsigned options=0;
    while((size_t)(p-start)<8192 && *p){
        const char *chunk=p;
        while((size_t)(p-start)<8192 && *p && *p!='<')++p;
        if((size_t)(p-start)==8192 || !*p)return NULL;
        if(in_option){
            Span candidate=option.label.n?option.label:(Span){chunk,(size_t)(p-chunk)};
            if(option.selected)selected=candidate;
            if(eligible && !first.p)first=candidate;
            if(home){
                if(!eligible || !option.value.p || home->options==TB_HOME_OPTIONS)return NULL;
                unsigned i=home->options;
                unsigned used=compact_label(home->option[i].label,sizeof(home->option[i].label)-1,candidate);
                if(!used || !copy_attr(home->option[i].value,sizeof(home->option[i].value),option.value))return NULL;
                home->option[i].label[used]=0;
                if(option.selected)home->selected=i;
                ++home->options;
            }
            in_option=0;
        }else{
            while(chunk<p && html_space(*chunk))++chunk;
            if(chunk!=p)return NULL;
        }
        const char *token=p,*q=p+1,*a,*end;
        char quote=0,tag[48];int closing;
        if((size_t)(q-start)==8192 || !*q || *q=='!' || *q=='?')return NULL;
        /* Check that the shared tag reader can finish within this probe. */
        for(;(size_t)(q-start)<8192 && *q;++q){
            if(quote){if(*q==quote)quote=0;}
            else if(*q=='\'' || *q=='"')quote=*q;
            else if(*q=='>')break;
            else if(*q=='<')return NULL;
        }
        if((size_t)(q-start)==8192 || !*q || !read_tag(&p,tag,&closing,&a,&end))return NULL;
        if(closing && !strcmp(tag,"select")){
            *label=selected.p?selected:first;
            return token;
        }
        int group=!strcmp(tag,"optgroup");
        if(home && group)return NULL;
        if(!group && strcmp(tag,"option"))return NULL;
        if(closing){
            if(group){in_group=group_disabled=0;}
            continue;
        }
        FormAttrs field={0};
        Attr att=attrs(a,end,&field,NULL,NULL,OPEN_SOURCE);
        if(att.css.n || att.id.n || (home && field.external) || (end>a && end[-1]=='/'))return NULL;
        if(group){in_group=1;group_disabled=field.disabled || att.hidden;}
        else{
            if(++options>64)return NULL;
            option=field;in_option=1;
            eligible=!field.disabled && !att.hidden && !(in_group && group_disabled);
        }
    }
    return NULL;
}
#ifdef TB_NETWORK_VIDEO
static Span trim_media_type(Span type)
{
    while(type.n && isspace((unsigned char)*type.p)){++type.p;--type.n;}
    while(type.n && isspace((unsigned char)type.p[type.n-1]))--type.n;
    return type;
}

static int avc1_codec(Span codec)
{
    if(codec.n!=11 || !ci((Span){codec.p,5},"avc1."))return 0;
    for(size_t i=5;i<codec.n;++i)if(!isxdigit((unsigned char)codec.p[i]))return 0;
    return 1;
}

static int video_type_supported(Span type)
{
    if(!type.n)return 1;
    char decoded[96];
    if(memchr(type.p,'&',type.n)){
        if(!copy_attr(decoded,sizeof(decoded),type))return 0;
        type=(Span){decoded,strlen(decoded)};
    }
    const char *parameter=memchr(type.p,';',type.n);
    if(!parameter)return ci(trim_media_type(type),"video/mp4");
    if(!ci(trim_media_type((Span){type.p,(size_t)(parameter-type.p)}),"video/mp4"))return 0;
    const char *end=type.p+type.n;
    ++parameter;
    const char *equals=memchr(parameter,'=',(size_t)(end-parameter));
    if(!equals || !ci(trim_media_type((Span){parameter,(size_t)(equals-parameter)}),"codecs"))return 0;
    Span codecs=trim_media_type((Span){equals+1,(size_t)(end-equals-1)});
    if(codecs.n>=2 && codecs.p[0]=='"' && codecs.p[codecs.n-1]=='"'){
        ++codecs.p;codecs.n-=2;
    }
    const char *comma=memchr(codecs.p,',',codecs.n);
    Span first=trim_media_type((Span){codecs.p,comma?(size_t)(comma-codecs.p):codecs.n});
    if(!comma)return avc1_codec(first);
    Span second=trim_media_type((Span){comma+1,(size_t)(codecs.p+codecs.n-comma-1)});
    return (avc1_codec(first) && ci(second,"mp4a.40.2")) ||
           (ci(first,"mp4a.40.2") && avc1_codec(second));
}

/* Only the leading direct source list participates. Preserve author order so
 * the response policy can select one URL before a click, without probing it. */
static void video_sources(TbArticle *o,const char *p,unsigned width,unsigned links)
{
    enum { SOURCE_LIMIT=8, TOKEN_LIMIT=24 };
    unsigned sources=0,first=o->count;
    for(unsigned token=0;token<TOKEN_LIMIT && sources<SOURCE_LIMIT &&
        links+o->count-first<TB_ART_MARKS-64;++token){
        while(isspace((unsigned char)*p))++p;
        char tag[48];int closing;const char *a,*end;
        if(*p!='<' || !read_tag(&p,tag,&closing,&a,&end) || closing)break;
        if(!tag[0])continue;
        if(strcmp(tag,"source"))break;
        ++sources;
        Attr source=attrs(a,end,NULL,NULL,NULL,OPEN_SOURCE);
        if(source.src.n && video_type_supported(source.type) && media_attr_matches(source.media,width))
            mark(o,o->count==first?TB_ART_VIDEO_CANDIDATE:TB_ART_VIDEO_ALTERNATE,source.src);
    }
}
#endif

static const char *raw_end(const char *q,const char *tag,size_t tn)
{
    while((q=strchr(q,'<'))!=NULL) {
        if(q[1]=='/' && !_strnicmp(q+2,tag,tn) && (q[2+tn]=='>' || isspace((unsigned char)q[2+tn]))) return q;
        ++q;
    }return NULL;
}
int tb_article_read(unsigned profile,const char *p,TbArticle *o)
{
    return tb_article_resources(profile,p,o,NULL,NULL,TB_VIEWPORT_WIDTH);
}
/* Only boxes shared by every visible item may narrow the whole EDIT. A
 * later visible sibling pops the shared prefix; empty/hidden siblings do not. */
static void column_content(TbArticle *o,unsigned depth,int *seen)
{
    if(!*seen || depth<o->columns)o->columns=depth;
    *seen=1;
}
#define BOX_CACHE_SIZE 128u

/* Only ordinary geometry is entered in the cache. Layout items that can
 * acquire their own coordinates keep distinct IDs. A collision costs a slot,
 * and the exact parent and geometry check protects every hit. */
static void band_box(TbArticle *o,Frame *f,TbColumn b,int unique,unsigned short *cache)
{
    if(o->band_overflow)return;
    unsigned short *entry=NULL;
    if(!unique){
        unsigned hash=f->box*33u+b.width*17u+b.max_width*23u+b.ml*37u+b.mr*41u+
                      b.pl*43u+b.pr*47u+b.border_box;
        entry=cache+((hash^(hash>>7))&(BOX_CACHE_SIZE-1u));
        unsigned id=*entry;
        if(id && o->box[id-1].parent==f->box && !memcmp(&o->box[id-1].value,&b,sizeof(b))){
            f->box=id;
            return;
        }
    }
    if(o->boxes==TB_ART_BOXES){o->band_overflow=1;return;}
    o->box[o->boxes]=(TbBox){(unsigned short)f->box,b};
    f->box=++o->boxes;
    if(entry)*entry=(unsigned short)f->box;
}
static void band_content(TbArticle *o,const Frame *f)
{
    if(o->band_overflow || o->truncated)return;
    unsigned font=f->font_px?f->font_px:TB_READER_FONT_SIZE;
    unsigned leading=f->line_height;
    if(leading>=TB_CSS_LINE_RATIO)leading=((leading-TB_CSS_LINE_RATIO)*font+50u)/100u;
    if(leading>TB_READER_ROW_MAX)leading=TB_READER_ROW_MAX;
    if(o->bands){
        const TbBand *last=o->band+o->bands-1;
        if(last->box==f->box && last->align==f->align && last->font_size==font && last->line_height==leading &&
           last->surface==f->surface && last->tab_size==f->tab_size){
            if(o->bands==TB_ART_BANDS)return;
            if(f->track_cut!=o->len+1u){
                const TbPaintGrid *paint=o->paint_grids?o->paint_grid+o->paint_grids-1:NULL;
                if(!paint || paint->end!=o->len || paint->end==paint->at)return;
            }
        }
    }
    if(o->bands==TB_ART_BANDS){o->band_overflow=1;return;}
    /* Opening a styled wrapper need not emit text. Replace an empty band
     * when its first child starts at the same source offset. */
    unsigned off=o->bands?o->len:0;
    unsigned index=o->bands;
    if(index && o->band[index-1].offset==off)--index;
    else ++o->bands;
    o->band[index]=(TbBand){(unsigned short)off,(unsigned short)f->box,(unsigned short)f->align,
                           (unsigned short)font,(unsigned short)leading,f->surface,f->tab_size};
}
/* Publish no per-item layout bands. Reserve only the first item, possible
 * two/three-column breakpoints, and the first following source row. */
static int multicol_list_box(const TbArticle *o,unsigned child,unsigned parent,int padding)
{
    while(child && child!=parent){
        const TbBox *b=o->box+child-1;
        const TbColumn *v=&b->value;
        if((v->width && v->width!=TB_CSS_AUTO) || (v->max_width && v->max_width!=TB_CSS_AUTO) ||
           v->ml>1 || v->mr>1 || v->pl>(padding?4096u:1u) || v->pr>(padding?4096u:1u))return 0;
        child=b->parent;
    }
    return child==parent;
}
static void multicol_bands(TbArticle *o)
{
    if(o->band_overflow || o->truncated || !o->bands)return;
    for(unsigned k=0;k<o->multicol;++k){
        TbMulticol *m=o->multi+k;
        if(m->state!=(MULTI_HAS_LIST|MULTI_DONE) || m->n<2 || !m->end ||
           !multicol_item_row(o,m->last,m->end) || m->end-m->first>TB_MULTI_BYTES ||
           o->bands+5>TB_ART_BANDS){m->n=0;continue;}
        unsigned half=(m->n+1u)/2u,third=(m->n+2u)/3u;
        /* Boundaries are in increasing row order. Recover at most three
         * cuts from the already validated output, not an array of items. */
        const char *p=o->text+m->first;
        const char *end=o->text+m->end;
        for(unsigned row=1;row<=2*third;++row){
            const char *lf=memchr(p,'\n',(size_t)(end-p));
            if(!lf){m->n=0;break;}
            p=lf+1;
            unsigned at=(unsigned)(p-o->text);
            if(row==half)m->cut2=(unsigned short)at;
            if(row==third)m->cut3[0]=(unsigned short)at;
            if(row==2*third)m->cut3[1]=(unsigned short)at;
        }
        if(!m->n)continue;
        unsigned cuts[]={m->first,m->cut3[0],m->cut2,m->cut3[1],m->end};
        for(unsigned i=0;i<N(cuts);++i){
            unsigned at=cuts[i];if(at>=o->len)continue;
            unsigned b=0;while(b<o->bands && o->band[b].offset<at)++b;
            if(b<o->bands && o->band[b].offset==at)continue;
            if(!b){m->n=0;break;}
            TbBand band=o->band[b-1];band.offset=(unsigned short)at;
            memmove(o->band+b+1,o->band+b,(o->bands-b)*sizeof(*o->band));
            o->band[b]=band;++o->bands;
        }
    }
}

typedef struct {Span src;int external,anonymous;} CssInput;
enum { CSS_IMPORT_DEPTH=4, CSS_IMPORT_EDGES=32, CSS_IMPORT_URL_LIMIT=1024 };
typedef struct {
    TbSheet *sheet;
    TbCssLoad load;
    void *ctx;
    unsigned width,edges,depth;
    const char *active[CSS_IMPORT_DEPTH+1];
    int more;
} CssImports;

static void compile_external(CssImports *state,TbCssSource css,int more);

static void compile_import(void *arg,const char *ref,size_t length,int more)
{
    CssImports *state=arg;
    if(state->edges==CSS_IMPORT_EDGES || state->depth>CSS_IMPORT_DEPTH ||
       length>CSS_IMPORT_URL_LIMIT || state->sheet->count==TB_CSS_RULES || state->sheet->bytes==TB_CSS_BYTES)return;
    ++state->edges; /* Cache hits and cycles cannot multiply the expansion work. */
    char name[CSS_IMPORT_URL_LIMIT+1];
    memcpy(name,ref,length);name[length]=0;
    more|=state->more;
    TbCssSource css=state->load(state->ctx,state->active[state->depth-1],name,0,more);
    if(!css.text || !css.url)return;
    for(unsigned i=0;i<state->depth;++i)if(state->active[i]==css.url)return;
    compile_external(state,css,more);
}

static void compile_external(CssImports *state,TbCssSource css,int more)
{
    int before=state->more;
    state->more=more;
    state->active[state->depth++]=css.url;
    tb_css_sheet_clean(state->sheet,css.text,css.length,state->width,css.url?compile_import:NULL,state);
    --state->depth;
    state->more=before;
}
static void compile_inputs(TbSheet *sheet,const CssInput *inputs,unsigned count,TbCssLoad load,
                           void *ctx,unsigned viewport_width,int passive)
{
    CssImports imports={.sheet=sheet,.load=load,.ctx=ctx,.width=viewport_width};
    unsigned last_external=count;
    while(last_external && !inputs[last_external-1].external)--last_external;
    for(unsigned i=0;i<count && sheet->count<TB_CSS_RULES && sheet->bytes<TB_CSS_BYTES;++i){
        Span src=inputs[i].src;
        if(inputs[i].external){
            char ref[TB_ADDRESS_LIMIT+1];
            if(!passive || !copy_attr(ref,sizeof(ref),src))continue;
            int more=i+1<last_external;
            TbCssSource css=load(ctx,NULL,ref,inputs[i].anonymous,more);
            if(css.text)compile_external(&imports,css,more);
        }else tb_css_sheet(sheet,src.p,src.n,viewport_width);
    }
}

static int control_id(Span id)
{
    if(!id.n || id.n>64)return 0;
    for(size_t i=0;i<id.n;++i){unsigned c=(unsigned char)id.p[i];
        if(c!='_' && c!='-' && c!=':' && c!='.' && !(c>='0' && c<='9') &&
           !(c>='a' && c<='z') && !(c>='A' && c<='Z'))return 0;}
    return 1;
}
static int panel_tag(const char *tag)
{
    return !strcmp(tag,"div") || !strcmp(tag,"section") || !strcmp(tag,"ul") || !strcmp(tag,"ol");
}
/* clear has no effect on a flex item. A trailing, zero-width clearing
 * block without a gap cannot move the two occupied items. */
static int flex_empty_clear(const char *p,const unsigned *style)
{
    if(style[CSS_CLEAR]<=TB_FLOAT_NONE)return 0;
    for(unsigned i=0;i<CSS_PROPS;++i)
        if(style[i] && i!=CSS_CLEAR && i!=CSS_ORDER &&
           !(i==CSS_DISPLAY && style[i]==CSS_BLOCK))return 0;
    unsigned budget=64;
    while(budget && html_space(*p)){++p;--budget;}
    return !_strnicmp(p,"</div>",6);
}
enum { RAIL_PREVIEW_BYTES = 2048, RAIL_LINK_RESERVE = 32, RAIL_SCAN_BYTES = 512u * 1024u };

/* Find a navigation landmark immediately following the open flex item.
 * Only scan a long, explicit main landmark, with one probe per article. */
static const char *preview_rail(const char *p,Span item,unsigned nested,TbSheet *sheet,
                               const TbCssTrail *parent,const TbCssTrail *siblings,const TbCssScope *scope)
{
    const char *start=p;
    size_t bytes=strlen(p);
    if(bytes<TB_ART_TEXT || bytes>RAIL_SCAN_BYTES)return NULL;
    unsigned templates=0;
    char tag[48];int closing;const char *a,*end;
    while((p=strchr(p,'<'))!=NULL){
        if(!p[1] || !(isalpha((unsigned char)p[1]) || strchr("/!?",p[1]))){++p;continue;}
        if(!read_tag(&p,tag,&closing,&a,&end))return NULL;
        if(!tag[0])continue;
        if(!closing && raw_text(tag)){
            p=raw_end(p,tag,strlen(tag));
            if(!p)return NULL;
            continue;
        }
        if(!strcmp(tag,"template")){
            if(!closing)++templates;
            else if(templates)--templates;
            continue;
        }
        if(templates)continue;
        /* Preserve source-dependent policy and disclosure ordinals. */
        if(!closing && (!strcmp(tag,"base") || !strcmp(tag,"meta") || !strcmp(tag,"details")))return NULL;
        if(!ci(item,tag))continue;
        if(closing){if(!--nested)break;}
        else if(end>a && end[-1]=='/')return NULL;
        else ++nested;
    }
    if(!p || (size_t)(p-start)<TB_ART_TEXT)return NULL;
    for(;;){
        while(html_space(*p))++p;
        const char *candidate=p;
        if(*p!='<' || !read_tag(&p,tag,&closing,&a,&end))return NULL;
        if(!tag[0])continue;
        if(closing || (end>a && end[-1]=='/'))return NULL;
        TbCssAttrs attrs_input={0};
        Attr att=attrs(a,end,NULL,sheet,&attrs_input,OPEN_SOURCE);
        if(att.hidden || (strcmp(tag,"nav") && att.role!=ROLE_NAVIGATION))return NULL;
        TbCssTrail next,peer=*siblings;
        TbCssScope child_scope;
        unsigned expressions=sheet->expressions,value_bytes=sheet->value_bytes;
        TbDecl css=tb_css_match(sheet,tag,att.id.p,att.id.n,att.cls.p,att.cls.n,att.css.p,att.css.n,
                                 &attrs_input,parent,&next,&peer,&scope,&child_scope);
        sheet->expressions=expressions;
        sheet->value_bytes=value_bytes;
        const Rule *rule=style(tag);
        if((rule && (rule->flags&NONE)) || css.value[CSS_DISPLAY]==CSS_NONE || css_clips_content(&css) ||
           tb_css_out_of_flow(css.value[CSS_POSITION]))return NULL;
        return candidate;
    }
}

static int head_void(const char *tag)
{
    return !strcmp(tag,"base") || !strcmp(tag,"link") || !strcmp(tag,"meta") ||
           !strcmp(tag,"basefont") || !strcmp(tag,"bgsound");
}
static int raw_text(const char *tag)
{
    return !strcmp(tag,"script") || !strcmp(tag,"style") || !strcmp(tag,"title") || !strcmp(tag,"textarea");
}
/* A search button and its panel can have different wrapper elements.
 * Record their source positions so a matching ID in another landmark cannot
 * change what is rendered. This probe runs only for a declared icon button. */
static const char *search_header(const Frame *stack,unsigned depth)
{
    while(depth){
        Span tag=stack[depth--].tag;
        if(ci(tag,"header"))return tag.p;
        if(ci(tag,"details") || ci(tag,"dialog") || ci(tag,"main") || ci(tag,"form"))break;
    }
    return NULL;
}
static int search_icon_button(const char *p)
{
    char tag[48];int closing;const char *a,*end;
    while(html_space(*p))++p;
    const char *start=p;
    if(*p!='<' || !read_tag(&p,tag,&closing,&a,&end) || closing || strcmp(tag,"svg"))return 0;
    if(end==a || end[-1]!='/'){
        p=raw_end(p,"svg",3);
        if(!p || (size_t)(p-start)>1024 || !read_tag(&p,tag,&closing,&a,&end))return 0;
    }
    while(html_space(*p))++p;
    return (size_t)(p-start)<=1024 && *p=='<' && read_tag(&p,tag,&closing,&a,&end) && closing && !strcmp(tag,"button");
}
/* Only a panel whose sole child is a supported GET search can be revealed.
 * Document-wide ID uniqueness includes hidden elements outside the header. */
static const char *search_panel_target(const char *document,const char *after_button,Span id)
{
    const char *target=NULL,*p=document;
    unsigned templates=0;
    if(strlen(document)>=128u*1024u || !search_icon_button(after_button))return NULL;
    while((p=strchr(p,'<'))!=NULL){
        if(!p[1] || !(isalpha((unsigned char)p[1]) || strchr("/!?",p[1]))){++p;continue;}
        const char *token=p,*a,*end;char tag[48];int closing;
        if(!read_tag(&p,tag,&closing,&a,&end))return NULL;
        if(!tag[0])continue;
        if(!closing){
            if(!strcmp(tag,"plaintext"))break;
            if(raw_text(tag) || !strcmp(tag,"noscript") || !strcmp(tag,"iframe") || !strcmp(tag,"xmp") ||
               !strcmp(tag,"noembed") || !strcmp(tag,"noframes")){
                p=raw_end(p,tag,strlen(tag));
                if(!p)return NULL;
            }
            if(!templates){
                Attr att=attrs(a,end,NULL,NULL,NULL,OPEN_SOURCE);
                char decoded[65];
                int match=att.id.n==id.n && !memcmp(att.id.p,id.p,id.n);
                if(!match && att.id.n && memchr(att.id.p,'&',att.id.n) && copy_attr(decoded,sizeof(decoded),att.id))
                    match=strlen(decoded)==id.n && !memcmp(decoded,id.p,id.n);
                if(match){
                    if(target || token<after_button || att.hidden || !panel_tag(tag) ||
                       (end>a && end[-1]=='/'))return NULL;
                    target=token;
                }
            }
            if(!strcmp(tag,"template"))++templates;
        }else if(templates && !strcmp(tag,"template"))--templates;
    }
    if(!target)return NULL;
    const char *a,*end;
    char panel[48],tag[48];int closing;
    p=target;
    if(!read_tag(&p,panel,&closing,&a,&end))return NULL;
    while(html_space(*p))++p;
    if(*p!='<' || !read_tag(&p,tag,&closing,&a,&end) || closing || strcmp(tag,"form") ||
       (end>a && end[-1]=='/'))return NULL;
    FormAttrs form={0};
    Attr att=attrs(a,end,&form,NULL,NULL,OPEN_SOURCE);
    ReaderQuery query={0};
    if(att.id.p || att.hidden || form.override || form.external || form.action.n>=512 ||
       (form.method.n && !ci(form.method,"get")) || !reader_query_field(p,&query,&p))return NULL;
    /* Permit a relative action. The existing navigation layer resolves and
     * checks the URL and CSP before enabling the query. */
    for(size_t i=0;i<form.action.n;++i){
        char c=form.action.p[i];
        if(c==':' || c=='\\' || c=='&' || html_space(c) || (!i && c=='/' && form.action.n>1 && form.action.p[1]=='/'))return NULL;
    }
    while(html_space(*p))++p;
    if(*p!='<' || !read_tag(&p,tag,&closing,&a,&end) || !closing || strcmp(tag,panel))return NULL;
    return target;
}

enum { FRAGMENT_KEYS=64, FRAGMENT_INTEREST=32, FRAGMENT_EXTRA_MARKS=48, FRAGMENT_ALIAS_KEYS=8, FRAGMENT_ALIAS_PROBES=128 };
typedef struct { uint32_t key[FRAGMENT_KEYS]; unsigned short target[FRAGMENT_KEYS][2];
    unsigned count,marks,aliases,probes;int base; } FragmentKeys;
static int hex_digit(unsigned char c)
{
    if(c>='0' && c<='9')return c-'0';
    c|=32;
    return c>='a' && c<='f'?c-'a'+10:-1;
}
int tb_article_fragment_decode(const char *value,char out[TB_ART_FRAGMENT_MAX+1])
{
    size_t len=strlen(value),n=0;
    if(!len || len>TB_ART_FRAGMENT_MAX || !strchr(value,'%'))return 0;
    for(size_t i=0;i<len;++i){
        unsigned char c=(unsigned char)value[i];
        if(c=='%' && i+2<len){
            int hi=hex_digit((unsigned char)value[i+1]),lo=hex_digit((unsigned char)value[i+2]);
            if(hi>=0 && lo>=0){c=(unsigned char)(hi*16+lo);i+=2;if(!c)return 0;}
        }
        out[n++]=(char)c;
    }
    out[n]=0;return n<len;
}
static unsigned fragment_slot(FragmentKeys *f,const char *value,int add)
{
    uint32_t h=2166136261u;
    for(;*value;++value)h=(h^(unsigned char)*value)*16777619u;
    if(!h)h=1;
    unsigned slot=h&(FRAGMENT_KEYS-1);
    /* At least half the table is empty. Values are checked exactly at bind. */
    while(f->key[slot] && f->key[slot]!=h)slot=(slot+1)&(FRAGMENT_KEYS-1);
    if(!f->key[slot] && add && f->count<FRAGMENT_INTEREST && (add==1 || f->aliases<FRAGMENT_ALIAS_KEYS)){
        f->key[slot]=h;++f->count;f->aliases+=add==2;
    }
    return f->key[slot]?slot:FRAGMENT_KEYS;
}
static void fragment_add(FragmentKeys *f,const char *name,int add)
{
    char decoded[TB_ART_FRAGMENT_MAX+1];
    if(!*name || strlen(name)>TB_ART_FRAGMENT_MAX)return;
    (void)fragment_slot(f,name,add);
    if(tb_article_fragment_decode(name,decoded))(void)fragment_slot(f,decoded,add);
}
static void fragment_alias_note(FragmentKeys *f,Span href,const TbArticleNavigation *nav)
{
    char text[TB_ADDRESS_LIMIT+1];
    if(!copy_attr(text,sizeof(text),href))return;
    const char *hash=strchr(text,'#');
    if(hash && hash!=text && hash[1] && nav->same_doc(nav->ctx,text))fragment_add(f,hash+1,2);
}
static int fragment_delimiter(Span href)
{
    if(memchr(href.p,'#',href.n))return 1; /* also covers numeric character references */
    const char *end=href.p+href.n,*p=href.p;
    while(end-p>=5 && (p=memchr(p,'&',(size_t)(end-p)-4))!=NULL){
        if(!memcmp(p+1,"num;",4))return 1;
        ++p;
    }
    return 0;
}
static void fragment_note(FragmentKeys *f,Span href,const TbArticleNavigation *nav)
{
    if(href.n<2 || f->count==FRAGMENT_INTEREST)return;
    if((href.p[0]=='#' || href.p[0]=='&') && href.n<=TB_ART_FRAGMENT_MAX+1){
        char text[TB_ART_FRAGMENT_MAX+2];
        if(copy_attr(text,sizeof(text),href) && text[0]=='#'){fragment_add(f,text+1,1);return;}
    }
    if(nav && nav->same_doc && !f->base && f->aliases<FRAGMENT_ALIAS_KEYS && f->probes<FRAGMENT_ALIAS_PROBES &&
       href.n<=TB_ADDRESS_LIMIT+1 && fragment_delimiter(href)){
        ++f->probes;fragment_alias_note(f,href,nav);
    }
}
/* Only match the incoming target. Unreferenced IDs do not use any arena
 * entries. Compare raw spans first, decoding HTML entities only on demand. */
static int incoming_match(Span value,const char *raw,size_t n,const char *decoded,size_t d)
{
    if(!value.n)return -1;
    char unescaped[TB_ART_FRAGMENT_MAX+1];
    if(memchr(value.p,'&',value.n)){
        if(!copy_attr(unescaped,sizeof(unescaped),value))return -1;
        value=(Span){unescaped,strlen(unescaped)};
    }
    if(value.n==n && !memcmp(value.p,raw,n))return 0;
    if(d && value.n==d && !memcmp(value.p,decoded,d))return 1;
    return -1;
}
static void fragment_mark(FragmentKeys *f,TbArticle *o,Span name,unsigned kind,Frame *cell,int heading)
{
    unsigned slot=FRAGMENT_KEYS;
    if(!heading){
        if(!f->count || f->marks>=FRAGMENT_EXTRA_MARKS || name.n>TB_ART_FRAGMENT_MAX)return;
        char text[TB_ART_FRAGMENT_MAX+1];
        if(!copy_attr(text,sizeof(text),name))return;
        slot=fragment_slot(f,text,0);
        if(slot==FRAGMENT_KEYS)return;
        unsigned prior=f->target[slot][kind==TB_ART_NAMED_SECTION];
        if(prior && !strcmp(o->mark[prior-1].value,text))return;
    }
    unsigned before=o->count;
    /* A late section is only an action marker at the output boundary. */
    if(kind==TB_ART_LATE_SECTION){
        o->truncated=0;
        mark(o,kind,name);
        o->truncated=1;
    }else{
        flush_cell_break(o,cell);
        mark(o,kind,name);
    }
    if(slot!=FRAGMENT_KEYS && o->count>before){
        ++f->marks;f->target[slot][kind==TB_ART_NAMED_SECTION]=(unsigned short)o->count;
    }
}
/* No tree or element records: scan the same literal HTML keys once before
 * compiling author sheets. Implicit html/body must always remain possible. */
static const TbCssPresence *document_presence(const char *p,TbSheet *sheet,const char *body,
        CssInput *inputs,unsigned *count,unsigned width,int allow_links,FragmentKeys *fragments,const TbArticleNavigation *nav)
{
    static TbCssPresence presence;
    unsigned templates=0,head_count=*count;
    if(sheet){
        memset(&presence,0,sizeof(presence));
        tb_css_presence_add(&presence,"html",NULL,0,NULL,0);
        tb_css_presence_add(&presence,"body",NULL,0,NULL,0);
    }
    while((p=strchr(p,'<'))!=NULL){
        if(!p[1] || !(isalpha((unsigned char)p[1]) || strchr("/!?",p[1]))){++p;continue;}
        char tag[48];int closing;const char *a,*end;
        if(!read_tag(&p,tag,&closing,&a,&end))return NULL;
        if(!strcmp(tag,"template")){
            if(!closing){
                if(sheet && !templates){Attr att=attrs(a,end,NULL,NULL,NULL,OPEN_SOURCE);
                    tb_css_presence_add(&presence,tag,att.id.p,att.id.n,att.cls.p,att.cls.n);}
                ++templates;
            }else if(templates)--templates;
            continue;
        }
        if(!closing && tag[0]){
            if(!strcmp(tag,"noscript")){p=raw_end(p,tag,8);if(!p)return NULL;continue;}
            if(templates){if(raw_text(tag)){p=raw_end(p,tag,strlen(tag));if(!p)return NULL;}continue;}
            int link=tag[0]=='a' && !tag[1];
            Attr att={0};
            if(sheet || link)att=attrs(a,end,NULL,NULL,NULL,OPEN_SOURCE);
            if(nav && !strcmp(tag,"base"))fragments->base=1;
            if(link && !att.hidden && att.href.n)fragment_note(fragments,att.href,nav);
            if(!sheet && fragments->count==FRAGMENT_INTEREST)break;
            const char *content=p;
            if(raw_text(tag)){p=raw_end(p,tag,strlen(tag));if(!p)return NULL;}
            if(body && a>=body){
                if(!strcmp(tag,"base") || (!strcmp(tag,"meta") && blocks_passive_meta(att.equiv))){
                    *count=head_count;body=NULL;
                }else if(*count<TB_CSS_INPUTS){
                    if(allow_links && !att.hidden && !strcmp(tag,"link") && linked_style(&att,width))
                        inputs[(*count)++]=(CssInput){att.href,1,att.anonymous_sheet};
                    if(!strcmp(tag,"style") && content!=p && stylesheet_applies(&att,width))
                        inputs[(*count)++]=(CssInput){{content,(size_t)(p-content)},0,0};
                }
            }
            if(sheet){
                tb_css_presence_add(&presence,tag,att.id.p,att.id.n,att.cls.p,att.cls.n);
                if(att.css.n)tb_css_note_inline_vars(sheet,att.css.p,att.css.n);
            }
        }
    }
    return &presence;
}
static int ends_paragraph(const char *tag)
{
    static const char *const names[]={"address","article","aside","blockquote","dd","details","dialog","div","dl",
        "dt","fieldset","figcaption","figure","footer","form","header","hgroup","hr","li","main","menu",
        "nav","ol","p","pre","search","section","table","ul"};
    if(tag[0]=='h' && tag[1]>='1' && tag[1]<='6' && !tag[2])return 1;
    unsigned lo=0,hi=N(names);
    while(lo<hi){
        unsigned mid=lo+(hi-lo)/2;int cmp=strcmp(tag,names[mid]);
        if(!cmp)return 1;
        if(cmp<0)hi=mid;else lo=mid+1;
    }
    return 0;
}
static int paragraph_boundary(const char *tag)
{
    return !strcmp(tag,"button") || !strcmp(tag,"table") || !strcmp(tag,"td") ||
           !strcmp(tag,"th") || !strcmp(tag,"caption") || !strcmp(tag,"object") || !strcmp(tag,"marquee");
}

static unsigned short *flex_child_width(TbArticle *article,unsigned slot)
{
    return &article->pair[(slot-1)/TB_FLEX_ITEMS].child_width[(slot-1)%TB_FLEX_ITEMS];
}

/* A definite direct child can supply the outer size of an auto-width item. */
static unsigned definite_child_width(const TbColumn *box,const unsigned *style)
{
    if(!box->width || box->width>=TB_CSS_PERCENT ||
       (box->max_width>=TB_CSS_PERCENT && box->max_width!=TB_CSS_AUTO) ||
       box->pl>=TB_CSS_PERCENT || box->pr>=TB_CSS_PERCENT || box->ml>1 || box->mr>1 ||
       style[CSS_MIN_WIDTH]>1 || style[CSS_BORDER_WIDTH]>1 || style[CSS_GROW]>1 ||
       (style[CSS_FLEX_BASIS] && style[CSS_FLEX_BASIS]!=TB_CSS_AUTO))return TB_CSS_FLEX_UNSUPPORTED;
    int width=(int)box->width-1;
    if(box->max_width && box->max_width!=TB_CSS_AUTO && (int)box->max_width-1<width)
        width=(int)box->max_width-1;
    int padding=tb_css_pixels(box->pl,0)+tb_css_pixels(box->pr,0);
    int content=width-(box->border_box?padding:0);
    int outer=content+padding;
    if(content<32 || outer>4096)return TB_CSS_FLEX_UNSUPPORTED;
    return (unsigned)outer+1;
}

/* Only needed for a details element, notably when an authored summary is
 * not the leading tag. Malformed or over-budget trees remain expanded. */
static int has_summary(const char *start,size_t *budget)
{
    Span stack[32]; unsigned depth=0;
    const char *p=start;
    while (*budget && (p=strchr(p,'<'))!=NULL && (size_t)(p-start)<*budget) {
        if (!p[1] || !(isalpha((unsigned char)p[1]) || strchr("/!?",p[1]))) {++p;continue;}
        char tag[48];const char *a,*end;int close;
        if(!read_tag(&p,tag,&close,&a,&end) || (size_t)(p-start)>*budget)break;
        if(tag[0] && !close && raw_text(tag)){
            p=raw_end(p,tag,strlen(tag));if(!p)break;
        }else if(tag[0] && close){
            unsigned at=depth;while(at && !ci(stack[at-1],tag))--at;
            if(at)depth=at-1;
            else if(!strcmp(tag,"details") && !depth){*budget-=(size_t)(p-start);return 0;}
        }else if(tag[0]){
            if(!depth && !strcmp(tag,"summary")){*budget-=(size_t)(p-start);return 1;}
            if(!empty(tag) && !(end>a && end[-1]=='/')){
                if(depth==N(stack))break;
                size_t len=strlen(tag);stack[depth++]=(Span){a-len,len};
            }
        }
        if((size_t)(p-start)>=*budget)break;
    }
    *budget=0;return -1;
}
static int disclosure_label(TbArticle *o,Frame f,unsigned index,int closed,int synthetic)
{
    if(o->count==TB_ART_MARKS || o->runs==TB_ART_RUNS || o->text_limit-o->len<20)return 0;
    TbArticleMark *m=o->mark+o->count++;
    *m=(TbArticleMark){0};m->offset=o->len;m->kind=TB_ART_DISCLOSURE;m->owner=(unsigned char)index;
    f.link=o->count;
    text_run(o,f,closed?"[+] ":"[-] ",4);
    if(synthetic)text_run(o,f,"Details",7);
    return (int)f.link;
}
/* Names are exact and case-sensitive, across the document rather than the
 * current parent. The scratch is worker-owned; only group IDs survive. */
#define DISCLOSURE_NAME_BYTES 64
static unsigned disclosure_group(Span name,unsigned *count)
{
    static char keys[TB_ART_DISCLOSURES][DISCLOSURE_NAME_BYTES];
    char key[DISCLOSURE_NAME_BYTES];
    if(!name.n || !copy_attr(key,sizeof(key),name) || !key[0])return 0;
    for(unsigned i=0;i<*count;++i)if(!strcmp(key,keys[i]))return i+1;
    memcpy(keys[*count],key,strlen(key)+1);
    return ++*count;
}
/* A window can inherit ordinary in-flow geometry and solid backgrounds.
 * Layout groups with coordinates tied to earlier source rows stay whole. */
static int range_ancestors(const TbArticle *article,const Frame *stack,unsigned depth)
{
    unsigned parent_surface=0;
    for(unsigned i=1;i<=depth;++i){
        const Frame *f=stack+i;
        Span tag=f->tag;
        if(!(ci(tag,"html") || ci(tag,"body") || ci(tag,"main") || ci(tag,"article") ||
             ci(tag,"section") || ci(tag,"div")))return 0;
        if(f->pair || f->inside_pair || f->table || f->multi || f->paint_scope || f->paint_grid ||
           f->height_basis || f->viewport_rows || f->column_gap>1 || f->image_track || f->pre || f->nav || f->link ||
           tb_css_out_of_flow(f->position))return 0;
        if(f->surface!=parent_surface){
            if(f->surface<=parent_surface || f->surface>article->surfaces)return 0;
            const TbArticleSurface *surface=article->surface+f->surface-1;
            if(surface->parent!=parent_surface || (surface->box&~TB_SURFACE_OWN_BOX)!=f->box)return 0;
            parent_surface=f->surface;
        }
    }
    return 1;
}

static void start_reading_range(TbArticle *o,Frame *stack,unsigned depth)
{
    /* Nested boxes are allocated in source order. Pack the surviving chain
     * forward in place and retain the inherited CSS and selector state. */
    unsigned old_box=0,new_box=0,old_surface=0,new_surface=0;
    for(unsigned i=1;i<=depth;++i){
        Frame *f=stack+i;
        if(f->box!=old_box){
            TbBox box=o->box[f->box-1];
            unsigned char page_box=o->page_box[f->box-1];
            old_box=f->box;
            box.parent=(unsigned short)new_box;
            o->box[new_box]=box;
            o->page_box[new_box++]=page_box;
        }
        f->box=new_box;
        if(f->surface!=old_surface){
            TbArticleSurface surface=o->surface[f->surface-1];
            old_surface=f->surface;
            surface.box=(unsigned short)((surface.box&TB_SURFACE_OWN_BOX)|new_box);
            surface.parent=(unsigned short)new_surface;
            o->surface[new_surface++]=surface;
        }
        f->surface=(unsigned short)new_surface;
        f->margin_begin=f->margin_pairs=f->margin_top=f->vertical_top=0;
    }
    o->boxes=new_box;
    o->surfaces=new_surface;
    o->len=o->count=o->ref_used=o->runs=o->run_pressure=o->bands=0;
    o->margins=o->pad_paints=o->pairs=o->figures=o->columns=0;
    o->table_rows=o->table_vspans=o->multicol=o->paint_grids=0;
    o->viewport_tail=o->viewport_surface=0;
    memset(&o->long_table,0,sizeof(o->long_table));
    o->band_overflow=o->truncated=0;
    o->text[0]=0;
}

static int article_resources(unsigned profile,const char *p,TbArticle *o,TbCssLoad load,void *ctx,
                             unsigned viewport_width,int disclosures,uint32_t changed,uint32_t touched,const TbArticleNavigation *nav,int allow_range)
{
    /* Sibling prefixes are scoped to open parents, never to text or runs. */
    static TbCssTrail trails[97],siblings[97];
    static TbCssScope scopes[97];
    CssInput inputs[TB_CSS_INPUTS];unsigned input_count=0,template_depth=0;
    const char *document=p,*html_attrs=NULL,*html_end=NULL,*resume=NULL;
    static const char implicit_body[]="<body>";
    Frame stack[96]={0}; Span controls[N(stack)]={{0}};
    FragmentKeys fragments={0};
    int landing[4]={-1,-1,-1,-1};
    char decoded[TB_ART_FRAGMENT_MAX+1];
    const unsigned requested_range=nav?nav->range_at:0;
    const int reading_windows=allow_range && nav && nav->reading_windows && !profile;
    const char *arrival=nav && !requested_range?nav->arrival:NULL;
    size_t fragment_n=arrival?strlen(arrival):0,decoded_n=0;
    int have_alias=0,reading_range=0;
    if(fragment_n>TB_ART_FRAGMENT_MAX)fragment_n=0;
    if(fragment_n && tb_article_fragment_decode(arrival,decoded))decoded_n=strlen(decoded);
    unsigned depth=0,links=0,nav_links=0,nav_bytes=0,last_picture=~0u; Frame whitespace={0}; int root_seen=0,space=0;
#ifdef TB_AUTO_DEBUG
#endif
    unsigned root_font=TB_CSS_FONT_INITIAL;
    unsigned short box_cache[BOX_CACHE_SIZE]={0};
    ReaderQuery reader_query={0};
    Span query_action={0};
    unsigned searches=0,query_link=0;
    const char *panel_target=NULL,*panel_header=NULL;
    unsigned panel_mark=0;
    int panel_probed=0;
    static TbSheet sheet; /* one network worker; reset indices, not the rule arena */
    tb_css_reset_math(viewport_width);
    sheet.presence=NULL;
    sheet.key_bytes=sheet.attributes=sheet.count=sheet.step_count=sheet.prefixes=sheet.bytes=sheet.layer_count=0;
    sheet.var_names=sheet.expressions=sheet.customs=sheet.value_bytes=0;
    memset(sheet.var_buckets,0,sizeof(sheet.var_buckets));
    memset(sheet.attribute_heads,0,sizeof(sheet.attribute_heads));memset(sheet.buckets,0,sizeof(sheet.buckets));
    memset(&sheet.propagate,0,sizeof(sheet.propagate));
    sheet.siblings=0;
    memset(&sheet.sibling_mask,0,sizeof(sheet.sibling_mask));
    memset(&sheet.following,0,sizeof(sheet.following));
    int body_seen=0,css_hidden=0,inert=0,seen=0;
    size_t disclosure_budget=256u*1024u;
    int inline_picture=0; /* 1: adjacent eligible image, 2: explicit small dimensions */
    uint32_t missing_labels=0,open_groups=0;
    unsigned groups=0; o->disclosures=0;
    unsigned viewport_end=0,rail_depth=0;
    const char *rail_at=NULL;
    int rail_checked=0,main_omitted=0;
    const char *icon_at=NULL,*icon_end=NULL;
    char icon_label[80];unsigned icon_bytes=0;
    o->range_at=o->next_range=0;
    o->viewport_tail=o->viewport_surface=0;o->paint_grids=0;
    o->disclosure_open=0;o->disclosure_changed=changed;o->disclosure_touched=touched;
    o->multicol=o->table_vspans=0;memset(&o->long_table,0,sizeof(o->long_table));
    o->figures=o->surfaces=o->margins=o->pad_paints=o->pairs=o->table_rows=o->boxes=o->bands=o->columns=0;o->band_overflow=0;
    memset(o->page_box,0,sizeof(o->page_box));
    o->ref_used=o->len=o->count=o->runs=o->colors=o->run_pressure=o->rail_mark=0; o->passive=1; o->truncated=0;o->fragment_at=-1;o->text_limit=TB_ART_TEXT;
    while(*p) {
        if(rail_at && o->truncated && p<rail_at && depth>=rail_depth){
            close_frames(o,stack,&depth,rail_depth,&space,last_picture,&viewport_end);
            p=rail_at;
            rail_at=NULL;
            main_omitted=1;
            o->rail_mark=(unsigned char)(o->count+1);
            o->text_limit=TB_ART_TEXT;
            o->truncated=0;
            lines(o,2);
            inline_picture=0;
            space=0;
        }
        Frame f=stack[depth];
        if(*p!='<' || !p[1] || !(isalpha((unsigned char)p[1]) || strchr("/!?",p[1]))) {
            if(!profile && !body_seen && !template_depth){
                while(html_space(*p))++p;
                if(!*p)break;
                if(*p=='<' && p[1] && (isalpha((unsigned char)p[1]) || strchr("/!?",p[1])))continue;
                resume=p;p=implicit_body;continue;
            }
            const char *start=p;unsigned char b[TB_ENTITY_UTF8_MAX];unsigned bytes;size_t n;
            int icon=p==icon_at;
            if(template_depth){++p;p+=strcspn(p,"<");continue;}
            if(f.nav && controls[depth].n && (icon || !html_space(*p)))controls[depth].n=0;
            if(!f.active || f.hidden || f.closed || o->truncated) { ++p; p+=strcspn(p,"<"); continue; }
            if(!icon && !f.pre && isspace((unsigned char)*p)) {
                if(!space){whitespace.flags=f.flags;whitespace.link=f.link;}space=1;
                do {++p;}while(*p && isspace((unsigned char)*p));continue;
            }
            inline_picture=0;
            Frame *cell=f.cell?stack+f.cell:NULL;
            flush_cell_break(o,cell);
            if(f.pair)o->pair[f.pair-1].disabled=1; /* anonymous text item */
            if(f.image_track)stack[depth].track_item=255;
            if(f.viewport_rows)stack[depth].viewport_rows=255;
            if(f.paint_grid)o->paint_grid[f.paint_grid-1].n=255;
            if(f.multi && f.multi_role!=MULTI_ITEM)o->multi[f.multi-1].state|=MULTI_BAD;
            if(f.auto_item)*flex_child_width(o,f.auto_item)=TB_CSS_FLEX_UNSUPPORTED;
            if(f.column_gap>1 && !f.column_text){
                if(o->len>f.margin_begin)block_margin(o,o->len,0,0,f.column_gap-1,0);
                stack[depth].column_text=1;
            }
            band_content(o,&f);
            if(!seen || f.columns<o->columns)column_content(o,f.columns,&seen);
            if(f.nav_item && (icon || !html_space(*p)))nav_marker(o,stack,f.nav_item);
            if(f.definition && (!o->len || o->text[o->len-1]=='\n')) emit(o,"    ",4);
            else if(space && o->len && (!cell || o->len>cell->cell_begin) && o->text[o->len-1]!='\n')
                text_run(o,whitespace," ",1);
            space=0;
            if(icon){text_run(o,f,icon_label,icon_bytes);p=icon_end;icon_at=NULL;continue;}
            if(*p=='&' && (n=tb_html_entity(p,(size_t)-1,b,&bytes))!=0) {text_run(o,f,(char*)b,bytes); p+=n;continue;}
            if((unsigned char)p[0]==0xc2 && (unsigned char)p[1]==0xa0){text_run(o,f," ",1);p+=2;continue;}
            if(*p=='\n' || *p=='\r') {
                if(cell)table_row(o,cell->row)->unsupported=1;
                if(*p=='\r' && p[1]=='\n')++p;
                ++p;emit(o,"\r\n",2);continue;
            }
            /* One copy per ordinary span, not one per UTF-8 codepoint. Keep
             * truncation at a character boundary even in a very long word. */
            ++p;p+=strcspn(p,f.pre?"<&\r\n\xc2":"<& \t\r\n\f\v\xc2");n=(size_t)(p-start);
            if(n>o->text_limit-o->len) {n=o->text_limit-o->len;while(n && ((unsigned char)start[n]&0xc0)==0x80)--n;
                text_run(o,f,start,n);o->truncated=1;}
            else text_run(o,f,start,n);
            continue;
        }
        char tag[48];int closing;const char *token_start=p,*a,*end;
        if(!read_tag(&p,tag,&closing,&a,&end)) {if(template_depth)break;return 0;}
        if(!tag[0]) continue;
#ifdef TB_AUTO_DEBUG
        if(reading_windows && !requested_range && o->len>=TB_ART_TEXT-4096 &&
           (!strcmp(tag,"p") || (strlen(tag)==2 && tag[0]=='h' && tag[1]>='1' && tag[1]<='6'))){
            const char *next=p;
            while(html_space(*next))++next;
        }
#endif
        size_t tn=strlen(tag);const char *start=a-tn;
        int image_tag=!strcmp(tag,"img"),anchor_tag=!strcmp(tag,"a");
        /* A short image's reserved line terminator can also serve the first
         * explicit break. Still reset source adjacency at every <br>. */
        int picture_break=inline_picture==2 && !closing && !strcmp(tag,"br");
        if(!image_tag && !anchor_tag)inline_picture=0;
        int join_picture=image_tag?inline_picture:0;
        if(image_tag)inline_picture=0;
        if(!profile && !strcmp(tag,"template")){
            if(closing){if(template_depth)--template_depth;}
            else {
                if(!template_depth && f.nav)controls[depth].n=0;
                if(!template_depth && body_seen && f.body && !f.hidden && sheet.siblings){
                    /* A template is a sibling, but its content is not. */
                    TbCssAttrs keys;keys.count=keys.details_open=0;
                    Attr att=attrs(a,end,NULL,&sheet,&keys,OPEN_SOURCE);
                    (void)tb_css_match(&sheet,tag,att.id.p,att.id.n,att.cls.p,att.cls.n,NULL,0,
                                       &keys,&trails[depth],&trails[depth+1],&siblings[depth],NULL,NULL);
                }
                ++template_depth;inert=1;
            }
            continue;
        }
        if(template_depth){
            if(!closing && raw_text(tag)){p=raw_end(p,tag,tn);if(!p)break;}
            continue;
        }
        if(!profile){
            if(!strcmp(tag,"html")){
                if(!closing && !body_seen && !html_attrs){html_attrs=a;html_end=end;}
                continue;
            }
            if(!strcmp(tag,"head"))continue;
            if(!body_seen && !closing && strcmp(tag,"body") && !head_void(tag) &&
               strcmp(tag,"style") && strcmp(tag,"script") && strcmp(tag,"title") && strcmp(tag,"noscript")){
                resume=token_start;p=implicit_body;continue;
            }
            if(!body_seen && closing)continue;
            if(body_seen && !strcmp(tag,"body"))continue;
        }
        int starting_body=!profile && !body_seen && !strcmp(tag,"body");
        if(starting_body){
            const char *start=resume?resume:p;
            const char *body=o->passive?start:NULL;
            if(input_count || (body && (load || may_have_body_style(body)))){
                tb_css_begin_variables();
                unsigned head_count=input_count;
                sheet.presence=document_presence(document,&sheet,body,inputs,&input_count,viewport_width,load!=NULL,&fragments,nav);
                if(!sheet.presence)input_count=head_count;
                compile_inputs(&sheet,inputs,input_count,load,ctx,viewport_width,o->passive);
                tb_css_finish_variables(&sheet);
            }else if(strchr(start,'#')){
                /* Offline pages without author sheets need only the link scan. */
                (void)document_presence(start,NULL,NULL,inputs,&input_count,viewport_width,0,&fragments,nav);
            }
            if(resume){p=resume;resume=NULL;}
            Attr html={0};TbCssAttrs keys;keys.count=keys.details_open=0;
            if(html_attrs)html=attrs(html_attrs,html_end,NULL,&sheet,&keys,OPEN_SOURCE);
            memset(trails[0].bits,0,((sheet.prefixes+31)/32)*sizeof(uint32_t));
            if(sheet.siblings){
                memset(siblings[0].bits,0,sheet.siblings*sizeof(uint32_t));
                memset(siblings[1].bits,0,sheet.siblings*sizeof(uint32_t));
            }
            if(sheet.count || html.css.n){
                TbDecl root=tb_css_match(&sheet,"html",html.id.p,html.id.n,html.cls.p,html.cls.n,html.css.p,html.css.n,&keys,&trails[0],&trails[1],&siblings[0],
                                         &f.css_scope,&scopes[1]);
                unsigned root_height=root.value[CSS_HEIGHT];
                if(root_height && root_height!=TB_CSS_AUTO)
                    f.height_basis=(unsigned char)(1+(root.value[CSS_DISPLAY]==CSS_FLEX || root.value[CSS_DISPLAY]==CSS_GRID));
                f.height_chain=root_height==TB_CSS_FILL_HEIGHT && clean_height_box(root.value) &&
                    (!root.value[CSS_DISPLAY] || root.value[CSS_DISPLAY]==CSS_BLOCK) && root.value[CSS_MIN_HEIGHT]<=1;
                if(root.value[CSS_FONT_SIZE]){
                    root_font=tb_css_font_size(root.value[CSS_FONT_SIZE],TB_CSS_FONT_INITIAL,TB_CSS_FONT_INITIAL);
                    f.font_size=root_font+1;
                    f.font_px=(unsigned char)tb_css_reader_font(root_font);
                }
                if(root.value[CSS_LINE_HEIGHT] && root.value[CSS_LINE_HEIGHT]!=TB_CSS_AUTO)
                    f.line_height=root.value[CSS_LINE_HEIGHT]>=TB_CSS_LINE_RATIO?root.value[CSS_LINE_HEIGHT]:root.value[CSS_LINE_HEIGHT]-1;
                if(root.value[CSS_ALIGN]>TB_ALIGN_LEFT)f.align=root.value[CSS_ALIGN];
                if(root.value[CSS_SPACE]==CSS_PRE)f.pre=1;
                if(root.value[CSS_TAB_SIZE]!=TB_CSS_TAB_INHERIT)f.tab_size=(unsigned short)root.value[CSS_TAB_SIZE];
                if(root.value[CSS_WEIGHT]==CSS_BOLD)f.flags|=TB_RUN_BOLD;
                if(root.value[CSS_COLOR]){o->palette[o->colors++]=root.value[CSS_COLOR];f.flags|=1u<<TB_RUN_COLOR_SHIFT;}
                f.visibility_hidden=root.value[CSS_VISIBILITY]==CSS_HIDDEN;
                if(root.value[CSS_DISPLAY]==CSS_NONE || css_clips_content(&root))css_hidden=1;
            }else memset(&trails[1],0,sizeof(trails[1]));
            f.tag=(Span){"html",4};f.hidden=html.hidden || css_hidden;
            if(html.hidden)css_hidden=1;
            stack[++depth]=f;
        }
        if(closing) {
            unsigned k=depth;while(k && !ci(stack[k].tag,tag)) --k;
            if(rail_at && k && k<=rail_depth){rail_at=NULL;o->text_limit=TB_ART_TEXT;}
            if(k)close_frames(o,stack,&depth,k,&space,last_picture,&viewport_end);
            continue;
        }
        if(tag[0]=='t'){unsigned k=table_peer(stack,depth,tag);
            if(k){close_frames(o,stack,&depth,k,&space,last_picture,&viewport_end);f=stack[depth];}}
        if(!profile && f.paragraph && ends_paragraph(tag)){
            close_frames(o,stack,&depth,f.paragraph,&space,last_picture,&viewport_end);f=stack[depth];
        }
        int li=!strcmp(tag,"li"),dt=!strcmp(tag,"dt"),dd=!strcmp(tag,"dd");
        if(li || dt || dd) {
            /* Optional end tags: a sibling item ends the old item's inline roles. */
            for(unsigned k=depth;k;k--) {
                Span t=stack[k].tag;
                if(ci(t,"ul") || ci(t,"ol") || ci(t,"dl"))break;
                if(li?ci(t,"li"):(ci(t,"dt")||ci(t,"dd"))){depth=k-1;f=stack[depth];break;}
            }
        }
        unsigned summary=0;int summary_closed=0;
        if(f.disclosure && !strcmp(tag,"summary") && !f.summary_seen){
            summary=f.disclosure; summary_closed=f.closed; stack[depth].summary_seen=1;
        }
        if(f.closed && !summary)f.hidden=1;
        f.disclosure=f.closed=f.summary_seen=0;
        int detail=disclosures && o->disclosures<TB_ART_DISCLOSURES && !strcmp(tag,"details");
        uint32_t detail_bit=detail?(UINT32_C(1)<<o->disclosures):0;
        unsigned open_mode=OPEN_SOURCE;
        if(touched&detail_bit)open_mode=(changed&detail_bit)?OPEN_TOGGLE:OPEN_CANONICAL;
        Span control={0};
        if(f.nav){control=controls[depth];controls[depth].n=0;}
        TbCssAttrs css_attrs;css_attrs.count=css_attrs.details_open=0;
        Attr att=attrs(a,end,NULL,!profile && !f.hidden?&sheet:NULL,&css_attrs,open_mode);
        const Rule *rule=style(tag);
        unsigned m=mode(profile,tag,att.id,att.cls),st=rule?rule->flags:0;
        if(!strcmp(tag,"base")){o->passive=0;fragments.base=1;}
        else if(!strcmp(tag,"meta") && blocks_passive_meta(att.equiv))o->passive=0;
        int eligible=!profile && !body_seen && input_count<TB_CSS_INPUTS;
        if(!strcmp(tag,"link") && eligible && load && linked_style(&att,viewport_width)){
            inputs[input_count++]=(CssInput){att.href,1,att.anonymous_sheet};
        }
        if(raw_text(tag) || (!profile && !body_seen && !strcmp(tag,"noscript"))) {
            const char *raw=p;p=raw_end(p,tag,tn);if(!p) return 0;
            if(eligible && p!=raw && !strcmp(tag,"style") && stylesheet_applies(&att,viewport_width))
                inputs[input_count++]=(CssInput){{raw,(size_t)(p-raw)},0,0};
            if(!profile && body_seen && f.body && !f.hidden && sheet.siblings)
                (void)tb_css_match(&sheet,tag,att.id.p,att.id.n,att.cls.p,att.cls.n,NULL,0,
                                   &css_attrs,&trails[depth],&trails[depth+1],&siblings[depth],NULL,NULL);
            continue;
        }
        if(!profile && !body_seen && !starting_body)continue;
        if(detail){
            unsigned group=disclosure_group(att.name,&groups);
            o->disclosure_group[o->disclosures]=(unsigned char)group;
            if(att.open && group){
                uint32_t bit=UINT32_C(1)<<(group-1);
                if(open_groups&bit){
                    /* Parser insertion: the first open member wins. Remove a
                     * later open before CSS, including its attribute slot. */
                    if(!f.hidden && sheet.attributes){
                        css_attrs.count=0;
                        att=attrs(a,end,NULL,&sheet,&css_attrs,OPEN_REMOVE);
                    }else att.open=0;
                    o->disclosure_changed^=detail_bit;
                    o->disclosure_touched|=detail_bit;
                }else open_groups|=bit;
            }
            if(att.open)o->disclosure_open|=detail_bit;
        }
        css_attrs.details_open=att.open && (detail || !strcmp(tag,"details"));
        if(starting_body){m|=ROOT;f.body=1;body_seen=1;root_seen=1;}
        if(!profile){
            if(!strcmp(tag,"nav"))f.nav=1;
            /* ARIA landmarks only classify link priority; do not change
             * their list, menu, CSS or box geometry. */
            if(f.nav || att.role==ROLE_NAVIGATION)f.nav_link=1;
            if(!strcmp(tag,"p"))f.paragraph=depth+1;
            else if(f.paragraph && paragraph_boundary(tag))f.paragraph=0;
        }
        if(f.body && (!strcmp(tag,"nav") || !strcmp(tag,"main") || !strcmp(tag,"header") || !strcmp(tag,"footer") || !strcmp(tag,"aside") || !strcmp(tag,"article")))st=BLOCK;
        TbDecl css={0};
        if(!profile && f.body && !f.hidden && (sheet.count || att.css.n))
            css=tb_css_match(&sheet,tag,att.id.p,att.id.n,att.cls.p,att.cls.n,att.css.p,att.css.n,&css_attrs,&trails[depth],&trails[depth+1],&siblings[depth],
                             &f.css_scope,&scopes[depth+1]);
        if(css.value[CSS_VISIBILITY]==CSS_HIDDEN)f.visibility_hidden=1;
        else if(css.value[CSS_VISIBILITY]==CSS_VISIBLE)f.visibility_hidden=0;
        unsigned panel_slot=0;
        if(!profile && disclosures && !requested_range && !panel_probed && o->disclosures<TB_ART_DISCLOSURES &&
           tn==6 && !strcmp(tag,"button") && att.aria_label.n && att.aria_label.n<=256 &&
           !(att.input_state&INPUT_DISABLED) && ci(att.type,"button") && ci(att.expanded,"false") &&
           control_id(att.controls) && (end==a || end[-1]!='/')){
            panel_header=search_header(stack,depth);
            if(panel_header){
                panel_probed=1;
                panel_target=search_panel_target(document,p,att.controls);
                if(panel_target){
                    panel_slot=++o->disclosures;
                    o->disclosure_group[panel_slot-1]=0;
                    st&=~NONE; /* Publish the label of this otherwise omitted button. */
                }
            }
        }
        if(panel_mark && token_start==panel_target && !f.hidden && !att.hidden &&
           search_header(stack,depth)==panel_header && css.value[CSS_DISPLAY]==CSS_NONE &&
           !css_clips_content(&css) && !tb_css_out_of_flow(css.value[CSS_POSITION])){
            TbArticleMark *button=o->mark+panel_mark-1;
            button->kind=TB_ART_DISCLOSURE;
            uint32_t bit=UINT32_C(1)<<(button->owner-1);
            if(changed&bit){
                css.value[CSS_DISPLAY]=CSS_BLOCK;
                o->disclosure_open|=bit;
            }
        }
        unsigned declared_height=css.value[CSS_HEIGHT];
        int fill_height=declared_height==TB_CSS_FILL_HEIGHT;
        int percent_height=declared_height>=TB_CSS_PERCENT && declared_height<=TB_CSS_FILL_HEIGHT;
        /* Keep percent lengths out of the pixel-only height paths. */
        if(percent_height)css.value[CSS_HEIGHT]=0;
        unsigned grid_start=css.value[CSS_DISPLAY]==CSS_GRID && css.value[CSS_ALIGN_ITEMS]==TB_ALIGN_GRID_START;
        if(css.value[CSS_ALIGN_ITEMS]==TB_ALIGN_GRID_START)css.value[CSS_ALIGN_ITEMS]=TB_ALIGN_LEFT;
        if(anchor_tag && (att.id.n || att.name.n || f.hidden || att.hidden || att.css.n ||
                          (css.value[CSS_DISPLAY] && css.value[CSS_DISPLAY]!=CSS_INLINE)))inline_picture=0;
        if(css.value[CSS_DISPLAY]==CSS_INLINE)st&=~(BLOCK|BEFORE|AFTER|ITEM);
        int select_tag=!profile && tn==6 && !strcmp(tag,"select");
        if(!profile && f.body && tn==4 && !strcmp(tag,"form"))
            st=css.value[CSS_DISPLAY]==CSS_INLINE?0:BLOCK;
        if(!profile && (!strcmp(tag,"details") || !strcmp(tag,"summary")) && css.value[CSS_DISPLAY]!=CSS_INLINE)st|=BLOCK;
        int out_of_flow=tb_css_out_of_flow(css.value[CSS_POSITION]);
        unsigned parent_pair=out_of_flow?0:f.pair,auto_parent=out_of_flow?0:f.auto_item,
            parent_column=out_of_flow?0:f.column_gap;
        int parent_menu=parent_pair && o->pair[parent_pair-1].menu;
        int menu_li=parent_menu && li;
        int menu_anchor=f.menu_item && depth && stack[depth-1].pair==f.menu_item &&
                        ci(stack[depth].tag,"li") && !strcmp(tag,"a");
        f.pair=0;
        f.auto_item=0;
        f.column_gap=f.column_item_gap=0;
        f.column_text=0;
        if(css.value[CSS_DISPLAY]==CSS_BLOCK || css.value[CSS_DISPLAY]==CSS_FLEX || css.value[CSS_DISPLAY]==CSS_GRID ||
           (parent_pair && (!parent_menu || li)) || parent_column)st|=BLOCK;
        /* Publish simple navigation labels in inline flow; native wrapping and link
         * hits then use the same offsets. Do not flatten ordinary or nested lists. */
        unsigned disp=css.value[CSS_DISPLAY];
        /* Internal table rows and row groups do not own padding boxes.
         * A row's colors and font still feed the table's shared tracks. */
        if(f.table && !disp && tag[0]=='t' &&
           (!strcmp(tag,"tr") || !strcmp(tag,"thead") || !strcmp(tag,"tbody") || !strcmp(tag,"tfoot")))
            css.value[CSS_PL]=css.value[CSS_PR]=css.value[CSS_PT]=css.value[CSS_PB]=0;
        int strip_list=ci(stack[depth].tag,"ul") || ci(stack[depth].tag,"ol");
        int strip_item=li && strip_list && stack[depth].nav_strip;
        int strip_anchor=!strcmp(tag,"a") && ci(stack[depth].tag,"li") && stack[depth].nav_strip;
        f.nav_wrap=!profile && !strcmp(tag,"nav") && att.wrap_hint;
        f.breadcrumb=!profile && ((!strcmp(tag,"nav") && att.breadcrumb) ||
            (!strcmp(tag,"ol") && ci(stack[depth].tag,"nav") && stack[depth].breadcrumb));
        int nav_ordered=f.nav && !strcmp(tag,"ol") && (disp==CSS_FLEX || (!disp && f.breadcrumb));
        f.nav_strip=!profile && (!strcmp(tag,"ul") || nav_ordered) && css.value[CSS_DIRECTION]<=1 &&
            css.value[CSS_JUSTIFY]<=TB_ALIGN_RIGHT &&
            (nav_ordered || (disp==CSS_FLEX && css.value[CSS_WRAP]==2) ||
             (stack[depth].nav_wrap && (!disp || disp==CSS_FLEX) && css.value[CSS_WRAP]!=1));
        int strip_label=ci(stack[depth].tag,"span") || ci(stack[depth].tag,"a");
        strip_label=strip_label && stack[depth].nav_strip && !strcmp(tag,"span");
        if(strip_item || strip_anchor || strip_label){st&=~(BLOCK|BEFORE|AFTER|ITEM);f.nav_strip=1;}
        if(menu_li && css.value[CSS_LIST_TYPE]!=CSS_NORMAL)st&=~(ITEM|BEFORE|AFTER);
        f.margin_top=f.margin_bottom=f.vertical_top=f.vertical_bottom=0;
        unsigned mt=css.value[CSS_MT],mb=css.value[CSS_MB];
        int margin_block=(st&BLOCK) && css.value[CSS_DISPLAY]!=CSS_FLEX && css.value[CSS_DISPLAY]!=CSS_GRID &&
                         !tb_css_out_of_flow(css.value[CSS_POSITION]) && !image_tag && !f.table && !parent_pair && strcmp(tag,"table");
        /* For a layout container retain the previous zero reset behavior. */
        if(supported_block_margin(mt) && (margin_block || mt==1 || mt>=TB_CSS_PERCENT))st&=~BEFORE;
        if(supported_block_margin(mb) && (margin_block || mb==1 || mb>=TB_CSS_PERCENT))st&=~AFTER;
        if(margin_block && mt>1 && mt<TB_CSS_PERCENT)f.margin_top=(unsigned short)(mt-1);
        if(margin_block && mb>1 && mb<TB_CSS_PERCENT)f.margin_bottom=(unsigned short)(mb-1);
        /* In-flow content can be the initial frame of an entrance animation.
         * Preserve it in static reading; suppress transparent overlay subtrees. */
        int invisible=css.value[CSS_DISPLAY]==CSS_NONE || css_clips_content(&css) ||
            (css.value[CSS_OPACITY]==CSS_NONE && tb_css_out_of_flow(css.value[CSS_POSITION]));
        if(invisible && (f.active || (m&ROOT)))css_hidden=1;
        /* Reading fallback for an unstyled, directly paired navigation panel.
         * Unrelated ARIA state never suppresses text, and author display wins. */
        int collapsed=control.n && control.n==att.id.n && !css.value[CSS_DISPLAY] &&
            panel_tag(tag) && !memcmp(control.p,att.id.p,control.n);
        if(f.nav && !f.hidden && !invisible && !att.hidden && !strcmp(tag,"button") &&
           ci(att.type,"button") && ci(att.expanded,"false") && control_id(att.controls))controls[depth]=att.controls;
        f.hidden=f.hidden || invisible || collapsed || att.hidden || (st&NONE) || (m&HIDE);
        f.active=f.active || (m&(ROOT|TITLE));f.pre=f.pre || (st&PRE);f.style=st;f.tag=(Span){start,tn};
        if((m&ROOT) && (!f.hidden || css_hidden)) root_seen=1;
        if(css.value[CSS_SPACE])f.pre=css.value[CSS_SPACE]==CSS_PRE;
        /* Keep one tab policy per block layout band. Inline overrides need
         * individual character geometry and cannot split a source row. */
        if(((st&BLOCK) || (m&ROOT)) && css.value[CSS_TAB_SIZE] && css.value[CSS_TAB_SIZE]!=TB_CSS_TAB_INHERIT)
            f.tab_size=(unsigned short)css.value[CSS_TAB_SIZE];
        if(dt || (tn==2 && tag[0]=='h' && tag[1]>='1' && tag[1]<='6') || !strcmp(tag,"strong") || !strcmp(tag,"b"))f.flags|=TB_RUN_BOLD;
        if(css.value[CSS_WEIGHT]==CSS_BOLD)f.flags|=TB_RUN_BOLD;
        if(css.value[CSS_WEIGHT]==CSS_NORMAL)f.flags&=~TB_RUN_BOLD;
        if(css.value[CSS_COLOR]){unsigned i=0;while(i<o->colors && o->palette[i]!=css.value[CSS_COLOR])++i;
            if(i<TB_CSS_COLORS){if(i==o->colors)o->palette[o->colors++]=css.value[CSS_COLOR];
                f.flags=(f.flags&((1u<<TB_RUN_COLOR_SHIFT)-1))|((i+1)<<TB_RUN_COLOR_SHIFT);}}
        /* Resolve once for a styled frame. Text spans use its pixel size. */
        unsigned computed=f.font_size;
        unsigned font=f.font_px?f.font_px:TB_READER_FONT_SIZE;
        if(css.value[CSS_FONT_SIZE]){
            unsigned inherited=TB_READER_FONT_SIZE<<16;
            if(computed)inherited=computed-1;
            else if(starting_body)inherited=root_font;
            unsigned size=tb_css_font_size(css.value[CSS_FONT_SIZE],inherited,root_font);
            computed=size+1;
            font=tb_css_reader_font(size);
        }else if(rule && rule->font_size){
            font=rule->font_size;
            computed=(font<<16)+1u;
        }
        /* Computed font size follows inline ancestors too. Keep its value
         * separate from the rounded/clamped reading glyph size in font_px. */
        f.font_size=computed;
        if(((css.value[CSS_WIDTH]|css.value[CSS_HEIGHT]|css.value[CSS_MAX_WIDTH]|
            css.value[CSS_MIN_WIDTH]|css.value[CSS_FLEX_BASIS]|css.value[CSS_GAP]|css.value[CSS_ROW_GAP]|
            css.value[CSS_PL]|css.value[CSS_PR]|css.value[CSS_PT]|css.value[CSS_PB])>65535u)
            || (css.value[CSS_DISPLAY]==CSS_GRID && css.value[CSS_GRID_TRACKS]))
            tb_css_resolve_dimensions(&css,computed?computed-1:(TB_READER_FONT_SIZE<<16),root_font);
        unsigned grid_columns=0,grid_rows=0,grid_areas=0;
        if(css.value[CSS_DISPLAY]==CSS_GRID){
            grid_columns=tb_css_grid_template(&css.value[CSS_GRID_TRACKS]);
            grid_rows=tb_css_grid_template(&css.value[CSS_GRID_ROWS]);
            grid_areas=css.value[CSS_GRID_AREAS];
            if(grid_areas==TB_CSS_GRID_AREAS_NONE)grid_areas=0;
        }
        unsigned multi_gap=css.value[CSS_GAP];
        if(multi_gap==TB_CSS_GAP_NORMAL)css.value[CSS_GAP]=1;
        if(css.value[CSS_ROW_GAP]==TB_CSS_GAP_NORMAL)css.value[CSS_ROW_GAP]=1;
        /* An explicit narrow table cell is only a scheduling hint for
         * its descendants, not a claim about final table geometry. */
        if(tag[0]=='t'){
            if(!strcmp(tag,"td") || !strcmp(tag,"th")){
                unsigned cell_width=css.value[CSS_WIDTH]?css.value[CSS_WIDTH]:image_dimension(att.width);
                f.thin_picture_cell=cell_width>1 && cell_width<=33;
            }else if(f.thin_picture_cell && !strcmp(tag,"table"))f.thin_picture_cell=0;
        }
        unsigned pl=tb_css_font_length(css.value[CSS_PL],font),pr=tb_css_font_length(css.value[CSS_PR],font);
        if(!profile && (st&BLOCK) && !image_tag && !f.table && !f.multi && !f.nav_strip &&
           strcmp(tag,"table") && !tb_css_out_of_flow(css.value[CSS_POSITION]) && css.value[CSS_FLOAT]<=TB_FLOAT_NONE &&
           (!css.value[CSS_HEIGHT] || css.value[CSS_HEIGHT]==TB_CSS_AUTO)){
            unsigned pt=tb_css_font_length(css.value[CSS_PT],font),pb=tb_css_font_length(css.value[CSS_PB],font);
            if(pt && pt<TB_CSS_PERCENT)f.vertical_top=(unsigned short)(pt-1);
            if(pb && pb<TB_CSS_PERCENT)f.vertical_bottom=(unsigned short)(pb-1);
        }
        if(!strcmp(tag,"tr") && ci(stack[depth].tag,"thead") && font<16){font=16;computed=(font<<16)+1u;}
        if(anchor_tag){f.radius=css.value[CSS_RADIUS]?css.value[CSS_RADIUS]-1:0;f.pad_left=f.pad_right=0;
            if(f.surface)f.background=0;}
        if(css.value[CSS_BACKGROUND])f.background=css.value[CSS_BACKGROUND];
        if(css.value[CSS_BORDER_COLOR])f.border_color=css.value[CSS_BORDER_COLOR];
        if(css.value[CSS_BORDER_WIDTH])f.border_width=css.value[CSS_BORDER_WIDTH]-1;
        if(anchor_tag){
            if(pl && pl<TB_CSS_PERCENT && pl<=65)f.pad_left=pl-1;
            if(pr && pr<TB_CSS_PERCENT && pr<=65)f.pad_right=pr-1;
        }
        if(!profile && ((!strcmp(tag,"button")) || (anchor_tag && att.href.n && (att.role==ROLE_BUTTON || ci(att.type,"button"))))){
            f.flags|=TB_RUN_BUTTON;
            if(anchor_tag){if(!pl)f.pad_left=6;if(!pr)f.pad_right=6;}
            if(!css.value[CSS_RADIUS])f.radius=3;
        }

        int range_boundary=0;
        unsigned source_boundary=0;
        if(reading_windows && !rail_at && !main_omitted && o->passive &&
           (!fragment_n || reading_range) &&
           ((requested_range && !o->range_at) || (!o->truncated && o->len>=TB_ART_TEXT-2048)) &&
           (!strcmp(tag,"p") || (tn==2 && tag[0]=='h' && tag[1]>='1' && tag[1]<='6')) &&
           !(end>a && end[-1]=='/')){
            source_boundary=(unsigned)(token_start-document);
            if(!requested_range || o->range_at || source_boundary==requested_range){
                const char *text=p;
                while(html_space(*text))++text;
                range_boundary=*text && *text!='<';
            }
        }
        if(!profile && nav && ((o->truncated && att.id.n) || range_boundary) &&
           f.active && !f.hidden && (st&BLOCK) && !f.pre && !image_tag && disp!=CSS_FLEX && disp!=CSS_GRID &&
           !tb_css_out_of_flow(css.value[CSS_POSITION]) && !parent_pair && !detail && !o->disclosures){
            int arrival_candidate=allow_range && fragment_n && o->truncated && att.id.n && !reading_range &&
                landing[0]<0 && landing[1]<0 && landing[2]<0 && landing[3]<0 &&
                incoming_match(att.id,arrival,fragment_n,decoded,decoded_n)>=0;
            int resume_candidate=range_boundary && requested_range && source_boundary==requested_range;
            if((arrival_candidate || resume_candidate) && range_ancestors(o,stack,depth)){
                start_reading_range(o,stack,depth);
                memset(box_cache,0,sizeof(box_cache));
                f.box=stack[depth].box;
                f.surface=stack[depth].surface;
                f.margin_begin=f.margin_pairs=0;
                o->text_limit=TB_ART_TEXT;
                fragments.marks=0;
                memset(fragments.target,0,sizeof(fragments.target));
                links=nav_links=nav_bytes=0;
                last_picture=~0u;
                viewport_end=0;
                inline_picture=space=0;
                reading_range=1;
                landing[0]=0;
                o->range_at=resume_candidate?requested_range:0;
                o->next_range=0;
            }else if(range_boundary && (!requested_range || o->range_at==requested_range) &&
                     !o->truncated && o->len>=TB_ART_TEXT-2048 && range_ancestors(o,stack,depth)){
                /* Leave the complete next block for the next window. */
                o->next_range=source_boundary;
                o->truncated=1;
            }
            if(o->truncated && att.id.n && fragments.count && fragments.marks<FRAGMENT_EXTRA_MARKS && range_ancestors(o,stack,depth)){
                fragment_mark(&fragments,o,att.id,TB_ART_LATE_SECTION,NULL,0);
            }
        }

        int synthetic=0;
        if(detail){
            /* Count hidden/nested tags too, so toggling a parent cannot change
             * the identity of later siblings. Do no lookahead for hidden tags. */
            unsigned slot=++o->disclosures;
            if(f.active && !f.hidden && !f.table && o->count<TB_ART_MARKS && o->runs<TB_ART_RUNS){
                int has=has_summary(p,&disclosure_budget);
                if(has>=0){
                    f.disclosure=(unsigned char)slot;
                    f.closed=(unsigned char)!att.open;
                    synthetic=!has;
                    if(f.closed)missing_labels|=UINT32_C(1)<<(slot-1);
                }
            }
        }
        f.image_track=f.track_slot=f.track_tail=0;f.track_item=f.track_mark=0;
        f.height_chain=f.viewport_rows=f.viewport_surface=f.viewport_flex=0;
        f.paint_grid=f.paint_item=0;
        f.image_height_basis=0;
        f.position=(unsigned char)(css.value[CSS_POSITION_COMPLEX]?TB_POSITION_STICKY:css.value[CSS_POSITION]);
        if(f.active && !f.hidden) {
            Frame *owner=stack+depth;
            /* A percentage block height under an indefinite containing block
             * behaves as auto. Stay conservative around stretched items and tables. */
            int has_height=declared_height && declared_height!=TB_CSS_AUTO &&
                (!percent_height || owner->height_basis || owner->table);
            if((st&BLOCK) || starting_body){
                int definite=has_height || owner->height_basis==2;
                f.height_basis=(unsigned char)(definite?(1+(disp==CSS_FLEX || disp==CSS_GRID)):0);
                /* Only use a definite, ordinary content height. Table and
                 * stretched axes resolve their heights in their own paths. */
                unsigned height=css.value[CSS_HEIGHT];
                if(!f.table && (!disp || disp==CSS_BLOCK) && height && height<=4097 &&
                   css.value[CSS_MIN_HEIGHT]<=1 && uncapped_height(css.value) &&
                   (css.value[CSS_SIZING]!=2 || (css.value[CSS_PT]<=1 && css.value[CSS_PB]<=1 && css.value[CSS_BORDER_WIDTH]<=1)))
                    f.image_height_basis=(unsigned short)height;
            }
            if(owner->height_chain && !o->len && !image_tag && !f.table && !f.nav && clean_height_box(css.value)){
                if(fill_height && (!disp || disp==CSS_BLOCK) && ((st&BLOCK) || starting_body) && css.value[CSS_MIN_HEIGHT]<=1)
                    f.height_chain=1;
                const unsigned *v=css.value;
                if((!declared_height || declared_height==TB_CSS_AUTO) && v[CSS_MIN_HEIGHT]==TB_CSS_FILL_HEIGHT &&
                   !v[CSS_GRID_CONFIG] && !v[CSS_ALIGN_CONTENT] && v[CSS_JUSTIFY]<=TB_ALIGN_LEFT && v[CSS_ROW_GAP]<=1){
                    if(disp==CSS_GRID && !grid_areas && v[CSS_GRID_ROWS]==TB_CSS_GRID_VIEWPORT_ROWS &&
                       !v[CSS_GRID_TRACKS] && !v[CSS_ALIGN_ITEMS])f.viewport_rows=1;
                    else if(disp==CSS_FLEX && v[CSS_DIRECTION]==TB_CSS_FLEX_COLUMN &&
                            v[CSS_WRAP]<=1 && v[CSS_ALIGN_ITEMS]<=TB_ALIGN_LEFT && !grid_start){
                        f.viewport_rows=1;
                        f.viewport_flex=1;
                    }
                }
            }
            unsigned viewport_item=0;
            if(owner->viewport_rows && owner->viewport_rows<255){
                if(owner->viewport_rows>=4 || (owner->track_tail && last_text(o)<owner->track_tail) ||
                   !(st&BLOCK) || image_tag || out_of_flow || (disp && disp!=CSS_BLOCK) ||
                   grid_item(css.value) || css.value[CSS_FLOAT]>TB_FLOAT_NONE ||
                   (css.value[CSS_MIN_HEIGHT]>1 && css.value[CSS_MIN_HEIGHT]!=TB_CSS_AUTO) ||
                   (declared_height && declared_height!=TB_CSS_AUTO) ||
                   (css.value[CSS_ORDER] && css.value[CSS_ORDER]!=TB_CSS_ORDER_ZERO) ||
                   !uncapped_height(css.value) ||
                   (owner->viewport_flex && !viewport_flex_item(css.value,owner->viewport_rows)))owner->viewport_rows=255;
                else viewport_item=++owner->viewport_rows;
            }
            if(owner->image_track && owner->track_item<255){
                unsigned next=owner->track_item+1;
                if(next>4 || grid_item(css.value) || out_of_flow ||
                   (css.value[CSS_ORDER] && css.value[CSS_ORDER]!=TB_CSS_ORDER_ZERO) ||
                   (next==2?!image_tag:!(st&BLOCK) || image_tag))owner->track_item=255;
                else owner->track_item=(unsigned char)next;
            }
            unsigned vertical_tracks=css.value[CSS_GRID_ROWS];
            if(disp==CSS_GRID && !grid_areas && vertical_tracks && vertical_tracks<TB_CSS_PERCENT &&
                !css.value[CSS_GRID_TRACKS] && !css.value[CSS_GRID_CONFIG] && !css.value[CSS_ALIGN_CONTENT] &&
                 (!css.value[CSS_HEIGHT] || css.value[CSS_HEIGHT]==TB_CSS_AUTO) &&
                !css.value[CSS_ALIGN_ITEMS] && css.value[CSS_ROW_GAP]<=1 && !out_of_flow && !f.table && !f.nav)
                f.image_track=(unsigned short)vertical_tracks;
            if(parent_menu && (!menu_li || o->pair[parent_pair-1].n==TB_FLEX_ITEMS))
                o->pair[parent_pair-1].disabled=1;
            int plan_menu=menu_li && !o->pair[parent_pair-1].disabled;
            int flex_child=parent_pair && !parent_menu;
            if(flex_child && tn==3 && !strcmp(tag,"div") && !att.id.n && !att.name.n){
                const TbFlexPair *pair=o->pair+parent_pair-1;
                if(pair->n==2 && !pair->wrap && !pair->tracks && !pair->gap &&
                   (pair->grid_flags&TB_GRID_REVERSE) && flex_empty_clear(p,css.value))flex_child=0;
            }
            if(menu_li)f.menu_item=(unsigned short)parent_pair;
            if(f.menu_item && !menu_li && ((!menu_anchor && (st&BLOCK)) || image_tag ||
               !strcmp(tag,"br") || !strcmp(tag,"input") || css.value[CSS_FLOAT]>TB_FLOAT_NONE ||
               tb_css_out_of_flow(css.value[CSS_POSITION]) || (menu_anchor && (css.value[CSS_WIDTH] || css.value[CSS_MAX_WIDTH] ||
               css.value[CSS_ML]>1 || css.value[CSS_MR]>1 || disp==CSS_FLEX || disp==CSS_GRID))))
                o->pair[f.menu_item-1].disabled=1;
            Frame *cell=f.cell?stack+f.cell:NULL;
            if(strip_item && o->len && o->text[o->len-1]!='\n'){
                if(stack[depth].breadcrumb)emit(o," /",2);
                whitespace.flags=0;whitespace.link=0;space=1;
            }
            int cell_tag=tag[0]=='t' && (!strcmp(tag,"td") || !strcmp(tag,"th"));
            int grid_cell=cell_tag && f.row && ci(stack[depth].tag,"tr");
            /* The table row owns its geometry. Cell wrappers must not start
             * a flow band in the middle of its tab-separated source line. */
            int row_geometry=cell || grid_cell;
            if(parent_column && !row_geometry && !tb_css_out_of_flow(css.value[CSS_POSITION])){
                stack[depth].column_text=0;
                if(o->len>stack[depth].margin_begin)f.column_item_gap=(unsigned short)(parent_column-1);
            }
            if(auto_parent){
                unsigned short *width=flex_child_width(o,auto_parent);
                const unsigned *v=css.value;
                if(*width || !(st&BLOCK) || image_tag || tb_css_out_of_flow(v[CSS_POSITION]) || grid_item(v))
                    *width=TB_CSS_FLEX_UNSUPPORTED;
                else {
                    TbColumn planned={v[CSS_WIDTH],v[CSS_MAX_WIDTH],v[CSS_ML],v[CSS_MR],pl,pr,v[CSS_SIZING]==2};
                    *width=(unsigned short)definite_child_width(&planned,v);
                }
            }
            if(parent_pair && (image_tag || !strcmp(tag,"br"))){
                TbFlexPair *pair=&o->pair[parent_pair-1];
                if(pair->tracks || pair->wrap)pair->disabled=1;
            }
            unsigned float_side=css.value[CSS_FLOAT],figure_box=0;
            TbFloatFigure *last_figure=o->figures?o->figure+o->figures-1:NULL;
            int auto_figure=!css.value[CSS_WIDTH] || css.value[CSS_WIDTH]==TB_CSS_AUTO;
            int new_figure=o->figures<TB_ART_FLOATS && !(end>a && end[-1]=='/') && !profile && !f.pre && !f.nav && !f.table &&
                !parent_pair && !f.inside_pair && !f.multi && !f.column_text && (st&BLOCK) &&
                (!disp || disp==CSS_BLOCK) && (float_side==TB_FLOAT_LEFT || float_side==TB_FLOAT_RIGHT) &&
                (auto_figure?css.value[CSS_MIN_WIDTH]<=1 || css.value[CSS_MIN_WIDTH]==TB_CSS_AUTO:css.value[CSS_WIDTH]>1) &&
                !tb_css_out_of_flow(css.value[CSS_POSITION]) && (!css.value[CSS_HEIGHT] || css.value[CSS_HEIGHT]==TB_CSS_AUTO) &&
                (!strcmp(tag,"figure") || !strcmp(tag,"div")) && (!last_figure || last_figure->after);
            if(f.body && !row_geometry && !image_tag &&
               ((st&BLOCK) || (!strcmp(tag,"body") && css.value[CSS_DISPLAY]!=CSS_INLINE))){
                const unsigned *v=css.value;
                if(v[CSS_ALIGN])f.align=v[CSS_ALIGN]==TB_ALIGN_LEFT?0:v[CSS_ALIGN];
                if(f.nav_strip && v[CSS_JUSTIFY]>TB_ALIGN_LEFT)f.align=v[CSS_JUSTIFY];
                f.font_size=computed;
                f.font_px=(unsigned char)font;
                if(v[CSS_LINE_HEIGHT]){
                    unsigned leading=v[CSS_LINE_HEIGHT];
                    f.line_height=leading==TB_CSS_AUTO?0:leading>=TB_CSS_LINE_RATIO?leading:leading-1;
                }
                unsigned content_box=f.box;int own_box=0;
                /* A block link still bounds a source line, but its padding belongs
                 * to the link run, not a second inset of the containing item. */
                if(plan_menu || flex_child || new_figure || v[CSS_WIDTH] || v[CSS_MAX_WIDTH] || v[CSS_ML] || v[CSS_MR] ||
                   (!menu_anchor && (v[CSS_PL] || v[CSS_PR])))
                    {TbColumn b={v[CSS_WIDTH],v[CSS_MAX_WIDTH],v[CSS_ML],v[CSS_MR],pl,pr,v[CSS_SIZING]==2};
                    unsigned before=f.box;
                    int page_wide=!f.inside_pair && b.width && b.width!=TB_CSS_AUTO &&
                                  (!strcmp(tag,"body") || !strcmp(tag,"main"));
                    band_box(o,&f,b,plan_menu || flex_child || f.inside_pair || new_figure || page_wide,box_cache);
                    own_box=!o->band_overflow && f.box && (f.box!=before);
                    if(new_figure && own_box)figure_box=f.box;
                    if(own_box && page_wide)o->page_box[f.box-1]=1;
                    if(plan_menu){
                        /* Once rejected, stop allocating dedicated boxes for
                         * subsequent list items. A long ordinary list cannot
                         * exhaust the whole page's box arena via this hint. */
                        TbFlexPair *pair=&o->pair[parent_pair-1];unsigned n=pair->n,side=v[CSS_FLOAT];
                        if(f.box==before || pair->menu_right ||
                           (side!=TB_FLOAT_LEFT && side!=TB_FLOAT_RIGHT) || v[CSS_CLEAR]>TB_FLOAT_NONE ||
                           tb_css_out_of_flow(v[CSS_POSITION]) || disp==CSS_FLEX || disp==CSS_GRID || v[CSS_LIST_TYPE]==CSS_NORMAL ||
                           v[CSS_WIDTH] || v[CSS_MAX_WIDTH] || v[CSS_MIN_WIDTH] || v[CSS_HEIGHT] ||
                           v[CSS_ML]>1 || v[CSS_MR]>1 || v[CSS_PL]>1 || v[CSS_PR]>1 ||
                           v[CSS_MT]>1 || v[CSS_MB]>1 || v[CSS_PT]>1 || v[CSS_PB]>1 || v[CSS_BORDER_WIDTH]>1)
                            pair->disabled=1;
                        pair->item[n]=(unsigned short)f.box;++pair->n;
                        if(side==TB_FLOAT_RIGHT)pair->menu_right=1;
                    }else if(flex_child){TbFlexPair *pair=&o->pair[parent_pair-1];unsigned n=pair->n;
                        unsigned basis=v[CSS_FLEX_BASIS];
                        unsigned grow=v[CSS_GROW]?v[CSS_GROW]-1:0;
                        unsigned shrink=v[CSS_FLEX_SHRINK]?v[CSS_FLEX_SHRINK]-1:1;
                        unsigned minimum=v[CSS_MIN_WIDTH];
                        int label=!strcmp(tag,"a") && att.href.n && !b.width && !b.max_width &&
                            !v[CSS_GROW] && !v[CSS_FLEX_SHRINK] && !minimum && !basis;
                        if(!basis || basis==TB_CSS_AUTO)basis=b.width==TB_CSS_AUTO?0:b.width;
                        /* For a single auto stretch item, the two-lane planner can
                         * reserve this item's padding before handing down its content
                         * width. Keep the existing fallback for mixed/padded bases. */
                        int padded_fill=!pair->wrap && !pair->tracks && !basis && grow && shrink &&
                            minimum==1 && (!b.max_width || b.max_width==TB_CSS_AUTO) &&
                            b.pl<TB_CSS_PERCENT && b.pr<TB_CSS_PERCENT && (b.pl>1 || b.pr>1) &&
                            v[CSS_BORDER_WIDTH]<=1;
                        if(padded_fill)basis=1; /* Actual content size is computed when both items are known. */
                        /* Wrap can fit a padded full-width border box or compute
                         * the outer basis of an auto item with one fixed child. */
                        int padded_wrap=pair->wrap==1 && !pair->fixed_height && b.ml<=1 && b.mr<=1 &&
                            b.pl<TB_CSS_PERCENT && b.pr<TB_CSS_PERCENT && v[CSS_BORDER_WIDTH]<=1 &&
                            ((basis==TB_CSS_PERCENT+100 && b.width==basis && b.border_box) ||
                             (!basis && (!minimum || minimum==TB_CSS_AUTO) &&
                              (!b.max_width || b.max_width==TB_CSS_AUTO)));
                        unsigned capacity=pair->wrap || pair->tracks?TB_FLEX_ITEMS:3;
                        unsigned order=v[CSS_ORDER]?v[CSS_ORDER]:TB_CSS_ORDER_ZERO;
                        if(pair->tracks){
                            if(order==TB_CSS_ORDER_UNKNOWN || (n>1 && (pair->grid_flags&TB_GRID_REVERSE)) ||
                               (n>1 && order<pair->last_order))pair->disabled=1;
                            if(n==1 && order<pair->last_order)pair->grid_flags|=TB_GRID_REVERSE;
                        }else if(n){
                            if(order==TB_CSS_ORDER_UNKNOWN || pair->last_order==TB_CSS_ORDER_UNKNOWN ||
                               (n>1 && (pair->grid_flags&TB_GRID_REVERSE)))pair->disabled=1;
                            if(order<pair->last_order){
                                if(n==1 && !pair->wrap)pair->grid_flags|=TB_GRID_REVERSE;
                                else pair->disabled=1;
                            }
                        }
                        pair->last_order=(unsigned short)order;
                        if(n>=capacity || f.box==before || (pair->wrap && label))pair->disabled=1;
                        if(pair->tracks){if(grid_item(v) || tb_css_out_of_flow(v[CSS_POSITION]))pair->disabled=1;}
                        else if((b.ml>=TB_CSS_EM || b.mr>=TB_CSS_EM) || grid_item(v) || tb_css_out_of_flow(v[CSS_POSITION]) ||
                                (!label && ((!padded_fill && !padded_wrap && (b.pl>1 || b.pr>1)) || basis==TB_CSS_FLEX_UNSUPPORTED ||
                                 minimum==TB_CSS_FLEX_UNSUPPORTED || grow>TB_CSS_FLEX_MAX_FACTOR ||
                                 shrink>TB_CSS_FLEX_MAX_FACTOR)))pair->disabled=1;
                        if(n<capacity){
                            if(pair->wrap && pair->fixed_height){
                                unsigned h=v[CSS_HEIGHT];
                                if(h<=1 || h>TB_FLEX_HEIGHT_MAX+1 || !basis || !clean_height_box(v) ||
                                   b.ml>1 || b.mr>1 || b.pl>1 || b.pr>1 || v[CSS_MIN_HEIGHT]>1 ||
                                   (disp && disp!=CSS_BLOCK))pair->disabled=1;
                                else pair->child_width[n]=(unsigned short)h;
                            }
                            if(pair->tracks && !(pair->grid_flags&(TB_GRID_VCENTER|TB_GRID_NO_STRETCH)) &&
                               f.image_track && f.box!=before && !fill_height && mt<=1 && mb<=1 && !grid_item(v))
                                f.track_slot=(unsigned short)((parent_pair-1)*TB_FLEX_ITEMS+n+1);
                            pair->item[n]=(unsigned short)f.box;
                            pair->margin_left[n]=(unsigned short)b.ml;
                            pair->margin_right[n]=(unsigned short)b.mr;
                            ++pair->n;
                            if(!pair->tracks){
                                if(label)++pair->links;
                                else if(!basis && f.box!=before)
                                    f.auto_item=(unsigned short)((parent_pair-1)*TB_FLEX_ITEMS+n+1);
                                pair->flex[n]=(TbFlexItem){(unsigned short)basis,
                                    (unsigned short)minimum,b.max_width,(unsigned char)grow,(unsigned char)shrink};
                                int grow_full=grow && basis==1 && b.width==TB_CSS_PERCENT+100 &&
                                    minimum && minimum!=TB_CSS_AUTO;
                                if(!v[CSS_HEIGHT] || v[CSS_HEIGHT]==TB_CSS_AUTO){
                                    if(basis==TB_CSS_PERCENT+100 || grow_full)
                                        pair->full_items|=(unsigned short)(1u<<n);
                                }
                            }
                        }}
                    if(!(new_figure && auto_figure) && !seen && f.columns<TB_ART_COLUMNS)o->column[f.columns++]=b;}
                if((v[CSS_BACKGROUND]>>24)==255 && !anchor_tag && !f.table && !f.menu_item &&
                   !tb_css_out_of_flow(v[CSS_POSITION]) && o->surfaces<TB_ART_SURFACES){
                    unsigned box=f.box!=content_box && own_box?f.box|TB_SURFACE_OWN_BOX:f.box;
                    o->surface[o->surfaces]=(TbArticleSurface){.parent=f.surface,.box=(unsigned short)box,.invisible=(unsigned char)f.visibility_hidden,.color=v[CSS_BACKGROUND]};
                    f.surface=(unsigned short)++o->surfaces;
                    f.background=0; /* Whole-block paint is not a text run. */
                }
                if(!parent_pair && !f.inside_pair && !f.menu_item && !row_geometry && !f.nav_strip &&
                   (!disp || disp==CSS_BLOCK) && !strip_list && (!strcmp(tag,"ul") || !strcmp(tag,"ol")) &&
                   v[CSS_LIST_TYPE]==CSS_NONE && v[CSS_OVERFLOW_X]==CSS_NONE && v[CSS_OVERFLOW_Y]==CSS_NONE &&
                   (!v[CSS_HEIGHT] || v[CSS_HEIGHT]==TB_CSS_AUTO) && o->pairs<TB_FLEX_PAIRS){
                    f.pair=++o->pairs;
                    o->pair[f.pair-1]=(TbFlexPair){.menu=1};
                }else if(!out_of_flow && !f.nav_strip && (v[CSS_DISPLAY]==CSS_FLEX || v[CSS_DISPLAY]==CSS_GRID)){
                    unsigned tracks=v[CSS_DISPLAY]==CSS_GRID?v[CSS_GRID_TRACKS]:0;
                    int between=v[CSS_JUSTIFY]==TB_JUSTIFY_BETWEEN && v[CSS_DISPLAY]==CSS_FLEX;
                    unsigned cross=v[CSS_ALIGN_CONTENT];
                    int eligible=v[CSS_DISPLAY]==CSS_GRID?!grid_areas && tracks && tracks!=TB_CSS_GRID_UNSUPPORTED &&
                        (tracks&TB_CSS_GRID_TRIPLE_MASK)!=TB_CSS_GRID_TRIPLE && !(tracks&TB_CSS_GRID_PX_COLUMN && !(tracks>>16)) && !v[CSS_GRID_CONFIG] && !cross && !v[CSS_GRID_ROWS] &&
                        (!v[CSS_HEIGHT] || v[CSS_HEIGHT]==TB_CSS_AUTO) && v[CSS_ROW_GAP]!=TB_CSS_AUTO && v[CSS_ALIGN_ITEMS]<=TB_ALIGN_CENTER &&
                        v[CSS_GRID_AUTO_COLUMNS]<=1 && v[CSS_JUSTIFY]<=TB_ALIGN_CENTER:v[CSS_DIRECTION]<=1 &&
                        (between?(v[CSS_WRAP]<=1 && !v[CSS_GRID_CONFIG] && !cross && v[CSS_ALIGN_ITEMS]<=TB_ALIGN_LEFT &&
                                  (!v[CSS_HEIGHT] || v[CSS_HEIGHT]==TB_CSS_AUTO)):
                        (v[CSS_WRAP]<=1 || ((v[CSS_WRAP]==2 || (v[CSS_WRAP]==3 && has_height)) && v[CSS_JUSTIFY]<=TB_ALIGN_CENTER && v[CSS_ROW_GAP]!=TB_CSS_AUTO)));
                    int natural_column=v[CSS_DISPLAY]==CSS_FLEX && v[CSS_DIRECTION]==TB_CSS_FLEX_COLUMN &&
                        v[CSS_WRAP]<=1 && v[CSS_JUSTIFY]<=TB_ALIGN_LEFT && !v[CSS_GRID_CONFIG] && !cross && !v[CSS_ALIGN_ITEMS] &&
                        (!v[CSS_HEIGHT] || v[CSS_HEIGHT]==TB_CSS_AUTO) && v[CSS_ROW_GAP]!=TB_CSS_AUTO;
                    if(natural_column){
                        /* Same block geometry and source order, with gaps at direct item boundaries. */
                        f.column_gap=(unsigned short)(v[CSS_ROW_GAP]?v[CSS_ROW_GAP]:1);
                    }else{
                        unsigned enclosing=f.inside_pair;
                        if(enclosing && f.auto_item && v[CSS_DISPLAY]==CSS_FLEX &&
                           v[CSS_DIRECTION]<=TB_CSS_FLEX_ROW_REVERSE && v[CSS_WRAP]<=1 &&
                           !v[CSS_GRID_CONFIG] && !cross && !v[CSS_ALIGN_ITEMS] && !v[CSS_JUSTIFY]){
                            /* Preserve the existing exact-fit single-child wrapper path. */
                            o->pair[enclosing-1].single_child_flex|=(unsigned short)(1u<<((f.auto_item-1)%TB_FLEX_ITEMS));
                        }
                        /* Only a potential full-row ancestor can leave room for
                         * another top-level axis. The layout checks its final items. */
                        const TbFlexPair *outer=enclosing?o->pair+enclosing-1:NULL;
                        int can_nest=0;
                        if(outer && (v[CSS_JUSTIFY]<=TB_ALIGN_CENTER || between)){
                            if(outer->wrap)can_nest=!outer->disabled && outer->n &&
                                ((outer->full_items&(1u<<(outer->n-1))) || (between && outer->n==1));
                            else can_nest=v[CSS_WRAP]<=1 && (!outer->parent_pair ||
                                o->pair[outer->parent_pair-1].wrap);
                        }
                        if(o->pairs<TB_FLEX_PAIRS && eligible && (!outer || can_nest)){
                            f.pair=f.inside_pair=++o->pairs;
                            o->pair[f.pair-1]=(TbFlexPair){
                                .parent_pair=(unsigned short)enclosing,
                                .gap=v[CSS_GAP]==TB_CSS_AUTO?TB_CSS_AUTO:v[CSS_GAP]?v[CSS_GAP]-1:0,
                                .justify=(unsigned short)v[CSS_JUSTIFY],.tracks=tracks,
                                .grid_flags=tracks?(v[CSS_ALIGN_ITEMS]==TB_ALIGN_CENTER?TB_GRID_VCENTER:grid_start?TB_GRID_NO_STRETCH:0):0,
                                .wrap=v[CSS_DISPLAY]==CSS_FLEX && v[CSS_WRAP]>1?v[CSS_WRAP]-1:0,
                                .cross_pack=(unsigned char)(cross>=TB_ALIGN_CONTENT_BETWEEN && cross<TB_ALIGN_CONTENT_OTHER?cross:0),
                                .cross_surface=(unsigned char)(f.surface!=stack[depth].surface?f.surface:0),
                                .fixed_height=(!tracks && v[CSS_WRAP]>1 && has_height)?
                                    (!enclosing && v[CSS_HEIGHT]>1 && v[CSS_HEIGHT]<=TB_FLEX_HEIGHT_MAX+1 &&
                                     clean_height_box(v) && v[CSS_MIN_HEIGHT]<=1 && pl<=1 && pr<=1 &&
                                     v[CSS_ALIGN_ITEMS]<=TB_ALIGN_LEFT && !v[CSS_GRID_CONFIG] && cross<TB_ALIGN_CONTENT_OTHER?
                                     v[CSS_HEIGHT]:TB_CSS_AUTO):0,
                                .row_gap=v[CSS_ROW_GAP] && v[CSS_ROW_GAP]!=TB_CSS_AUTO?v[CSS_ROW_GAP]-1:0};
                        }
                    }
                }
            }
            int list_tag=!strcmp(tag,"ol") || !strcmp(tag,"ul"),multi_item=0;
            if(f.multi){
                TbMulticol *m=o->multi+f.multi-1;
                if(!(m->state&MULTI_BAD)){
                    /* This planner cannot fragment a nested multicol context. */
                    unsigned w=css.value[CSS_MULTI_WIDTH],n=css.value[CSS_MULTI_COUNT];
                    if(n!=1 && ((w && w!=TB_CSS_MULTI_AUTO) || (n>1 && n!=TB_CSS_MULTI_AUTO)))
                        m->state|=MULTI_BAD;
                    if(f.multi_role==MULTI_WRAPPER && list_tag && !(m->state&MULTI_HAS_LIST)){
                        m->state|=MULTI_HAS_LIST;f.multi_role=MULTI_LIST;m->list_box=(unsigned short)f.box;
                        if(!multicol_list_box(o,f.box,m->box,1) || f.nav_strip || f.pair || f.margin_top || f.margin_bottom || f.vertical_top || f.vertical_bottom ||
                           css.value[CSS_MULTI_SPAN]==2 || (disp && disp!=CSS_BLOCK))m->state|=MULTI_BAD;
                    }else if((f.multi_role==MULTI_LIST || f.multi_role==MULTI_ROOT_LIST) && li && (st&ITEM) && (st&BLOCK)){
                        f.multi_role=MULTI_ITEM;multi_item=1;
                    }else if(f.multi_role!=MULTI_ITEM || (st&BLOCK) || image_tag || detail || !strcmp(tag,"input"))m->state|=MULTI_BAD;
                    if((f.multi_role==MULTI_ITEM && (!multicol_list_box(o,f.box,m->list_box,0) || f.pre || f.margin_top || f.margin_bottom || f.vertical_top || f.vertical_bottom ||
                        tb_css_out_of_flow(css.value[CSS_POSITION]) || css.value[CSS_FLOAT]>TB_FLOAT_NONE ||
                        (css.value[CSS_HEIGHT] && css.value[CSS_HEIGHT]!=TB_CSS_AUTO) ||
                        css.value[CSS_MULTI_SPAN]==2)))m->state|=MULTI_BAD;
                }
            }else if(!profile && !f.nav && !f.pre && !f.table && !f.inside_pair && !parent_pair && !f.pair &&
                     (list_tag || !strcmp(tag,"div") || !strcmp(tag,"section")) &&
                     (st&BLOCK) && (!disp || disp==CSS_BLOCK) && !tb_css_out_of_flow(css.value[CSS_POSITION]) &&
                     css.value[CSS_FLOAT]<=TB_FLOAT_NONE && (!css.value[CSS_HEIGHT] || css.value[CSS_HEIGHT]==TB_CSS_AUTO) &&
                     o->multicol<TB_MULTI_GROUPS){
                unsigned w=css.value[CSS_MULTI_WIDTH],n=css.value[CSS_MULTI_COUNT];
                if(w==TB_CSS_MULTI_AUTO)w=0;
                if(n==TB_CSS_MULTI_AUTO)n=0;
                if(n!=1 && (w || n>1) && multi_gap!=TB_CSS_AUTO){
                    unsigned basis=computed?computed-1:(TB_READER_FONT_SIZE<<16);
                    if(w){w=(tb_css_font_size(w,basis,root_font)+32768u)>>16;if(!w)w=1;}
                    unsigned gap=(!multi_gap || multi_gap==TB_CSS_GAP_NORMAL)?(basis+32768u)>>16:multi_gap-1;
                    if(gap<4096){
                        o->multi[o->multicol]=(TbMulticol){.box=(unsigned short)f.box,
                            .list_box=(unsigned short)f.box,.width=(unsigned short)w,.gap=(unsigned short)gap,
                            .count=(unsigned short)n,.state=(unsigned char)(list_tag?MULTI_HAS_LIST:0)};
                        f.multi=(unsigned char)++o->multicol;f.multi_role=list_tag?MULTI_ROOT_LIST:MULTI_WRAPPER;
                    }
                }
            }
            if(((st&ITEM) && !f.nav) || !strcmp(tag,"br") || image_tag || !strcmp(tag,"blockquote"))column_content(o,f.columns,&seen);
            int table_tag=tag[0]=='t' && !strcmp(tag,"table");
            if(!strcmp(tag,"br")){
                if(f.paint_scope){
                    TbPaintGrid *grid=o->paint_grid+f.paint_scope-1;
                    if(stack[depth].paint_grid || grid->height)grid->n=255;
                }
                if(cell)table_row(o,cell->row)->unsupported=1;
                flush_cell_break(o,cell);
                if(!picture_break)emit(o,"\r\n",2);
                space=0;continue;
            }
            if(table_tag){f.cell=0;cell=NULL;}
            if(st&BLOCK) {
                if(f.pair && !f.table && !o->pair[f.pair-1].menu &&
                   (!css.value[CSS_HEIGHT] || css.value[CSS_HEIGHT]==TB_CSS_AUTO)){
                    if(mt>1 && mt<TB_CSS_PERCENT){f.margin_top=(unsigned short)(mt-1);st&=~BEFORE;}
                    if(mb>1 && mb<TB_CSS_PERCENT){f.margin_bottom=(unsigned short)(mb-1);st&=~AFTER;}
                    f.style=st;
                }
                if(!grid_cell)block_lines(o,cell,(st&BEFORE)?2:1);
                space=0;
                f.margin_begin=(unsigned short)o->len;
                if(viewport_item){
                    owner->track_tail=(unsigned short)(o->len+1u);
                    if(viewport_item==3 && f.surface!=owner->surface)owner->viewport_surface=(unsigned char)f.surface;
                    if(viewport_item==4)f.track_cut=owner->track_tail;
                }
                if(owner->image_track && owner->track_item==4){
                    owner->track_tail=(unsigned short)(o->len+1u);
                    if(owner->track_slot && owner->track_mark)f.track_cut=owner->track_tail;
                }
                f.margin_pairs=(unsigned short)o->pairs;
                if(last_figure && last_figure->after && !last_figure->limit){
                    unsigned clear=css.value[CSS_CLEAR];
                    if(float_side>TB_FLOAT_NONE || clear==last_figure->side || clear==TB_FLOAT_OTHER ||
                       f.pair || f.multi_role==MULTI_LIST || table_tag || detail || tb_css_out_of_flow(css.value[CSS_POSITION]) ||
                       css.value[CSS_OVERFLOW_X]>1 || css.value[CSS_OVERFLOW_Y]>1)
                        last_figure->limit=(unsigned short)o->len;
                }
                if(figure_box)o->figure[o->figures++]=(TbFloatFigure){(unsigned short)o->len,0,0,
                    (unsigned short)figure_box,0,(unsigned char)depth,(unsigned char)float_side};
            }
            if(disp==CSS_GRID && owner->paint_grid && !grid_item(css.value) && (st&BLOCK) &&
               !out_of_flow && !f.inside_pair && !f.table && !f.multi && !f.pre && !f.nav &&
               f.box==owner->box && f.surface==owner->surface && !f.margin_top && !f.vertical_top &&
               !css.value[CSS_WIDTH] && !css.value[CSS_MAX_WIDTH] && !css.value[CSS_MIN_WIDTH] &&
               css.value[CSS_ORDER]<=TB_CSS_ORDER_ZERO && o->boxes<TB_ART_BOXES && !o->band_overflow){
                TbPaintGrid *outer=o->paint_grid+owner->paint_grid-1;
                const TbPaintItem *peer=outer->item+3;
                int peer_first=outer->n==4 && !peer->row && !peer->zero &&
                    peer->end==o->len && peer->end>peer->begin;
                if(outer->mode==TB_PAINT_GRID_MEDIA && (outer->n==3 || peer_first) && !outer->tail_box){
                    outer->n=3;
                    finish_paint_grid(o,owner,peer_first?peer->begin:o->len);
                    if(outer->n==3 && !outer->surface){
                        /* Keep the explicit rows separate from the auto row. */
                        band_box(o,&f,(TbColumn){0},1,box_cache);
                        outer->tail_box=(unsigned short)f.box;
                        outer->tail_right=(unsigned char)peer_first;
                        if(peer_first)outer->n=4;
                        f.paint_scope=0;
                    }else outer->n=255;
                }
            }
            if(f.paint_scope){
                TbPaintGrid *p=o->paint_grid+f.paint_scope-1;
                if(p->tail_box && owner->paint_grid && (p->n!=3 || grid_item(css.value)))p->n=255;
                const unsigned *v=css.value;
                unsigned w=v[CSS_WIDTH],h=v[CSS_HEIGHT];
                unsigned surface=f.surface!=owner->surface?f.surface:0;
                int single=p->mode==TB_PAINT_GRID_SINGLE,media=p->mode==TB_PAINT_GRID_MEDIA;
                if(p->n==255){
                    /* Keep the fallback source path for the rest of the group. */
                }else if(p->mode==TB_PAINT_GRID_REPEAT_ROWS){
                    unsigned rows=tb_css_grid_repeat_lines(v[CSS_GRID_ROW_START],v[CSS_GRID_ROW_END]);
                    int direct=owner->paint_grid==f.paint_scope;
                    int wrapper=owner->paint_item && owner->position<=TB_POSITION_STATIC && depth &&
                        stack[depth-1].paint_grid==f.paint_scope &&
                        !p->item[owner->paint_item-1].margin_bottom;
                    int overlay=out_of_flow && (p->track[1]&TB_PAINT_REPEAT_POSITIONED) && (direct || wrapper) &&
                        f.position==TB_POSITION_ABSOLUTE && v[CSS_INSET]==1 && (v[CSS_BACKGROUND]>>24)==255 &&
                        o->surfaces<TB_ART_SURFACES && (rows&127u)<TB_REPEAT_LINE_SPAN && (rows>>7)<TB_REPEAT_LINE_SPAN;
                    if(p->n>=TB_PAINT_GRID_CELLS || rows==TB_REPEAT_LINE_INVALID || strcmp(tag,"div") ||
                       (disp && disp!=CSS_BLOCK) || (!overlay && (!direct || out_of_flow ||
                        f.position>TB_POSITION_STATIC || ((v[CSS_BACKGROUND]>>24)==255 && !surface))) ||
                       v[CSS_GRID_COLUMN_START] || v[CSS_GRID_COLUMN_END] || v[CSS_GRID_ITEM] || v[CSS_OPACITY]>1 ||
                       (w && w!=TB_CSS_AUTO) || (h && h!=TB_CSS_AUTO) || v[CSS_MIN_WIDTH]>1 || v[CSS_MIN_HEIGHT]>1 ||
                       (v[CSS_MAX_WIDTH] && v[CSS_MAX_WIDTH]!=TB_CSS_AUTO) || !uncapped_height(v) ||
                       v[CSS_MT]>1 || v[CSS_MB]>1 || v[CSS_ML]>1 || v[CSS_MR]>1 || pl>1 || pr>1 ||
                       v[CSS_PT]>1 || v[CSS_PB]>1 || v[CSS_BORDER_WIDTH]>1 || v[CSS_RADIUS]>1 || v[CSS_CLIP] ||
                       v[CSS_CLIP_PATH] || v[CSS_FLOAT]>TB_FLOAT_NONE || v[CSS_OVERFLOW_X]>1 || v[CSS_OVERFLOW_Y]>1 ||
                       (v[CSS_ORDER] && v[CSS_ORDER]!=TB_CSS_ORDER_ZERO))p->n=255;
                    else{
                        if(overlay){
                            unsigned parent=direct?owner->surface:stack[depth-1].surface;
                            o->surface[o->surfaces]=(TbArticleSurface){.parent=(unsigned short)parent,
                                .box=(unsigned short)f.box,.invisible=(unsigned char)f.visibility_hidden,.color=v[CSS_BACKGROUND]};
                            f.surface=(unsigned short)++o->surfaces;
                            surface=f.surface;
                        }
                        p->item[p->n++]=(TbPaintItem){.begin=(unsigned short)o->len,.end=(unsigned short)o->len,
                            .row=(unsigned char)((rows&63u)<<2),.zero=(unsigned char)(rows>>6),
                            .surface=(unsigned char)surface,.margin_bottom=overlay?TB_REPEAT_PAINT_OVERLAY:0};
                        f.paint_item=p->n;
                    }
                }else if(p->mode==TB_PAINT_GRID_REPEAT && out_of_flow){
                    unsigned columns=tb_css_grid_repeat_lines(v[CSS_GRID_COLUMN_START],v[CSS_GRID_COLUMN_END]);
                    int row=tb_css_grid_single_row(v[CSS_GRID_ROW_START],v[CSS_GRID_ROW_END]);
                    int direct=owner->paint_grid==f.paint_scope;
                    int one_wrapper=owner->paint_item && owner->position<=TB_POSITION_STATIC && depth>0 &&
                        stack[depth-1].paint_grid==f.paint_scope &&
                        p->item[owner->paint_item-1].margin_bottom==TB_REPEAT_PAINT_HEIGHT;
                    if(!(p->track[1]&TB_PAINT_REPEAT_POSITIONED) || (!direct && !one_wrapper) ||
                       f.position!=TB_POSITION_ABSOLUTE || v[CSS_INSET]!=1 || p->n>=TB_PAINT_GRID_CELLS ||
                       (disp && disp!=CSS_BLOCK) || strcmp(tag,"div") || row || columns==TB_REPEAT_LINE_INVALID ||
                       (columns&127u)>=TB_REPEAT_LINE_SPAN || (columns>>7)>=TB_REPEAT_LINE_SPAN ||
                       (v[CSS_BACKGROUND]>>24)!=255 || o->surfaces==TB_ART_SURFACES || v[CSS_OPACITY]>1 ||
                       (w && w!=TB_CSS_AUTO) || (h && h!=TB_CSS_AUTO) || v[CSS_MIN_WIDTH]>1 || v[CSS_MIN_HEIGHT]>1 ||
                       (v[CSS_MAX_WIDTH] && v[CSS_MAX_WIDTH]!=TB_CSS_AUTO) || !uncapped_height(v) ||
                       v[CSS_MT]>1 || v[CSS_MB]>1 || v[CSS_ML]>1 || v[CSS_MR]>1 ||
                       pl>1 || pr>1 || v[CSS_PT]>1 || v[CSS_PB]>1 || v[CSS_BORDER_WIDTH]>1 ||
                       v[CSS_RADIUS]>1 || v[CSS_CLIP] || v[CSS_CLIP_PATH] || v[CSS_GRID_ITEM] ||
                       v[CSS_OVERFLOW_X]>1 || v[CSS_OVERFLOW_Y]>1){p->n=255;}
                    else{
                        o->surface[o->surfaces]=(TbArticleSurface){.parent=direct?owner->surface:stack[depth-1].surface,
                            .box=(unsigned short)f.box,.invisible=(unsigned char)f.visibility_hidden,.color=v[CSS_BACKGROUND]};
                        f.surface=(unsigned short)++o->surfaces;
                        p->item[p->n++]=(TbPaintItem){.begin=(unsigned short)o->len,.end=(unsigned short)o->len,
                            .row=(unsigned char)((columns&63u)<<2),.zero=(unsigned char)(columns>>6),
                            .surface=(unsigned char)f.surface,.margin_bottom=TB_REPEAT_PAINT_OVERLAY};
                        f.paint_item=p->n;
                    }
                }else if(!owner->paint_grid){
                    int plain_block=(single || media) && (st&BLOCK) && (disp==0 || disp==CSS_BLOCK) &&
                        (!strcmp(tag,"p") || !strcmp(tag,"div")) && clean_height_box(v) &&
                        !f.pair && !f.pre && (w==0 || w==TB_CSS_AUTO) && (h==0 || h==TB_CSS_AUTO) &&
                        v[CSS_MIN_HEIGHT]<=1 && !tb_css_out_of_flow(v[CSS_POSITION]) && !f.margin_top && !f.margin_bottom;
                    int media_image=media && image_tag && owner->paint_item && (!disp || disp==CSS_INLINE || disp==CSS_BLOCK) &&
                        clean_height_box(v) && !out_of_flow && !w && !h &&
                        (!v[CSS_MAX_WIDTH] || v[CSS_MAX_WIDTH]==TB_CSS_PERCENT+100u || v[CSS_MAX_WIDTH]==TB_CSS_AUTO) &&
                        v[CSS_ML]<=1 && v[CSS_MR]<=1 && pl<=1 && pr<=1 && v[CSS_OBJECT_FIT]!=TB_CSS_FIT_COVER;
                    if(media_image)f.track_cut=owner->track_cut;
                    else if((owner->paint_item && p->mode==TB_PAINT_GRID_REPEAT &&
                        p->item[owner->paint_item-1].margin_bottom==TB_REPEAT_PAINT_OVERLAY) ||
                       ((st&(BLOCK|PRE)) && !plain_block) || (disp && disp!=CSS_INLINE && !plain_block) || image_tag || detail ||
                       !strcmp(tag,"input") || f.box!=owner->box || f.surface!=owner->surface ||
                       font!=(owner->font_px?owner->font_px:TB_READER_FONT_SIZE) ||
                       f.line_height!=owner->line_height || f.align!=owner->align || f.tab_size!=owner->tab_size)
                        p->n=255;
                }else{
                    unsigned row=single?tb_css_grid_single_row(v[CSS_GRID_ROW_START],v[CSS_GRID_ROW_END]):
                        tb_css_grid_position(owner->grid_rows,owner->grid_areas,
                            v[CSS_GRID_ROW_START],v[CSS_GRID_ROW_END],0,p->height!=0);
                    int repeat=p->mode==TB_PAINT_GRID_REPEAT;
                    unsigned col=repeat?tb_css_grid_repeat_lines(v[CSS_GRID_COLUMN_START],v[CSS_GRID_COLUMN_END]):
                        tb_css_grid_position(owner->grid_columns,owner->grid_areas,
                            v[CSS_GRID_COLUMN_START],v[CSS_GRID_COLUMN_END],1,p->height!=0);
                    if(!p->height){
                        int fixed_paint=repeat && h>1 && h<=TB_FLEX_HEIGHT_MAX+1u;
                        unsigned pt=tb_css_font_length(v[CSS_PT],font),pb=tb_css_font_length(v[CSS_PB],font);
                        int edges=single?v[CSS_MT]<=256 && v[CSS_MB]<=256 && v[CSS_BORDER_WIDTH]<=1 &&
                            v[CSS_OVERFLOW_X]<=1 && v[CSS_OVERFLOW_Y]<=1 && v[CSS_FLOAT]<=TB_FLOAT_NONE &&
                            !tb_css_out_of_flow(v[CSS_POSITION]) && uncapped_height(v):clean_block_edges(v);
                        if(p->n>=TB_PAINT_GRID_CELLS || (!(st&BLOCK) && !(media && anchor_tag)) || (disp && disp!=CSS_BLOCK) || !edges ||
                           pl>65 || pr>65 || pt>65 || pb>65 || v[CSS_ML]>1 || v[CSS_MR]>1 || v[CSS_MIN_WIDTH]>1 ||
                           (v[CSS_MAX_WIDTH] && v[CSS_MAX_WIDTH]!=TB_CSS_AUTO) || v[CSS_MIN_HEIGHT]>1 ||
                           (v[CSS_ORDER] && v[CSS_ORDER]!=TB_CSS_ORDER_ZERO) || v[CSS_GRID_ITEM] ||
                           row==TB_CSS_GRID_LINE_OTHER || col==(repeat?TB_REPEAT_LINE_INVALID:TB_CSS_GRID_LINE_OTHER) ||
                           (single && col>1) || (repeat && row>TB_PAINT_GRID_ROWS) ||
                           (w && w!=TB_CSS_AUTO) || (h && h!=TB_CSS_AUTO && !fixed_paint) ||
                           (fixed_paint && (pl>1 || pr>1 || pt>1 || pb>1)) || (anchor_tag && !media) || image_tag || v[CSS_OPACITY]>1 ||
                           ((v[CSS_BACKGROUND]>>24)==255 && !surface))p->n=255;
                        else{
                            if(repeat){
                                row|=(col&63u)<<2;
                                if(f.position>TB_POSITION_STATIC || v[CSS_OPACITY]>1)
                                    p->track[1]|=TB_PAINT_REPEAT_STACKING;
                            }
                            p->item[p->n++]=(TbPaintItem){(unsigned short)((pl?pl-1:0)|((pr?pr-1:0)<<8)),
                                (unsigned short)(fixed_paint?h-1:(pt?pt-1:0)|((pb?pb-1:0)<<8)),
                                (unsigned short)o->len,(unsigned short)o->len,
                                (unsigned char)surface,(unsigned char)row,(unsigned char)(single?f.margin_top:repeat?col>>6:col),
                                (unsigned char)(single?f.margin_bottom:fixed_paint)};
                            if(!single)f.vertical_top=f.vertical_bottom=0;
                            if(media && !(st&BLOCK)){st|=BLOCK;f.style=st;}
                            f.paint_item=p->n;
                            f.track_cut=(unsigned short)(o->len+1u);
                        }
                    }else if(p->n>=p->rows || !(st&BLOCK) || (disp && disp!=CSS_BLOCK) ||
                       !clean_height_box(v) || pl>1 || pr>1 || v[CSS_ML]>1 || v[CSS_MR]>1 || v[CSS_MIN_WIDTH]>1 ||
                       (v[CSS_MAX_WIDTH] && v[CSS_MAX_WIDTH]!=TB_CSS_AUTO) || v[CSS_MIN_HEIGHT]>1 ||
                       (v[CSS_ORDER] && v[CSS_ORDER]!=TB_CSS_ORDER_ZERO) || v[CSS_GRID_ITEM] ||
                       col>1 || row==TB_CSS_GRID_LINE_OTHER ||
                       (w!=TB_CSS_AUTO && w>TB_CSS_GRID_PX_MASK+1u) || (h!=TB_CSS_AUTO && h>TB_CSS_GRID_PX_MASK+1u) ||
                       anchor_tag || image_tag || v[CSS_OPACITY]>1 ||
                       ((v[CSS_BACKGROUND]>>24)==255 && !surface))p->n=255;
                    else {
                        /* An explicit zero-size row has no paint, but owns its track. */
                        if(w==1 || h==1)surface=0;
                        p->item[p->n++]=(TbPaintItem){w>1 && w<TB_CSS_AUTO?(unsigned short)(w-1):0,
                            h>1 && h<TB_CSS_AUTO?(unsigned short)(h-1):0,(unsigned short)o->len,(unsigned short)o->len,(unsigned char)surface,
                            (unsigned char)row,(unsigned char)(w==1 || h==1),0};
                        f.paint_item=p->n;
                        f.track_cut=(unsigned short)(o->len+1u);
                    }
                }
            }
            if(!f.paint_scope && disp==CSS_GRID && !parent_pair && (!f.inside_pair || f.inside_pair==f.pair) && !f.table && !f.pre && !f.nav &&
                     !f.multi && !row_geometry && !owner->viewport_rows && !owner->column_gap && !f.column_item_gap &&
                     o->paint_grids<TB_PAINT_GRIDS){
                const unsigned *v=css.value;
                unsigned h=v[CSS_HEIGHT],gap=v[CSS_ROW_GAP],mode=v[CSS_ALIGN_CONTENT];
                unsigned tracks=v[CSS_GRID_TRACKS],col_gap=v[CSS_GAP];
                unsigned area_rows=tb_css_grid_area_size(grid_areas,0);
                unsigned area_cols=tb_css_grid_area_size(grid_areas,1);
                int media=(tracks&TB_CSS_GRID_FIT_MASK)==TB_CSS_GRID_FIT && area_cols==2 && area_rows==2 &&
                    (!vertical_tracks || vertical_tracks==TB_CSS_GRID_INTRINSIC_ROWS) && (!h || h==TB_CSS_AUTO) && !mode &&
                    col_gap<=TB_FLEX_HEIGHT_MAX+1u;
                int natural=(tracks&TB_CSS_GRID_TRIPLE_MASK)==TB_CSS_GRID_TRIPLE &&
                    (!h || h==TB_CSS_AUTO) && !vertical_tracks && col_gap<=TB_FLEX_HEIGHT_MAX+1u && !mode &&
                    area_rows<=TB_PAINT_GRID_ROWS && area_cols<=3;
                int fixed=tracks>=TB_CSS_GRID_PX_COLUMN && tracks<=TB_CSS_GRID_PX_COLUMN+TB_CSS_GRID_PX_MASK &&
                    (vertical_tracks&TB_CSS_GRID_PX_ROWS) && h>1 && h<=TB_FLEX_HEIGHT_MAX+1u && area_cols<=1 &&
                    area_rows<=1u+!!(vertical_tracks&(TB_CSS_GRID_PX_MASK<<10))+!!(vertical_tracks&(TB_CSS_GRID_PX_MASK<<20));
                int fit_rows;
                unsigned elastic_rows=tb_css_grid_auto_minimum(vertical_tracks,&fit_rows);
                int repeat_rows=(elastic_rows || (vertical_tracks&TB_CSS_GRID_FIXED_REPEAT_MASK)==TB_CSS_GRID_FIXED_REPEAT) &&
                    (!tracks || (tracks>=TB_CSS_GRID_PX_COLUMN && tracks<=TB_CSS_GRID_PX_COLUMN+TB_CSS_GRID_PX_MASK)) &&
                    h>1 && h<=TB_FLEX_HEIGHT_MAX+1u && !grid_areas &&
                    (mode<=TB_ALIGN_CONTENT_NORMAL || mode==TB_ALIGN_CONTENT_START) &&
                    f.position<=TB_POSITION_RELATIVE && v[CSS_INSET]<=1 && !v[CSS_CLIP] && !v[CSS_CLIP_PATH] &&
                    (!v[CSS_JUSTIFY] || v[CSS_JUSTIFY]==TB_ALIGN_LEFT);
                int single=(!tracks || (tracks>=TB_CSS_GRID_PX_COLUMN && tracks<=TB_CSS_GRID_PX_COLUMN+TB_CSS_GRID_PX_MASK)) &&
                    (!h || h==TB_CSS_AUTO) && !vertical_tracks && !grid_areas && !mode;
                unsigned implicit=v[CSS_GRID_AUTO_COLUMNS];
                int fit;
                unsigned elastic=tb_css_grid_auto_minimum(tracks,&fit);
                int repeat=(elastic || (tracks&TB_CSS_GRID_FIXED_REPEAT_MASK)==TB_CSS_GRID_FIXED_REPEAT) &&
                    (!h || h==TB_CSS_AUTO) && !vertical_tracks && !grid_areas && !mode &&
                    col_gap<=TB_FLEX_HEIGHT_MAX+1u;
                int edges=(repeat || repeat_rows)?v[CSS_PT]<=1 && v[CSS_PB]<=1 && v[CSS_MT]<=256 && v[CSS_MB]<=256 &&
                    clean_unmargined_edges(v):clean_height_box(v);
                if((media || natural || fixed || single || repeat || repeat_rows) && (!f.pair || (repeat && elastic)) && (st&BLOCK) && edges &&
                   gap<=TB_FLEX_HEIGHT_MAX+1u && mode<TB_ALIGN_CONTENT_OTHER &&
                   !v[CSS_GRID_CONFIG] && (implicit<=1 || (repeat && implicit!=TB_CSS_AUTO)) &&
                   !v[CSS_ALIGN_ITEMS] && v[CSS_JUSTIFY]<=TB_ALIGN_LEFT &&
                   v[CSS_MIN_HEIGHT]<=1 && pl<=1 && pr<=1 && v[CSS_OPACITY]<=1 &&
                   (!o->len || o->text[o->len-1]=='\n')){
                    TbPaintGrid *p=o->paint_grid+o->paint_grids++;
                    *p=(TbPaintGrid){.at=(unsigned short)o->len,.box=(unsigned short)f.box,
                        .height=(unsigned short)(fixed || repeat_rows?h-1u:0),.gap=(unsigned short)(gap?gap-1u:0),
                        .width=(unsigned short)((fixed || single || repeat_rows)?tracks&TB_CSS_GRID_PX_MASK:col_gap?col_gap-1u:0),
                        .marks=(unsigned short)o->count,.surface=(unsigned char)(f.surface!=owner->surface?f.surface:0),
                        .mode=(unsigned char)(single?TB_PAINT_GRID_SINGLE:repeat?TB_PAINT_GRID_REPEAT:
                            repeat_rows?TB_PAINT_GRID_REPEAT_ROWS:media?TB_PAINT_GRID_MEDIA:mode)};
                    if(repeat_rows){
                        if(elastic_rows){
                            p->track[0]=(unsigned short)(elastic_rows-1u);
                            p->track[1]=TB_PAINT_REPEAT_FLEX|(fit_rows?TB_PAINT_REPEAT_FIT:0);
                        }else{
                            p->track[0]=(unsigned short)(vertical_tracks&TB_CSS_GRID_PX_MASK);
                            if(vertical_tracks&TB_CSS_GRID_FIXED_REPEAT_FIT)p->track[1]=TB_PAINT_REPEAT_FIT;
                        }
                        f.margin_top=(unsigned short)(mt?mt-1u:0);
                        f.margin_bottom=(unsigned short)(mb?mb-1u:0);
                        if(f.position==TB_POSITION_RELATIVE)p->track[1]|=TB_PAINT_REPEAT_POSITIONED;
                    }
                    if(repeat){
                        p->track[2]=(unsigned short)(implicit>1?implicit-1u:0);
                        f.margin_top=(unsigned short)(mt?mt-1:0);
                        f.margin_bottom=(unsigned short)(mb?mb-1:0);
                        if(elastic){
                            p->track[0]=(unsigned short)(elastic-1u);
                            p->track[1]=TB_PAINT_REPEAT_FLEX|(fit?TB_PAINT_REPEAT_FIT:0);
                        }else{
                            p->track[0]=(unsigned short)(tracks&TB_CSS_GRID_PX_MASK);
                            p->track[1]=tracks&TB_CSS_GRID_FIXED_REPEAT_FIT?TB_PAINT_REPEAT_FIT:0;
                        }
                        if(f.position==TB_POSITION_RELATIVE && v[CSS_INSET]<=1)
                            p->track[1]|=TB_PAINT_REPEAT_POSITIONED;
                    }
                    if(media){
                        p->track[!!(tracks&TB_CSS_GRID_FIT_RIGHT)]=(unsigned short)(tracks&TB_CSS_GRID_PX_MASK);
                        p->track[2]=(unsigned short)(vertical_tracks==TB_CSS_GRID_INTRINSIC_ROWS);
                        p->rows=2;
                    }
                    if(natural){
                        tb_css_grid_three_tracks(tracks,p->track);
                        unsigned rows=tb_css_grid_axis_size(grid_rows);
                        p->rows=(unsigned char)(area_rows>rows?area_rows:rows);
                    }
                    while(fixed && p->rows<TB_PAINT_GRID_ROWS && (vertical_tracks&TB_CSS_GRID_PX_MASK)){
                        p->track[p->rows++]=(unsigned short)(vertical_tracks&TB_CSS_GRID_PX_MASK);
                        vertical_tracks>>=10;
                    }
                    f.paint_scope=f.paint_grid=(unsigned char)o->paint_grids;
                    f.grid_columns=(unsigned char)grid_columns;
                    f.grid_rows=(unsigned char)grid_rows;
                    f.grid_areas=(unsigned char)grid_areas;
                }
            }
            if(multi_item){
                TbMulticol *m=o->multi+f.multi-1;
                if(!(m->state&MULTI_BAD)){
                    if(!m->n)m->first=(unsigned short)o->len;
                    else if(o->len-m->first>=TB_MULTI_BYTES || !multicol_item_row(o,m->last,o->len))m->state|=MULTI_BAD;
                    m->last=(unsigned short)o->len;
                    ++m->n;
                }
            }
            if(list_tag) {f.list=depth+1;f.ordinal=0;}
            if(((st&ITEM) && !f.nav) || !strcmp(tag,"blockquote"))band_content(o,&f);
            if(table_tag){
                if(f.table && f.table<=o->table_rows)o->table_row[f.table-1].unsupported=1;
                if(!f.table)f.table=o->table_rows+1;
                else f.table=TB_TABLE_ROWS+1; /* No nested level may start a new grid. */
                f.row=f.cells=0;
            }
            if(f.table && (!strcmp(tag,"thead") || !strcmp(tag,"tbody") || !strcmp(tag,"tfoot"))){
                if(ci(stack[depth].tag,"table"))stack[depth].cells=0;
                f.cells=0;
            }
            if(!strcmp(tag,"tr")){
                f.row=0;f.cells=0;
                /* Empty leading cells may emit separators before any text
                 * calls band_content(). Give the row its block geometry now,
                 * including rows whose table exceeds the metadata quota. */
                if(f.table && (st&BLOCK) &&
                   (!o->len || o->text[o->len-1]=='\n'))band_content(o,&f);
                if(f.table && f.table<=TB_TABLE_ROWS && o->table_rows<TB_TABLE_ROWS){
                    f.row=++o->table_rows;
                }else if(f.table && f.table<=o->table_rows){
                    TbLongTable *longer=&o->long_table;
                    const TbTableRow *first=o->table_row+f.table-1;
                    if(!longer->group){
                        longer->group=(unsigned short)f.table;
                        longer->cols=first->cells;
                        longer->rows=(unsigned short)(o->table_rows-f.table+1);
                        longer->end=o->table_row[o->table_rows-1].end;
                        if(longer->cols<2 || longer->cols>TB_LONG_TABLE_COLS || o->len-first->begin>TB_LONG_TABLE_BYTES)
                            longer->bad=1;
                        for(unsigned r=f.table-1;r<o->table_rows && !longer->bad;++r)
                            if(!long_table_row(o,o->table_row+r,first,longer->cols))longer->bad=1;
                    }
                    if(longer->group==f.table && !longer->bad && !first->unsupported &&
                       longer->rows<TB_LONG_TABLE_ROWS && o->len-first->begin<TB_LONG_TABLE_BYTES){
                        f.row=TB_TABLE_ROWS+1;
                        ++longer->rows;
                    }else {o->table_row[f.table-1].unsupported=1;longer->bad=1;}
                }
                if(f.row){
                    Frame *parent=stack+depth;
                    int section=ci(parent->tag,"table") || ci(parent->tag,"thead") ||
                                ci(parent->tag,"tbody") || ci(parent->tag,"tfoot");
                    unsigned flags=section && !parent->cells++?TB_ROW_SECTION:0;
                    *table_row(o,f.row)=(TbTableRow){(unsigned short)o->len,(unsigned short)o->len,
                        (unsigned short)f.table,(unsigned short)f.box,(unsigned short)font,0,0,0,{0},(unsigned char)flags};
                }
            }
            if(st&ITEM) {
                flush_cell_break(o,cell);
                unsigned number=f.list && ci(stack[f.list].tag,"ol")?++stack[f.list].ordinal:0;
                if(f.nav){f.nav_item=depth+1;f.nav_number=number;f.list_pending=1;}
                else if(number){char marker[16];unsigned length=list_number_text(marker,number);
                    if(f.visibility_hidden)text_run(o,f,marker,length);else emit(o,marker,length);}
                else if(f.visibility_hidden)text_run(o,f,"  - ",4);
                else emit(o,"  - ",4);
            }
            if(!strcmp(tag,"code") || !strcmp(tag,"pre"))f.flags|=TB_RUN_CODE;
            if(dd)f.definition=1;
            if(!strcmp(tag,"blockquote")){flush_cell_break(o,cell);if(f.visibility_hidden)text_run(o,f,"> ",2);else emit(o,"> ",2);}
            if(cell_tag){
                if(!strcmp(tag,"th")){f.flags|=TB_RUN_BOLD;if(f.row)table_row(o,f.row)->header=1;}
                if(grid_cell){
                    TbTableRow *row=table_row(o,f.row);
                    unsigned span=cell_span(att.colspan,TB_TABLE_COLS),height=cell_span(att.rowspan,TB_TABLE_ROWS);
                    if(row->cells==TB_TABLE_COLS || span>TB_TABLE_COLS || height>TB_TABLE_ROWS)row->unsupported=1;
                    if(row->cells<TB_TABLE_COLS){
                        unsigned slot=row->cells++;
                        row->span[slot>>1]|=(unsigned char)((span?span:1)<<((slot&1u)*4));
                        if(height!=1){
                            row->flags|=TB_ROW_VSPAN;
                            if(f.row>TB_TABLE_ROWS || o->table_vspans==TB_TABLE_VSPANS)row->unsupported=1;
                            else if(!row->unsupported)o->table_vspan[o->table_vspans++]=(TbTableVSpan){
                                (unsigned short)((f.row-1)*TB_TABLE_COLS+slot),(unsigned short)height};
                        }
                    }
                    if(stack[depth].cells++)emit(o," \t ",3);
                    f.cell=(unsigned short)(depth+1);
                    f.cell_begin=(unsigned short)o->len;
                    f.cell_break=0;
                    space=0;
                }else if(o->len && o->text[o->len-1]!='\n')emit(o," | ",3);
            }
            if(synthetic){
                lines(o,1);space=0;band_content(o,&f);
                if(disclosure_label(o,f,f.disclosure,f.closed,1)){
                    missing_labels&=~(UINT32_C(1)<<(f.disclosure-1));
                    f.summary_seen=1;
                }
                lines(o,1);
            }
            if(panel_slot && !f.table && o->count<TB_ART_MARKS && o->runs<TB_ART_RUNS){
                char label[80];
                unsigned used=compact_label(label,sizeof(label),att.aria_label);
                if(used && o->text_limit-o->len>=used+4){
                    lines(o,1);
                    band_content(o,&f);
                    panel_mark=++o->count;
                    TbArticleMark *button=o->mark+panel_mark-1;
                    *button=(TbArticleMark){.offset=o->len,.kind=TB_ART_INERT_LABEL,.owner=(unsigned char)panel_slot};
                    Frame label_style=f;
                    label_style.link=panel_mark;
                    text_run(o,label_style,label,used);
                    lines(o,1);
                    space=0;
                }
            }
            if(summary){
                lines(o,1);space=0;band_content(o,&f);
                int link=disclosure_label(o,f,summary,summary_closed,0);
                if(link){
                    f.link=(unsigned)link;
                    missing_labels&=~(UINT32_C(1)<<(summary-1));
                }
            }
            if(!rail_checked && !profile && !fragment_n && !requested_range && !f.nav_link && o->passive &&
               f.inside_pair && (att.role==ROLE_MAIN || !strcmp(tag,"main")) &&
               o->len<TB_ART_TEXT-RAIL_PREVIEW_BYTES && !(end>a && end[-1]=='/')){
                /* The landmark may be nested in the direct flex item. */
                for(unsigned k=depth;k;k--){
                    unsigned owner=stack[k-1].pair;
                    if(!owner)continue;
                    const TbFlexPair *pair=o->pair+owner-1;
                    if(pair->disabled || pair->parent_pair || pair->wrap || pair->tracks || pair->menu ||
                       pair->n!=1 || pair->item[0]!=stack[k].box || !ci(stack[k].tag,"div"))continue;
                    unsigned nested=1;
                    for(unsigned j=k+1;j<=depth;++j)nested+=ci(stack[j].tag,"div");
                    nested+=!strcmp(tag,"div");
                    rail_checked=1;
                    rail_at=preview_rail(p,stack[k].tag,nested,&sheet,&trails[k-1],&siblings[k-1],stack[k-1].css_scope);
                    if(rail_at){
                        rail_depth=k;
                        o->text_limit=TB_ART_TEXT-RAIL_PREVIEW_BYTES;
                    }
                    break;
                }
            }
            if(fragment_n && !o->truncated && landing[0]<0 && (att.id.n || (anchor_tag && att.name.n))){
                int spelling=incoming_match(att.id,arrival,fragment_n,decoded,decoded_n);
                if(spelling>=0 && landing[spelling*2]<0)landing[spelling*2]=(int)o->len;
                if(anchor_tag && att.name.n && landing[0]<0){
                    spelling=incoming_match(att.name,arrival,fragment_n,decoded,decoded_n);
                    if(spelling>=0 && landing[spelling*2+1]<0)landing[spelling*2+1]=(int)o->len;
                }
            }
            if(att.id.n){
                int heading=tag[0]=='h' && tn==2 && tag[1]>='1' && tag[1]<='6';
                if(heading || !profile)fragment_mark(&fragments,o,att.id,TB_ART_SECTION,cell,heading);
            }
            /* Keep room for late headings and pictures in link-heavy articles. */
            if(anchor_tag){
                if(!profile && att.name.n)fragment_mark(&fragments,o,att.name,TB_ART_NAMED_SECTION,cell,0);
                f.link=0;
                unsigned reserve=rail_at?RAIL_LINK_RESERVE:0;
                if(links+reserve<TB_ART_MARKS-64 && (!f.nav_link || nav_links<TB_ART_NAV_LINKS)){
                    unsigned before=o->count,used=o->ref_used;
                    mark_limited(o,TB_ART_LINK,att.href,f.nav_link?NAV_LINK_BYTES-nav_bytes:TB_ADDRESS_LIMIT+1);
                    if(o->count>before){
                        TbArticleMark *link=o->mark+before;
                        ++links;f.link=o->count;link->nav_link=f.nav_link;
                        if(!profile && nav && nav->same_doc && !fragments.base && link->value[0]!='#' && strchr(link->value,'#') &&
                           nav->same_doc(nav->ctx,link->value))link->local_target=have_alias=1;
                        if(f.nav_link){++nav_links;nav_bytes+=o->ref_used-used;}
                    }
                }
            }
#ifdef TB_NETWORK_VIDEO
            if(!profile && att.video_controls && !f.link &&
               links<TB_ART_MARKS-64 && o->runs<TB_ART_RUNS && !strcmp(tag,"video")){
                unsigned before=o->count;
                if(att.src.p)mark(o,TB_ART_VIDEO_CANDIDATE,att.src);
                else if(end==a || end[-1]!='/')video_sources(o,p,viewport_width,links);
                if(o->count>before){
                    flush_cell_break(o,cell);
                    lines(o,1);space=0;band_content(o,&f);
                    for(unsigned i=before;i<o->count;++i)o->mark[i].offset=o->len;
                    Frame label=f;
                    label.link=before+1;
                    links+=o->count-before;
                    text_run(o,label,"[Video]",7);
                    lines(o,1);
                }
            }
#endif
            if(!profile && tn==4 && !strcmp(tag,"form")){
                reader_query=(ReaderQuery){0};
                query_link=0;
                if(searches<TB_READER_SEARCHES && !o->truncated){
                    FormAttrs form={0};
                    (void)attrs(a,end,&form,NULL,NULL,OPEN_SOURCE);
                    if(!att.id.p && !form.override && !form.external && form.action.n<512 &&
                       (!form.method.n || ci(form.method,"get")) && (end==a || end[-1]!='/') &&
                       reader_query_field(p,&reader_query,NULL))query_action=form.action;
                    else reader_query.input=NULL;
                }
            }
            int text_field=!profile && tn==5 && !strcmp(tag,"input") &&
                (!att.type.n || ci(att.type,"text") || ci(att.type,"search"));
            int search_submit=reader_query.input && token_start==reader_query.submit_input;
            if(select_tag || text_field || search_submit){
                FormAttrs field={0};
                (void)attrs(a,end,&field,NULL,NULL,OPEN_SOURCE);
                Span replacement={0};
                if(text_field){
                    replacement=field.value.n?field.value:field.placeholder;
                    /* Limit the presentation scan even when the span folds to no text. */
                    if(replacement.n>8192)replacement.n=0;
                }else if(search_submit){
                    replacement=field.value.n?field.value:(Span){"Search",6};
                    if(replacement.n>8192)replacement.n=0;
                }else if(!field.multiple && cell_span(field.size,1)<=1 && (a==end || end[-1]!='/')){
                    const char *close=select_label(p,&replacement,NULL);
                    if(close)p=close;
                }
                int query=text_field && token_start==reader_query.input;
                if(query && !replacement.n)replacement=(Span){"[Search]",8};
                if(replacement.n){
                    char label[512];
                    unsigned used=compact_label(label,sizeof(label),replacement);
                    if(used){
                        flush_cell_break(o,cell);
                        band_content(o,&f);
                        if(!seen || f.columns<o->columns)column_content(o,f.columns,&seen);
                        nav_marker(o,stack,f.nav_item);
                        if(space && o->len && (!cell || o->len>cell->cell_begin) && o->text[o->len-1]!='\n')
                            text_run(o,whitespace," ",1);
                        Frame label_style=f;
                        if(text_field || search_submit)label_style.link=0;
                        if(query || search_submit){
                            if(!query_link && o->text_limit-o->len>=used && links<TB_ART_MARKS-64){
                                query_link=reader_query_mark(o,query_action,&reader_query);
                                if(query_link){++links;++searches;}
                            }
                            label_style.link=query_link;
                        }
                        text_run(o,label_style,label,used);
                        if(text_field && o->len>f.margin_begin)
                            block_margin(o,f.margin_begin,0,0,f.column_item_gap,0);
                        space=0;
                    }
                }
            }
            if(!profile && (att.input_state&INPUT_DISABLED) && !strcmp(tag,"input") && ci(att.type,"checkbox")){
                /* Preserve completed tasks with an ASCII, read-only marker. No
                 * recorded form field, control or hit target is created. */
                flush_cell_break(o,cell);
                band_content(o,&f);
                if(!seen || f.columns<o->columns)column_content(o,f.columns,&seen);
                nav_marker(o,stack,f.nav_item);
                if(space && o->len && (!cell || o->len>cell->cell_begin) && o->text[o->len-1]!='\n')
                    text_run(o,whitespace," ",1);
                const char *state=(att.input_state&INPUT_CHECKED)?"[x]":"[ ]";
                if(f.visibility_hidden)text_run(o,f,state,3);else emit(o,state,3);
                if(o->len>f.margin_begin)block_margin(o,f.margin_begin,0,0,f.column_item_gap,0);
                whitespace.flags=0;whitespace.link=0;space=1;
            }
            if(image_tag) {
                if(cell){
                    TbTableRow *row=table_row(o,cell->row);
                    if(cell->row<=TB_TABLE_ROWS)row->flags|=TB_ROW_PICTURE;
                    else row->unsupported=1;
                }
                flush_cell_break(o,cell);
                int picture_space=space;
                lines(o,1);space=0;band_content(o,&f);
                unsigned before=o->count;
                if(o->text_limit-o->len>=2)mark(o,TB_ART_IMAGE,att.src);
                if(o->count>before){
                    TbArticleMark *image=o->mark+before;
                    image->box=(unsigned short)f.box;
                    image->width=(unsigned short)(css.value[CSS_WIDTH]?css.value[CSS_WIDTH]:image_dimension(att.width));
                    unsigned height=css.value[CSS_HEIGHT];
                    if(percent_height)height=declared_height;
                    else if(!height)height=image_dimension(att.height);
                    if(height>=TB_CSS_PERCENT && height<=TB_CSS_FILL_HEIGHT){
                        if(owner->image_height_basis)
                            height=(unsigned)tb_css_pixels(height,owner->image_height_basis-1)+1u;
                        else height=0;
                    }
                    image->height=(unsigned short)height;
                    if(fill_height && owner->image_track && owner->track_item==2 &&
                       css.value[CSS_PT]<=1 && css.value[CSS_PB]<=1 && css.value[CSS_MT]<=1 && css.value[CSS_MB]<=1 &&
                       css.value[CSS_BORDER_WIDTH]<=1)owner->track_mark=(unsigned char)(before+1);
                    image->max_width=(unsigned short)css.value[CSS_MAX_WIDTH];
                    image->owner=(unsigned char)f.link;
                    image->image_position=tb_css_object_position(css.value[CSS_OBJECT_POSITION],&image->image_position_offset);
                    image->picture_flags=(f.nav && f.link?TB_PICTURE_NAV_LINK:0) |
                                        (f.thin_picture_cell?TB_PICTURE_NARROW_CELL:0) |
                                        (css.value[CSS_OBJECT_FIT]==TB_CSS_FIT_COVER?TB_PICTURE_COVER:0) |
                                        (css.value[CSS_OBJECT_FIT]==TB_CSS_FIT_CONTAIN?TB_PICTURE_CONTAIN:0) |
                                        (css.value[CSS_OBJECT_FIT]==TB_CSS_FIT_NONE?TB_PICTURE_NONE:0) |
                                        (css.value[CSS_OBJECT_FIT]==TB_CSS_FIT_SCALE_DOWN?TB_PICTURE_SCALE_DOWN:0) |
                                        (f.visibility_hidden?TB_PICTURE_INVISIBLE:0);
                    inline_picture=!profile && !cell && !f.nav && !f.pre && !att.id.n &&
                        (!css.value[CSS_DISPLAY] || css.value[CSS_DISPLAY]==CSS_INLINE) &&
                        css.value[CSS_FLOAT]<=TB_FLOAT_NONE && !css.value[CSS_POSITION];
                    if(inline_picture){
                        if(join_picture)image->picture_flags|=TB_PICTURE_JOIN|(picture_space?TB_PICTURE_SPACE:0);
                        if(image->width && image->width<=64 && image->height && image->height<=64)inline_picture=2;
                    }
                    image->surface=(unsigned char)f.surface;
                    /* The same row holds either the image or the fallback.
                     * The fallback can be selected or follow its anchor. */
                    last_picture=o->len;
                    if(f.nav_item)stack[f.nav_item].list_pending=0;
                    image_alt(o,f,att.alt);
                    /* A linked image needs a visible action when pixels are unavailable,
                     * including an explicitly empty or whitespace-only replacement. */
                    if(f.link && image->offset==o->len)text_run(o,f,"[Open image link]",17);
                    image->alt_end=(unsigned short)o->len;
                    emit(o,"\r\n",2);
                }else if(att.alt.n){
                    nav_marker(o,stack,f.nav_item);image_alt(o,f,att.alt);lines(o,1);
                }
                if(o->len>f.margin_begin)block_margin(o,f.margin_begin,0,0,f.column_item_gap,0);
            }
        }
        if(!empty(tag) && !(end>a && end[-1]=='/')) {
            if(depth+1>=N(stack))return 0;
            if(panel_slot)f.hidden=1; /* The icon subtree stays inert. */
            if(!profile && f.active && !f.hidden && !f.closed && !f.pre && !o->truncated &&
               (att.aria_label.n || att.title.n) && (anchor_tag || (tn==5 && !strcmp(tag,"label")))){
                const char *close=icon_text_end(p,tag,tn);
                if(close){
                    icon_bytes=att.aria_label.n && att.aria_label.n<=256?
                        compact_label(icon_label,sizeof(icon_label),att.aria_label):0;
                    if(!icon_bytes && att.title.n && att.title.n<=256)
                        icon_bytes=compact_label(icon_label,sizeof(icon_label),att.title);
                    if(icon_bytes && tn==5 && !html_space(close[tn+3]) && close[tn+3]!='<' && icon_bytes<sizeof(icon_label))icon_label[icon_bytes++]=' ';
                    if(icon_bytes){icon_at=p;icon_end=close;}
                }
            }
            stack[++depth]=f;
            if(f.nav)controls[depth].n=0;
            if(sheet.siblings && !f.hidden)memset(siblings[depth].bits,0,sheet.siblings*sizeof(uint32_t));
        }
    }
    for(unsigned k=depth;k;--k){
        if(stack[k].paint_item)o->paint_grid[stack[k].paint_scope-1].n=255; /* No closed source range. */
        if(stack[k].image_track)finish_image_track(o,stack+k);
        if(stack[k].viewport_rows)finish_viewport_rows(o,stack+k,&viewport_end);
        if(stack[k].paint_grid)finish_paint_grid(o,stack+k,o->len);
        if(stack[k].row && ci(stack[k].tag,"tr"))finish_table_row(o,stack[k].row);
        if(stack[k].active && !stack[k].hidden)finish_block_margin(o,stack+k,last_picture);
    }
    /* A band can be opened before its first emit fails at the text cap.
     * It has no source row. In particular it must not claim the preview
     * notice appended by the publisher, which starts after this offset. */
    if(o->bands && o->band[o->bands-1].offset==o->len)--o->bands;
    if(o->paint_grids){
        unsigned kept=0;
        for(unsigned i=0;i<o->paint_grids;++i)if(o->paint_grid[i].n && (!kept || o->paint_grid[i].at>=o->paint_grid[kept-1].at)){
            if(kept!=i)o->paint_grid[kept]=o->paint_grid[i];
            ++kept;
        }
        o->paint_grids=kept;
    }
    o->text[o->len]=0;
    o->truncated|=main_omitted;
    if(o->figures && o->figure[o->figures-1].after && !o->figure[o->figures-1].limit)
        o->figure[o->figures-1].limit=(unsigned short)o->len;
    if(o->multicol)multicol_bands(o);
    if(o->viewport_tail && (last_text(o)>viewport_end || o->band_overflow || o->truncated ||
       o->pairs || o->multicol || o->figures || o->table_rows))o->viewport_tail=o->viewport_surface=0;
    /* The first direct summary might be CSS-hidden, malformed, or arrive
     * after the mark/run cap. Never publish deliberately hidden prose unless
     * the reader actually produced a control that can reveal it. */
    if(requested_range && (requested_range!=o->range_at || !o->len || missing_labels))return 0;
    if(reading_range && (!o->len || missing_labels))return -2;
    if(missing_labels)return -1;
    if(have_alias && fragments.base)
        for(unsigned i=0;i<o->count;++i)o->mark[i].local_target=0;
    if(fragment_n){
        for(unsigned i=0;i<4;++i)if(landing[i]>=0){
            if((unsigned)landing[i]<o->len)o->fragment_at=landing[i];
            break;
        }
    }
    return (root_seen && (o->len || css_hidden || o->paint_grids)) || inert;
}

int tb_article_resources(unsigned profile,const char *p,TbArticle *o,TbCssLoad load,void *ctx,unsigned viewport_width)
{
    return article_resources(profile,p,o,load,ctx,viewport_width,0,0,0,NULL,0);
}
int tb_article_disclosures(const char *p,TbArticle *o,TbCssLoad load,void *ctx,unsigned viewport_width,uint32_t changed,uint32_t touched)
{
    int result=article_resources(0,p,o,load,ctx,viewport_width,1,changed,touched|changed,NULL,0);
    return result>=0?result:article_resources(0,p,o,load,ctx,viewport_width,0,0,0,NULL,0);
}

int tb_article_page(unsigned profile,const char *p,TbArticle *o,TbCssLoad load,void *ctx,
                    unsigned viewport_width,int disclosures,const char *fragment)
{
    const TbArticleNavigation nav={.arrival=fragment};
    return tb_article_navigate(profile,p,o,load,ctx,viewport_width,disclosures,0,0,&nav);
}
int tb_article_navigate(unsigned profile,const char *p,TbArticle *o,TbCssLoad load,void *ctx,
                        unsigned width,int disclosures,uint32_t changed,uint32_t touched,const TbArticleNavigation *nav)
{
    int result=article_resources(profile,p,o,load,ctx,width,disclosures,changed,touched|changed,nav,1);
    if(result==-2)result=article_resources(profile,p,o,load,ctx,width,disclosures,changed,touched|changed,nav,0);
    return result>=0?result:article_resources(profile,p,o,load,ctx,width,0,0,0,nav,0);
}

int tb_article_toggle(const TbArticle *o,unsigned slot,uint32_t *changed,uint32_t *touched)
{
    if(!slot || slot>o->disclosures)return 0;
    unsigned group=o->disclosure_group[slot-1];
    uint32_t update=UINT32_C(1)<<(slot-1);
    if(group && !(update&o->disclosure_open)){
        /* Only the currently open peer needs to change, even if it is in a
         * different branch or hidden by an ancestor. Closing leaves no open peer. */
        for(unsigned i=0;i<o->disclosures;++i){
            if(o->disclosure_group[i]!=group)continue;
            uint32_t peer=UINT32_C(1)<<i;
            if(o->disclosure_open&peer){update|=peer;break;}
        }
    }
    *changed=o->disclosure_changed^update;
    *touched=o->disclosure_touched|update;
    return 1;
}

/* Decode into bounded, owned UTF-8 storage. Never truncate URLs or field values. */
static int copy_attr(char *out,size_t cap,Span v)
{
    size_t k=0,i=0;
    while(i<v.n) {
        unsigned char b[TB_ENTITY_UTF8_MAX];unsigned bytes;size_t n=0;
        if(v.p[i]=='&') n=tb_html_entity(v.p+i,v.n-i,b,&bytes);
        if(n) {if(bytes>=cap-k)return 0;memcpy(out+k,b,bytes);k+=bytes;i+=n;}
        else {if(k+1>=cap)return 0;out[k++]=v.p[i++];}
    }out[k]=0;return 1;
}
static int mentions_logo(Span s)
{
    for(size_t i=0;i+4<=s.n;++i) if(!_strnicmp(s.p+i,"logo",4)) return 1;
    return 0;
}
typedef struct {Span tag; int hide,form,anchor,body;} HomeFrame;
int tb_home_read(const char *p,TbHome *h)
{
    HomeFrame stack[96]={0};unsigned depth=0;int forms=0,query=0,complete=0,rank=0,submits=0;
    memset(h,0,sizeof(*h));
    while(*p) {
        HomeFrame f=stack[depth];const char *a,*end,*start;char tag[48];int closing;
        if(*p!='<' || !p[1] || !(isalpha((unsigned char)p[1]) || strchr("/!?",p[1]))) {
            start=p++;p+=strcspn(p,"<");
            if(f.anchor && !f.hide) {
                char *label=h->link[f.anchor-1].label;size_t used=strlen(label);
                while(start<p && isspace((unsigned char)*start)) ++start;
                end=p;while(end>start && isspace((unsigned char)end[-1])) --end;
                if(!copy_attr(label+used,sizeof(h->link[0].label)-used,(Span){start,(size_t)(end-start)})) label[used]=0;
            }continue;
        }
        if(!read_tag(&p,tag,&closing,&a,&end))return 0;
        if(!tag[0])continue;
        if(closing) {unsigned k=depth;while(k && !ci(stack[k].tag,tag))--k;
            if(k) {if(!strcmp(tag,"form") && stack[k].form)complete=1;depth=k-1;}continue;}
        size_t tn=strlen(tag);FormAttrs field={0};Attr t=attrs(a,end,&field,NULL,NULL,OPEN_SOURCE);
        if(!strcmp(tag,"base") || (!strcmp(tag,"meta") && (blocks_passive_meta(field.equiv)))) return 0;
        if(!strcmp(tag,"script") || !strcmp(tag,"style") || !strcmp(tag,"textarea") || !strcmp(tag,"title") || !strcmp(tag,"noscript")) {
            if(f.form && !strcmp(tag,"textarea"))return 0;
            p=raw_end(p,tag,tn);if(!p)return 0;continue;
        }
        if(field.external || (f.form && (t.hidden || f.hide) && field.name.n))return 0;
        f.body|=!strcmp(tag,"body");
        f.hide|=t.hidden || !strcmp(tag,"template") || !strcmp(tag,"noscript") || !strcmp(tag,"footer") || !strcmp(tag,"head");
        if(f.body && !f.hide) {
            if(!strcmp(tag,"article")) return 0;
            if(!strcmp(tag,"form")) {
                if(++forms!=1 || (field.method.n && !ci(field.method,"get")) || field.override || !copy_attr(h->action,sizeof(h->action),field.action))return 0;
                f.form=1;
            }
            if(!f.form && !strcmp(tag,"a") && t.href.n && h->count<TB_HOME_LINKS && t.href.p[0]!='#') {
                unsigned i=h->count;
                if(copy_attr(h->link[i].url,sizeof(h->link[i].url),t.href))f.anchor=(int)++h->count;
            }
            if(!strcmp(tag,"img") && t.src.n) {
                int r=1+2*(mentions_logo(t.cls)||mentions_logo(t.id)||mentions_logo(t.alt)||mentions_logo(t.src));char url[TB_ADDRESS_LIMIT+1];
                if(r>rank && copy_attr(url,sizeof(url),t.src)) {
                    char w[8];unsigned width=copy_attr(w,sizeof(w),field.width)?(unsigned)atoi(w):0;
                    strcpy(h->logo,url);h->logo_width=width<=608?width:0;rank=r;
                }
            }
            if(f.form && (field.override || (!strcmp(tag,"fieldset") && field.disabled)))return 0;
            if(f.form && !strcmp(tag,"select")){
                Span selected={0};
                unsigned i=h->fields;
                if(h->options || field.multiple || field.disabled || !field.name.n || t.css.n ||
                   cell_span(field.size,1)>1 || i==TB_HOME_FIELDS || (end>a && end[-1]=='/') ||
                   !copy_attr(h->field[i].name,sizeof(h->field[i].name),field.name))return 0;
                const char *close=select_label(p,&selected,h);
                if(!close || !h->options)return 0;
                h->choice=i;
                ++h->fields;
                p=close;
                continue;
            }
            if(f.form && !field.disabled && (!strcmp(tag,"input") || !strcmp(tag,"button"))) {
                int submit=ci(field.type,"submit") || (!strcmp(tag,"button") && !field.type.n);
                int text=!strcmp(tag,"input") && (!field.type.n || ci(field.type,"text") || ci(field.type,"search"));
                if((submit && ++submits>1) || ci(field.type,"password") || ci(field.type,"file"))return 0;
                if(submit && field.value.n && !copy_attr(h->submit,sizeof(h->submit),field.value))return 0;
                if(field.name.n) {
                    unsigned i=h->fields;
                    if((!text && !ci(field.type,"hidden") && !submit) || i==TB_HOME_FIELDS ||
                       !copy_attr(h->field[i].name,sizeof(h->field[i].name),field.name) ||
                       !copy_attr(h->field[i].value,sizeof(h->field[i].value),field.value))return 0;
                    if(text) {if(++query!=1)return 0;h->query=i;}++h->fields;
                }
            }
        }
        f.tag=(Span){a-tn,tn};
        if(!empty(tag) && !(end>a && end[-1]=='/')) {if(depth+1>=N(stack))return 0;stack[++depth]=f;}
    }
    return complete && query==1 && h->count>0 && rank>0;
}
static int encode_field(char out[TB_ADDRESS_LIMIT+1],size_t *pos,const char *s)
{
    static const char hex[]="0123456789ABCDEF";
    for(;*s;++s) {unsigned char c=(unsigned char)*s;
        if((c>='a'&&c<='z') || (c>='A'&&c<='Z') || (c>='0'&&c<='9') || strchr("*-._ ",c)) {
            if(*pos>=TB_ADDRESS_LIMIT)return 0;
            out[(*pos)++]=c==' '?'+':(char)c;
        }else {if(*pos>TB_ADDRESS_LIMIT-3)return 0;out[(*pos)++]='%';out[(*pos)++]=hex[c>>4];out[(*pos)++]=hex[c&15];}
    }return 1;
}
static int append_query_field(char out[TB_ADDRESS_LIMIT+1],size_t *pos,char separator,const char *name,const char *value)
{
    if(*pos>=TB_ADDRESS_LIMIT)return 0;
    out[(*pos)++]=separator;
    if(!encode_field(out,pos,name) || *pos>=TB_ADDRESS_LIMIT)return 0;
    out[(*pos)++]='=';
    return encode_field(out,pos,value);
}
int tb_search_query(const char *action,const char *name,const char *utf8,
                    const TbSearchFields *fields,char out[TB_ADDRESS_LIMIT+1])
{
    size_t n=strcspn(action,"?#");
    if(n>=TB_ADDRESS_LIMIT || fields->size>sizeof(fields->bytes) || fields->query_offset>fields->size)return 0;
    memcpy(out,action,n);
    unsigned at=0;
    char sep='?';
    while(at<fields->size){
        if(at==fields->query_offset){
            if(!append_query_field(out,&n,sep,name,utf8))return 0;
            sep='&';
        }
        const char *fixed_name=fields->bytes+at;
        const char *name_end=memchr(fixed_name,0,fields->size-at);
        if(!name_end || name_end==fixed_name)return 0;
        const char *value=name_end+1;
        const char *value_end=memchr(value,0,fields->size-(size_t)(value-fields->bytes));
        if(!value_end || !append_query_field(out,&n,sep,fixed_name,value))return 0;
        unsigned next=(unsigned)(value_end-fields->bytes+1);
        if(at<fields->query_offset && fields->query_offset<next)return 0;
        at=next;
        sep='&';
    }
    if(fields->query_offset==at && !append_query_field(out,&n,sep,name,utf8))return 0;
    out[n]=0;
    return 1;
}
int tb_home_query(const TbHome *h,const char *action,const char *utf8,unsigned selected,char out[TB_ADDRESS_LIMIT+1])
{
    if(h->options && selected>=h->options)return 0;
    size_t n=strcspn(action,"?#");if(n>=TB_ADDRESS_LIMIT)return 0;memcpy(out,action,n);
    for(unsigned i=0;i<h->fields;++i) {
        if(n>=TB_ADDRESS_LIMIT)return 0;
        out[n++]=i?'&':'?';if(!encode_field(out,&n,h->field[i].name) || n>=TB_ADDRESS_LIMIT)return 0;
        out[n++]='=';
        const char *value=h->field[i].value;
        if(i==h->query)value=utf8;
        else if(h->options && i==h->choice)value=h->option[selected].value;
        if(!encode_field(out,&n,value))return 0;
    }out[n]=0;return 1;
}
