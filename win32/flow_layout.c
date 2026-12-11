#include "flow_layout.h"
#include "author_css.h"
#include "geometric_ui.h"
#include "ui_font/aa_text.h"
#include "reader_break.h"
#ifdef TB_AUTO_DEBUG
#include "auto_debug.h"
#endif
#include <limits.h>
#include <string.h>

#define ROW_LIMIT 4096
/* Each fixed-wrap item can add one paint-only interval; distribution adds
 * at most items-1 inner gaps and two edge gaps. */
#define VISUAL_LIMIT (1+ROW_LIMIT+TB_FLEX_PAIRS*(2*TB_FLEX_ITEMS+1)+2*TB_ART_MARGINS+2*TB_ART_FLOATS)
#define GLYPH_LEFT 0x4000u
#define GLYPH_RIGHT 0x8000u
#define GLYPH_X 0x3fffu
struct Row {unsigned short at,end,x,w,y,leading,font_size,line_height,glyph_top,before,after;unsigned char positioned,label,image,surface;};
/* Rows stay in source order. The visual index merges independent lane
 * starts on the pixel axis; a tall row may cover several intervals. Empty
 * slots are zero. Two banks retain a complete layout during navigation. */
static struct Row row_bank[2][ROW_LIMIT],*rows;
static unsigned short slot_bank[2][VISUAL_LIMIT][3],(*slots)[3];
static int offset_bank[2][VISUAL_LIMIT+1],*offsets;
static int height;
static const TbFlowSurface *flow_surfaces;
static unsigned flow_surface_count;
static struct Vertical {int top,bottom;} paint_y[TB_ART_SURFACES];
/* Layout-bank visual endpoints; colors and ancestors are rebound on reuse. */
static unsigned short card_end[2][TB_ART_SURFACES];
static unsigned short card_top[2][TB_ART_SURFACES]; /* explicit axis start, biased by one */
unsigned tb_flow_surfaces(void){return flow_surface_count;}
uint32_t tb_flow_surface_rect(unsigned i,RECT *rect,int *positioned)
{
    if(paint_y[i].top>=paint_y[i].bottom || flow_surfaces[i].invisible)return 0;
    const TbFlowSurface *s=flow_surfaces+i;
    *positioned=s->positioned;
    *rect=(RECT){s->left,paint_y[i].top,s->right,paint_y[i].bottom};return s->color;
}
uint32_t tb_flow_surface_color(int line)
{
    unsigned i=rows[line].surface;
    while(i && flow_surfaces[i-1].invisible)i=flow_surfaces[i-1].parent;
    return i?flow_surfaces[i-1].color:0;
}
static unsigned short advance_bank[2][TB_BREAK_MAX],*advances;
static unsigned short glyph_bank[2][TB_BREAK_MAX],*glyphs;
/* Pin image geometry to the same bank as the rows; link targets and
 * pixels are rebound by the current navigation, not cached pointers. */
static struct Picture {unsigned short x,parts;} picture_bank[2][TB_ART_IMAGE_VIEWS],*picture;
static unsigned active_bank;

static void select_bank(unsigned bank)
{
    active_bank=bank;
    rows=row_bank[bank];
    slots=slot_bank[bank];
    offsets=offset_bank[bank];
    advances=advance_bank[bank];
    glyphs=glyph_bank[bank];
    picture=picture_bank[bank];
}
int tb_flow_offset(int visual){return offsets[visual];}
int tb_flow_row_at(int offset)
{
    int lo=0,hi=height;
    while(lo+1<hi){int mid=lo+(hi-lo)/2;if(offsets[mid]<=offset)lo=mid;else hi=mid;}
    return lo;
}
int tb_flow_row_height(int line){return rows[line].line_height;}
int tb_flow_glyph_top(int line){return rows[line].glyph_top;}
HFONT tb_flow_font(int line){return tb_ui_reader_font_size(rows[line].font_size);}
int tb_flow_height(void){return height;}
int tb_flow_y(int l){return rows[l].y;}
/* A menu uses consecutive source rows; its compact descriptor reuses
 * the three slots without widening either visual-index bank. */
#define MENU_SLOT 65535u
#define CELL_SLOT 65534u
#define CELL_FRAGMENT 2u
#define CELL_FIRST 3u
int tb_flow_slot_count(int y)
{
    const unsigned short *v=slots[y];
    if(v[1]==CELL_SLOT)return v[2]+1-v[0];
    return v[1]==MENU_SLOT?v[2]:3;
}
int tb_flow_slot(int y,int slot)
{
    const unsigned short *v=slots[y];
    if(v[1]==CELL_SLOT){int l=v[0]+slot-1;return rows[l].y==y?l:-1;}
    return v[1]==MENU_SLOT?(int)v[0]+slot-1:(int)v[slot]-1;
}
int tb_flow_table_row(int y,int *top,int *bottom)
{
    const unsigned short *v=slots[y];
    if(v[1]!=CELL_SLOT)return -1;
    *top=y==0 || slots[y-1][1]!=CELL_SLOT || slots[y-1][0]!=v[0];
    *bottom=y+1==height || slots[y+1][1]!=CELL_SLOT || slots[y+1][0]!=v[0];
    return v[0]-1;
}
int tb_flow_pick(int y,int x){int prev=-1,n=tb_flow_slot_count(y);for(int i=0;i<n;++i){int l=tb_flow_slot(y,i);if(l<0)continue;
    if(prev>=0 && 2*x<rows[prev].x+rows[prev].w+rows[l].x-rows[l].leading)return prev;
    prev=l;}return prev;}
int tb_flow_vertical(int line,int x,int direction)
{
    int y=tb_flow_y(line);
    int next=y-1;
    if(direction>0){
        int bottom=offsets[y]+rows[line].line_height;
        next=tb_flow_row_at(bottom);
        if(offsets[next]<bottom)++next;
    }
    for(;next>=0 && next<height;next+=direction){
        int target=tb_flow_pick(next,x);
        if(target>=0)return target;
    }
    return line;
}
/* Advances end at native units. 0xffff marks the first half of a pair. */
static const void *source;
static int units,wide_mode,count;
static const TbFlowImage *flow_images;
static const TbFlowInset *flow_insets;
static unsigned flow_inset_count;
static const TbFlowTab *flow_tabs;
static unsigned flow_tab_count;

const TbImageView *tb_flow_picture(int line,unsigned part,int *x,int *dy,unsigned *link)
{
    const struct Row *row=rows+line;
    if(!row->image)return NULL;
    unsigned first=row->image-1,seen=0,slot=first;
    const TbImageView *image=NULL;
    for(unsigned i=0;i<picture[first].parts;++i){
        slot=first+i;
        if(flow_images[slot].flags&TB_FLOW_IMAGE_HIDDEN)continue;
        if(seen++==part){image=flow_images[slot].thumb;break;}
    }
    if(!image)return NULL;
    const TbFlowImage *flow=flow_images+slot;
    *x=picture[slot].x;*dy=row->line_height-(int)image->h;
    if(link)*link=flow->link;
    return image;
}
int tb_flow_count(void){return count;}
int tb_flow_start(int l){return rows[l].at;}
int tb_flow_length(int l){return rows[l].end-rows[l].at;}
int tb_flow_leading(int l){return rows[l].leading;}
int tb_flow_width(int l){return rows[l].w;}
int tb_flow_line(int i){int a=0,b=count;while(a+1<b){int m=(a+b)/2;if(rows[m].at<=i)a=m;else b=m;}return a;}
static int width_at(const struct Row *r,int i){
    if(i>r->end)i=r->end;
    while(i>r->at && advances[i-1]==65535)--i;
    return i<=r->at?0:advances[i-1];
}
int tb_flow_origin(int l){return rows[l].x;}
int tb_flow_positioned(int l){return rows[l].positioned;}
int tb_flow_label(int l){return rows[l].label;}
int tb_flow_x(int l,int i){const struct Row *r=rows+l;
    if(r->image){
        unsigned j=r->image-1,end=j+picture[j].parts;
        while(j+1<end && flow_images[j+1].at<=(unsigned)i)++j;
        return picture[j].x;
    }
    if(r->positioned && i>=r->at && i<r->end){while(i>r->at && advances[i-1]==65535)--i;return r->x+(glyphs[i]&GLYPH_X);}
    return r->x+width_at(r,i);}
int tb_flow_glyph_end(int l,int i){return rows[l].x+width_at(rows+l,i);}
static unsigned first_inset(int i)
{
    unsigned a=0,b=flow_inset_count;
    while(a<b){unsigned m=(a+b)/2;if(flow_insets[m].end<=i)a=m+1;else b=m;}
    return a;
}
void tb_flow_padding(int l,int begin,int end,int *left,int *right)
{
    const struct Row *r=rows+l;
    *left=*right=0;
    unsigned i=first_inset(begin);
    if(!r->positioned || i==flow_inset_count)return;
    const TbFlowInset *v=flow_insets+i;
    if(begin==v->begin && begin>=r->at && begin<r->end && (glyphs[begin]&GLYPH_LEFT))*left=v->left;
    if(end==v->end && end>r->at && end<=r->end){
        int last=end-1;
        while(last>r->at && advances[last-1]==65535)--last;
        if(glyphs[last]&GLYPH_RIGHT)*right=v->right;
    }
}
int tb_flow_hit(int l,int x){const struct Row *r=rows+l;int at=r->at,prev=0;
    if(r->image){
        unsigned j=r->image-1,end=j+picture[j].parts;
        while(j+1<end && 2*x>=(int)(picture[j].x+flow_images[j].thumb->w+picture[j+1].x))++j;
        return (int)flow_images[j].at;
    }
    x-=r->x;
    /* Only the addressed visual row, never the document, is searched. */
    for(int j=at;j<r->end;++j){int next=advances[j];if(next==65535)continue;
        if(2*x<(r->positioned?(int)(glyphs[at]&GLYPH_X):prev)+next)return at;
        prev=next;at=j+1;}return at;
}
int tb_flow_text(int l,void *out,int cap){int n=tb_flow_length(l),size=wide_mode?2:1;if(n>cap)n=cap;
    memcpy(out,(const char*)source+rows[l].at*size,(size_t)n*size);return n;}
static TbBreakMap probe_breaks;
struct LaneCursor {
    unsigned group, top_margin, bottom_margin, image;
    int at;
};
static struct {
    HWND probe;
    HDC dc;
    HGDIOBJ old_font;
    RECT format;
    int client_width,at,used,split,third,glyph_height,tab_width,row_gap,pending_bottom;
    int inner_first,inner_split,inner_end,reverse;
    unsigned short card_tail[3],card_surface[3];
    unsigned card_lanes;
    unsigned short fixed_item[3];
    unsigned axis,axis_end,inner_axis,axis_count;
    const TbBlockMargin *axes;
    unsigned group,bands,image,image_count,font_size;
    unsigned margin_count,next_margin_top,next_margin_bottom;
    const TbBlockMargin *margins;
    const TbPadPaint *pad_paint;
    UINT acp;
    const char *url;
    size_t bytes;
    unsigned keys[256];
    unsigned short widths[256];
    const TbFlowBand *groups;
    const TbFlowFloat *floats;
    unsigned figure,float_count;
    int paint_only;
    struct {
        int start, height, count, bottom, left_end, right_start, right_end;
        unsigned top_margin, bottom_margin, image, second_group, group_end, second_image;
        int measured_split, measured_end, visible_split, left_tail_end;
        struct LaneCursor lane[2];
    } preview;
    char *ansi;
    WCHAR *wide;
} job;

static const TbBlockMargin no_edge;
static struct Vertical axis_bounds[TB_FLEX_PAIRS];
static unsigned axis_edge(unsigned axis)
{
    return axis?TB_ART_MARGINS+axis:0;
}
static const TbBlockMargin *edge(unsigned index)
{
    if(index>TB_ART_MARGINS)return job.axes+index-TB_ART_MARGINS-1;
    return index?job.margins+index-1:&no_edge;
}

/* Real padding separates inner margins from the adjacent outer margins.
 * An axis publishes its inner tail with its lanes; only its outside margin
 * remains pending for the next block to collapse. */
#define FLOW_PIXEL_MARGIN 0x8000u
static inline int vertical_space(unsigned before,unsigned after)
{
    if(!(before|after))return 0;
    const TbBlockMargin *a=edge(before&FLOW_PIXEL_MARGIN?0:before);
    const TbBlockMargin *b=edge(after&FLOW_PIXEL_MARGIN?0:after);
    unsigned top=before&FLOW_PIXEL_MARGIN?before&255u:a->top;
    unsigned bottom=after&FLOW_PIXEL_MARGIN?after&255u:b->bottom;
    return (top>bottom?top:bottom)+a->inside_top+
           (after<=TB_ART_MARGINS?b->inside_bottom:0)+a->gap;
}

static void grow_surface(unsigned i,int top,int bottom)
{
    for(;i;i=flow_surfaces[i-1].parent){
        struct Vertical *r=paint_y+i-1;
        if(r->top>top)r->top=top;
        if(r->bottom<bottom)r->bottom=bottom;
    }
}

static void grow_axis_top(unsigned index,int top,int bottom)
{
    for(unsigned i=job.axes[index].paint_top;i;){
        const TbPadPaint *p=job.pad_paint+i-1;
        grow_surface(p->surface,top-p->extent,bottom);
        i=p->next;
    }
}

static void grow_axis(unsigned index,int top,int bottom)
{
    grow_axis_top(index,top,bottom);
    for(unsigned i=job.axes[index].paint_bottom;i;){
        const TbPadPaint *p=job.pad_paint+i-1;
        grow_surface(p->surface,top,bottom+p->extent);
        i=p->next;
    }
}

static void finish_axis(unsigned axis,int top,int bottom)
{
    if(axis){
        axis_bounds[axis-1]=(struct Vertical){top,bottom};
        grow_axis(axis-1,top,bottom);
    }
}

/* Rows have their final Y even in independently advancing lanes. Edge
 * padding paints only its own surface and ancestors, never siblings or
 * descendants. There are no additional text rows or selectable glyphs. */
static void extend_surfaces(int first,int end)
{
    if(!flow_surface_count)return;
    for(int j=first;j<end;++j){
        const struct Row *row=rows+j;
        if(row->at==row->end && !row->image)continue;
        int y=offsets[row->y],bottom=y+row->line_height;
        grow_surface(row->surface,y,bottom);
        for(unsigned i=row->before?edge(row->before)->paint_top:0;i;){
            const TbPadPaint *p=job.pad_paint+i-1;
            grow_surface(p->surface,y-p->extent,bottom);
            i=p->next;
        }
        for(unsigned i=row->after?edge(row->after)->paint_bottom:0;i;){
            const TbPadPaint *p=job.pad_paint+i-1;
            grow_surface(p->surface,y,bottom+p->extent);
            i=p->next;
        }
    }
}

/* Revalidation and author CSS run before this cache is consulted. Bind
 * the latest source, paint runs and image surfaces outside the row bank. */
static struct {
    unsigned bank,bands,image_count,float_count;
    TbFlowFloat floats[TB_ART_FLOATS];
    int rows,height,wide,client_width;
    UINT acp;
    size_t bytes;
    RECT format;
    char url[TB_ADDRESS_LIMIT+1];
    char ansi[TB_BREAK_MAX];
    TbFlowBand groups[TB_ART_BANDS];
    unsigned inset_count,tab_count;
    TbFlowInset insets[TB_ART_MARKS];
    TbFlowTab tabs[TB_FLOW_TABS];
    unsigned margin_count,axis_count;
    TbBlockMargin margins[TB_ART_MARGINS],axes[TB_FLEX_PAIRS];
    struct Vertical axis_bounds[TB_FLEX_PAIRS];
    struct ImageBox {unsigned at,w,h,flags;} images[TB_ART_IMAGE_VIEWS];
} cached;

static int cached_layout(void)
{
    if(!cached.height || cached.bytes!=job.bytes || cached.bands!=job.bands ||
        cached.image_count!=job.image_count || cached.wide!=wide_mode || cached.acp!=job.acp ||
        cached.client_width!=job.client_width || !EqualRect(&cached.format,&job.format) ||
        strcmp(cached.url,job.url) || memcmp(cached.ansi,job.ansi,job.bytes) ||
        memcmp(cached.groups,job.groups,job.bands*sizeof(*job.groups)) || cached.inset_count!=flow_inset_count ||
        (flow_inset_count && memcmp(cached.insets,flow_insets,flow_inset_count*sizeof(*flow_insets))) ||
        cached.tab_count!=flow_tab_count || (flow_tab_count && memcmp(cached.tabs,flow_tabs,flow_tab_count*sizeof(*flow_tabs))) ||
        cached.margin_count!=job.margin_count || cached.float_count!=job.float_count ||
        cached.axis_count!=job.axis_count || (job.axis_count && memcmp(cached.axes,job.axes,job.axis_count*sizeof(*job.axes))) ||
        (job.float_count && memcmp(cached.floats,job.floats,job.float_count*sizeof(*job.floats))) ||
        (job.margin_count && memcmp(cached.margins,job.margins,job.margin_count*sizeof(*job.margins))))return 0;
    for(unsigned i=0;i<job.image_count;++i){
        const struct ImageBox *box=cached.images+i;
        const TbFlowImage *image=flow_images+i;
        if(box->at!=image->at || box->flags!=image->flags || box->w!=image->thumb->w ||
            box->h!=image->thumb->h)return 0;
    }
    select_bank(cached.bank);
    count=cached.rows;
    height=cached.height;
    job.at=units;
    extend_surfaces(0,count);
    for(unsigned i=0;i<flow_surface_count;++i){
        unsigned end=card_end[active_bank][i];
        if(end){
            unsigned top=card_top[active_bank][i];
            grow_surface(i+1,top?offsets[top-1]:INT_MAX,offsets[end]);
        }
    }
    for(unsigned i=0;i<job.axis_count;++i){
        const struct Vertical *r=cached.axis_bounds+i;
        if(r->bottom>r->top)grow_axis(i,r->top,r->bottom);
    }
    return 1;
}

static void cache_layout(void)
{
    strcpy(cached.url,job.url);
    memcpy(cached.ansi,job.ansi,job.bytes);
    memcpy(cached.groups,job.groups,job.bands*sizeof(*job.groups));
    cached.inset_count=flow_inset_count;
    if(flow_inset_count)memcpy(cached.insets,flow_insets,flow_inset_count*sizeof(*flow_insets));
    cached.tab_count=flow_tab_count;
    if(flow_tab_count)memcpy(cached.tabs,flow_tabs,flow_tab_count*sizeof(*flow_tabs));
    cached.margin_count=job.margin_count;cached.axis_count=job.axis_count;
    if(job.axis_count){
        memcpy(cached.axes,job.axes,job.axis_count*sizeof(*job.axes));
        memcpy(cached.axis_bounds,axis_bounds,job.axis_count*sizeof(*axis_bounds));
    }
    if(job.margin_count)memcpy(cached.margins,job.margins,job.margin_count*sizeof(*job.margins));
    for(unsigned i=0;i<job.image_count;++i){
        const TbFlowImage *image=flow_images+i;
        cached.images[i]=(struct ImageBox){image->at,image->thumb->w,image->thumb->h,image->flags};
    }
    cached.float_count=job.float_count;
    if(job.float_count)memcpy(cached.floats,job.floats,job.float_count*sizeof(*job.floats));
    cached.bytes=job.bytes;
    cached.bands=job.bands;
    cached.image_count=job.image_count;
    cached.wide=wide_mode;
    cached.acp=job.acp;
    cached.format=job.format;
    cached.client_width=job.client_width;
    cached.bank=active_bank;
    cached.rows=count;
    cached.height=height;
}

static void release_probe(void)
{
    if(job.dc){
        if(job.old_font && job.old_font!=HGDI_ERROR)SelectObject(job.dc,job.old_font);
        ReleaseDC(job.probe,job.dc);
    }
    if(job.probe)DestroyWindow(job.probe);
    job.dc=NULL;
    job.probe=NULL;
    job.paint_only=0;
    job.preview.right_start=0;
}

void tb_flow_clear(void)
{
    release_probe();
    count=height=0;
    flow_surfaces=NULL;flow_surface_count=0;
    source=NULL;
    flow_images=NULL;
    flow_insets=NULL;flow_inset_count=0;
    flow_tabs=NULL;flow_tab_count=0;
}

int tb_flow_pending(void){return job.probe!=NULL || job.paint_only;}
unsigned tb_flow_permille(void)
{
    int measured=job.preview.right_start?
        job.preview.lane[0].at+job.preview.lane[1].at-job.preview.right_start:job.at;
    return units>0?(unsigned)measured*1000u/(unsigned)units:0;
}
int tb_flow_ready_at(int at)
{
    if(job.preview.right_start)
        return at<job.preview.left_end || (at>=job.preview.right_start && at<job.preview.right_end);
    return !tb_flow_pending() || at<job.at;
}

static int CALLBACK wrap_a(char *p,int i,int n,int act)
{return tb_break_map_query(&probe_breaks,p,i,n,act,0);}
static int CALLBACK wrap_w(WCHAR *p,int i,int n,int act)
{return tb_break_map_query(&probe_breaks,p,i,n,act,1);}

/* One UI-owned measuring control survives between slices. Only the prefix
 * whose horizontal grouping is finished is published to the reader. */
int tb_flow_begin(HWND edit,const char *url,const TbFlowBand *groups,unsigned bands,
                  const TbFlowImage *images,unsigned image_count,const TbFlowInset *insets,unsigned inset_count,
                  const TbFlowTab *tabs,unsigned tab_count,
                  const TbBlockMargin *margins,unsigned margin_count,const TbPadPaint *pad_paint,
                  const TbBlockMargin *axes,unsigned axis_count,
                  const TbFlowSurface *surfaces,unsigned surface_count,const TbFlowFloat *floats,unsigned float_count,
                  char *ansi,WCHAR *wide,int u)
{
    tb_flow_clear();
    if(!bands || bands>TB_ART_BANDS || image_count>TB_ART_IMAGE_VIEWS || inset_count>TB_ART_MARKS ||
       float_count>TB_ART_FLOATS || axis_count>TB_FLEX_PAIRS ||
       tab_count>TB_FLOW_TABS || margin_count>TB_ART_MARGINS || surface_count>TB_ART_SURFACES || !aa_ready()){
#ifdef TB_AUTO_DEBUG
        TB_DEBUG_LOG("flow-fallback","input bands=%u images=%u tabs=%u margins=%u surfaces=%u ready=%d text=%d has-tab=%d",bands,image_count,tab_count,margin_count,surface_count,aa_ready(),!!*ansi,!!strchr(ansi,'\t'));
#endif
        return 0;
    }
    size_t bytes=strlen(ansi);
    if(bytes>TB_BREAK_MAX || strlen(url)>TB_ADDRESS_LIMIT)return 0;
    units=(int)bytes;
    if(u){
        units=MultiByteToWideChar(CP_ACP,0,ansi,-1,wide,TB_BREAK_MAX+1)-1;
        if(units<0)return 0;
    }
    unsigned paint_slots=0;
    for(unsigned g=0;g<bands;++g){
        int a=groups[g].at,b=g+1<bands?groups[g+1].at:units;
        if(groups[g].lane==TB_FLOW_PAINT_GRID){
            unsigned n=groups[g].center,top=0;
            int repeat=groups[g].x==TB_PAINT_GRID_REPEAT_ROWS;
            if(n>(repeat?TB_PAINT_GRID_CELLS:TB_PAINT_GRID_ROWS) || g+n>=bands || a>units || groups[g].surface>surface_count ||
               (a && (u?wide[a-1]:ansi[a-1])!='\n'))return 0;
            unsigned height=groups[g].line_height;
            for(unsigned i=1;i<=n;++i){
                const TbFlowBand *item=groups+g+i;
                if(item->at!=a || item->lane!=TB_FLOW_PAINT_ITEM || !item->surface || item->surface>surface_count ||
                   (!repeat && item->gap<top) || !item->line_height || item->gap+item->line_height>height)return 0;
                top=item->gap+item->line_height;
            }
            g+=n;
            if(g+1<bands && groups[g+1].at!=a)return 0;
            if(g+1==bands && a!=units)return 0;
            paint_slots+=2*n+2;
            continue;
        }
        if(groups[g].lane==TB_FLOW_TEXT_GRID){
            unsigned n=groups[g].center,used=0;
            int natural=!groups[g].line_height,single=natural && groups[g].x==TB_PAINT_GRID_SINGLE;
            int paint_only=natural && groups[g].x==TB_PAINT_GRID_REPEAT;
            int media=natural && groups[g].x==TB_PAINT_GRID_MEDIA;
            unsigned rows=single?TB_PAINT_GRID_CELLS:TB_PAINT_GRID_ROWS;
            unsigned peer=0;
            if(groups[g].align){
                if(!media || n!=4 || groups[g].align>TB_GRID_PEER_FIRST || groups[g].w<2)return 0;
                peer=g+(groups[g].align==TB_GRID_PEER_FIRST?1:n);
            }
            if(!n || n>(natural?TB_PAINT_GRID_CELLS:TB_PAINT_GRID_ROWS) || g+n>=bands || b!=a ||
               groups[g].surface>surface_count || (natural && groups[g].w>rows))return 0;
            int has_text=0;
            for(unsigned i=g+1;i<=g+n;++i){
                const TbFlowBand *item=groups+i;
                int start=item->at,end=i+1<bands?item[1].at:units;
                if(item->lane!=TB_FLOW_TEXT_ITEM || item->surface>surface_count || item->inner>surface_count ||
                   start>end || end>units ||
                   (start && (u?wide[start-1]:ansi[start-1])!='\n'))return 0;
                has_text|=start<end;
                if(i==peer && (item->gap!=3 || item->center || start==end))return 0;
                if(paint_only){
                    if(start!=end || item->center || item->pad_left>TB_FLEX_HEIGHT_MAX)return 0;
                    if(!item->gap){
                        if(item->pad_left || !item->inner || !surfaces[item->inner-1].positioned)return 0;
                        continue;
                    }
                    if(!item->pad_left)return 0;
                }
                if(natural){
                    unsigned mask;
                    if(single){
                        if(!item->gap || item->gap>groups[g].w || item->center || start==end)return 0;
                        mask=1u<<(item->gap-1);
                    }else mask=tb_grid_occupancy(item->gap,item->center);
                    if(!mask || item->w<(paint_only || (media && item->center==4)?1u:32u) || (used&mask))return 0;
                    used|=mask;
                }else{
                    if(!item->center || item->gap+item->center>groups[g].line_height)return 0;
                    for(unsigned j=g+1;j<i;++j){
                        const TbFlowBand *other=groups+j;
                        if(item->gap<other->gap+other->center && other->gap<item->gap+item->center)return 0;
                    }
                }
            }
            if(!has_text && !paint_only)return 0;
            g+=n;
            paint_slots+=2*n+2;
            continue;
        }
        if(b<=a || b>units || (a && (u?wide[a-1]:ansi[a-1])!='\n')){
#ifdef TB_AUTO_DEBUG
            TB_DEBUG_LOG("flow-fallback","band=%u at=%d next=%d units=%d",g,a,b,units);
#endif
            return 0;
        }
    }
    for(unsigned i=0;i<float_count;++i){const TbFlowFloat *f=floats+i;
        if(f->begin<groups[0].at || f->begin>=f->after ||
           f->after>f->limit || f->limit>units || (i && f->begin<floats[i-1].limit) ||
           (f->begin && (u?wide[f->begin-1]:ansi[f->begin-1])!='\n') ||
           (f->box && f->after<units && (u?wide[f->after-1]:ansi[f->after-1])!='\n') ||
           (!f->box && (f->after>=f->limit || (f->limit<units && (u?wide[f->limit-1]:ansi[f->limit-1])!='\n'))))return 0;
    }
    flow_surfaces=surfaces;flow_surface_count=surface_count;
    for(unsigned i=0;i<surface_count;++i)paint_y[i]=(struct Vertical){INT_MAX,0};
    source=u?(void*)wide:(void*)ansi;
    wide_mode=u;
    flow_images=images;
    flow_insets=insets;flow_inset_count=inset_count;
    flow_tabs=tabs;flow_tab_count=tab_count;
    memset(&job,0,sizeof(job));
    job.inner_first=job.inner_split=job.inner_end=-1;
    job.groups=groups;
    job.bands=bands;
    job.image_count=image_count;
    job.floats=floats;job.float_count=float_count;
    job.margins=margins;
    job.pad_paint=pad_paint;
    job.axes=axes;job.axis_count=axis_count;
    if(axis_count)memset(axis_bounds,0,axis_count*sizeof(*axis_bounds));
    job.margin_count=margin_count;
    job.ansi=ansi;
    job.wide=wide;
    job.acp=GetACP();
    job.url=url;
    job.bytes=bytes;
    job.at=groups[0].at;
    RECT client;
    SendMessageA(edit,EM_GETRECT,0,(LPARAM)&job.format);
    GetClientRect(edit,&client);
    job.client_width=client.right;
#ifdef TB_AUTO_DEBUG
    if(tb_debug_enabled()){
        unsigned shown=bands<16?bands:8;
        for(unsigned i=0;i<shown;++i){
            int end=i+1<bands?groups[i+1].at:units;
            TB_DEBUG_LOG("flow-band","i=%u at=%u end=%d lane=%u inner=%u axes=%u",
                i,groups[i].at,end,groups[i].lane,groups[i].inner,groups[i].axes);
        }
        for(unsigned i=bands>=16?bands-8:shown;i<bands;++i){
            int end=i+1<bands?groups[i+1].at:units;
            TB_DEBUG_LOG("flow-band","i=%u at=%u end=%d lane=%u inner=%u axes=%u",
                i,groups[i].at,end,groups[i].lane,groups[i].inner,groups[i].axes);
        }
    }
#endif
    if(cached_layout())return 1;
    /* Every hard break uses a source row, even when columns share a visual row.
     * If the arena cannot fit those rows, select native layout before painting. */
    if(bytes+paint_slots>=ROW_LIMIT){
        unsigned remaining=ROW_LIMIT;
        for(size_t i=0;i<bytes;++i){
            if(ansi[i]=='\n' && !--remaining)return 0;
        }
    }
    select_bank(cached.bank^1u);
    memset(card_end[active_bank],0,sizeof(card_end[0]));
    memset(card_top[active_bank],0,sizeof(card_top[0]));
    offsets[0]=0;
    if(!bytes){job.paint_only=1;return 1;}
    DWORD style=WS_CHILD|ES_MULTILINE|ES_READONLY|ES_AUTOVSCROLL;
    HWND parent=GetParent(edit);
    HINSTANCE instance=GetModuleHandleA(NULL);
    HWND probe=u?CreateWindowExW(0,L"EDIT",L"",style,0,0,client.right,500,parent,NULL,instance,NULL):
                 CreateWindowExA(0,"EDIT","",style,0,0,client.right,500,parent,NULL,instance,NULL);
    if(!probe)return 0;
    job.probe=probe;
    job.dc=GetDC(probe);
    if(!job.dc){tb_flow_clear();return 0;}
    job.old_font=SelectObject(job.dc,tb_ui_reader_font());
    SendMessageA(probe,WM_SETFONT,(WPARAM)tb_ui_reader_font(),FALSE);
    SendMessageA(probe,EM_SETMARGINS,3,0);
    return 1;
}

static int unit_at(int at){return wide_mode?job.wide[at]:(BYTE)job.ansi[at];}

static int measure_glyph(int at,int end,int *size)
{
    unsigned key=(unsigned)unit_at(at);int n=1;
    if(at+1<end){unsigned next=(unsigned)unit_at(at+1);
        if(wide_mode?(key>=0xd800 && key<=0xdbff && next>=0xdc00 && next<=0xdfff):IsDBCSLeadByteEx(job.acp,(BYTE)key)){
            n=2;key=wide_mode?0x10000u+((key-0xd800u)<<10)+next-0xdc00u:(key<<8)|next;
        }
    }
    unsigned h=(key^(key>>8))&255u;
    if(job.keys[h]!=key+1){
        SIZE extent;
        if(!(wide_mode?GetTextExtentPoint32W(job.dc,job.wide+at,n,&extent):GetTextExtentPoint32A(job.dc,job.ansi+at,n,&extent)))return -1;
        job.keys[h]=key+1;job.widths[h]=(unsigned short)extent.cx;
    }
    *size=n;return job.widths[h];
}

static int append_row(const TbFlowBand *band,int a,int b,int pen,int h,int positioned)
{
    if(job.used==ROW_LIMIT || b-a>TB_FLOW_ROW_UNITS)return 0;
    struct Row r={(unsigned short)a,(unsigned short)b,band->x,band->w,0,0,(unsigned short)job.font_size,
                  (unsigned short)h,(unsigned short)((h-job.glyph_height)/2),0,0,(unsigned char)positioned,0,0,(unsigned char)band->surface};
    if(job.margin_count){
        while(job.next_margin_top<job.margin_count && job.margins[job.next_margin_top].at<=a){
            const TbBlockMargin *m=job.margins+job.next_margin_top++;
            if(m->at==a && (m->top || m->inside_top || m->gap))
                r.before=(unsigned short)job.next_margin_top;
        }
        while(job.next_margin_bottom<job.margin_count && job.margins[job.next_margin_bottom].at<=b){
            const TbBlockMargin *m=job.margins+job.next_margin_bottom++;
            if(m->at>=a && (m->inside_bottom || m->bottom>edge(r.after)->bottom))
                r.after=(unsigned short)job.next_margin_bottom;
        }
    }
    if(job.image<job.image_count && flow_images[job.image].at==(unsigned)a){
        const TbFlowImage *image=flow_images+job.image;
        const TbImageView *thumb=image->thumb;
        int root=image->flags&TB_FLOW_IMAGE_ROOT;
        int width=root?job.client_width:band->w;
        int left=root?0:band->x;
        if(b!=a || thumb->w>(unsigned)width)return 0;
        int x=left+(width-(int)thumb->w)/2;
        if(thumb->w<=32 && thumb->h<=32){
            if(!band->align)x=band->x;
            else if(band->align!=TB_ALIGN_CENTER)x=band->x+band->w-(int)thumb->w;
        }
        r.x=(unsigned short)x;r.w=(unsigned short)thumb->w;
        r.line_height=(unsigned short)thumb->h;
        picture[job.image]=(struct Picture){(unsigned short)x,1};r.image=(unsigned char)++job.image;
    }else if(pen<band->w && band->align){
        int shift=band->w-pen;
        if(band->align==TB_ALIGN_CENTER)shift/=2;
        r.x+=(unsigned short)shift;r.w-=(unsigned short)shift;
    }
    rows[job.used++]=r;
    return 1;
}

static unsigned first_tab(int at)
{
    unsigned a=0,b=flow_tab_count;
    while(a<b){unsigned m=(a+b)/2;if(flow_tabs[m].at<at)a=m+1;else b=m;}
    return a;
}

static int flow_font(unsigned px)
{
    if(job.font_size!=px){
        HFONT font=tb_ui_reader_font_size(px);
        TEXTMETRICA metrics;
        HGDIOBJ prev=SelectObject(job.dc,font);
        if(!prev || prev==HGDI_ERROR || !GetTextMetricsA(job.dc,&metrics))return 0;
        job.glyph_height=metrics.tmHeight;
        job.tab_width=8*(metrics.tmAveCharWidth>0?metrics.tmAveCharWidth:1);
        if(job.glyph_height<1 || job.glyph_height>(int)TB_READER_ROW_MAX)return 0;
        job.font_size=px;
        SendMessageA(job.probe,WM_SETFONT,(WPARAM)font,FALSE);
        memset(job.keys,0,sizeof(job.keys));
    }
    return 1;
}
/* Keep a single source unit per literal tab. The default stops are relative
 * to the visual row, including a new origin after an author-width wrap. */
static int tab_advance(int pen,int step)
{ return step?step-pen%step:0; }

static int space_width(void)
{
    if(job.keys[' ']!=' '+1){
        SIZE space;
        if(!(wide_mode?GetTextExtentPoint32W(job.dc,L" ",1,&space):GetTextExtentPoint32A(job.dc," ",1,&space)))return -1;
        job.keys[' ']=' '+1;
        job.widths[' ']=(unsigned short)space.cx;
    }
    return job.widths[' '];
}

static int tab_interval(unsigned size)
{
    if(!size)return job.tab_width;
    unsigned amount=(size&~TB_CSS_TAB_PIXELS)-1;
    if(!amount)return 0;
    int scale=(size&TB_CSS_TAB_PIXELS)?1:space_width();
    if(scale<0)return -1;
    int pixels=(int)((amount*(unsigned)scale+50u)/100u);
    return pixels?pixels:1;
}

static int contains_tab(int a,int b)
{
    if(!wide_mode)return memchr(job.ansi+a,'\t',(size_t)(b-a))!=NULL;
    for(;a<b;++a)if(job.wide[a]=='\t')return 1;
    return 0;
}

static int flow_row_height(const TbFlowBand *band)
{ return band->line_height>job.glyph_height?band->line_height:job.glyph_height; }

/* Fit complete short link boxes together. Long labels remain readable as
 * ordinary wrapping text; a fixed grid row either fits or falls back intact. */
static int cell_fragments(const TbFlowBand *band,int a,int b,int h,int group_start)
{
    unsigned depth=0,inset=first_inset(a);
    int tab_step=-1;
    do{
        int at=a,pen=0,last=0,last_pen=0;
        while(at<b){
            unsigned c=unit_at(at);
            int n=1,w=c=='\t'?0:measure_glyph(at,b,&n);
            if(w<0)return 0;
            int left=0,right=0;
            while(inset<flow_inset_count && flow_insets[inset].end<=at)++inset;
            if(inset<flow_inset_count){
                const TbFlowInset *box=flow_insets+inset;
                if(box->begin==at)left=box->left;
                if(box->end==at+n)right=box->right;
            }
            if(c=='\t'){
                if(tab_step<0 && (tab_step=tab_interval(band->tab_size))<0)return 0;
                w=tab_advance(pen+left,tab_step);
                if(at==a && left+w+right>band->w)w=band->w-left-right;
                if(w<0)return 0;
            }
            /* Keep spaces in the native string, avoiding a line of its own
             * for invisible separators at the ends of a cell or its line. */
            if(c==' ' && (at==a || at+1==b || pen+w+left+right>band->w))w=0;
            if(pen+w+left+right>band->w || at+n-a>TB_FLOW_ROW_UNITS){
                if(at==a)return 0;
                if(last>a){at=last;pen=last_pen;inset=first_inset(at);}
                break;
            }
            glyphs[at]=(unsigned short)((pen+left)|(left?GLYPH_LEFT:0)|(right?GLYPH_RIGHT:0));
            if(n==2)advances[at]=65535;
            advances[at+n-1]=(unsigned short)(pen+left+w);
            pen+=left+w+right;
            if(n==1 && tb_cell_break(at>a?unit_at(at-1):0,c,at+1<b?unit_at(at+1):0)){
                last=at+1;last_pen=pen;
            }
            at+=n;
        }
        if(job.used-group_start==TB_CELL_FRAGMENTS ||
           !append_row(band,a,at,pen,h,job.used==group_start?CELL_FIRST:CELL_FRAGMENT))return 0;
        rows[job.used-1].y=(unsigned short)depth++;
        a=at;
    }while(a<b);
    return 1;
}

/* A hard source row is one small transaction. Cells exclude the projected
 * pipes; if the geometry fails, ordinary wrapping shows all original units. */
static int cell_rows(const TbFlowBand *band,int a,int b,int h,unsigned tab)
{
    if(band->lane || band->inner || band->align ||
       (job.image<job.image_count && flow_images[job.image].at<=(unsigned)b))return 0;
    int first=job.used;
    unsigned top=job.next_margin_top,bottom=job.next_margin_bottom,cols=0,x=0;
    for(;;){
        int sep=tab<flow_tab_count && flow_tabs[tab].at<b;
        int end=sep?flow_tabs[tab].at:b;
        unsigned edge=sep?flow_tabs[tab].x&TB_TAB_X:band->w;
        if(++cols>TB_TABLE_COLS || (sep && (!(flow_tabs[tab].x&TB_TAB_CELL) ||
           end<a || unit_at(end)!='|')) || edge<=x+2*TB_CELL_INSET || edge>band->w)break;
        TbFlowBand cell=*band;
        cell.x=(unsigned short)(band->x+x+TB_CELL_INSET);
        cell.w=(unsigned short)(edge-x-2*TB_CELL_INSET);
        if(!cell_fragments(&cell,a,end,h,first))break;
        if(!sep)return 1;
        a=end+1;x=edge;++tab;
    }
    job.used=first;job.next_margin_top=top;job.next_margin_bottom=bottom;
    return 0;
}

static int positioned_rows(const TbFlowBand *band,int a,int b,int padded)
{
    int east=wide_mode || job.acp==936;
    if(east)tb_break_map_prepare(&probe_breaks,wide_mode?(const void*)(job.wide+a):(const void*)(job.ansi+a),b-a,wide_mode);
    int start=a;
    do{
        int stop=start;
        while(stop<b && unit_at(stop)!='\r' && unit_at(stop)!='\n')++stop;
        int grid=0;
        unsigned tab=first_tab(start);
        if(tab<flow_tab_count && flow_tabs[tab].at<stop)grid=1;
        unsigned flags=grid?flow_tabs[tab].x:0;
        int leading=0;
        if(flags&TB_TAB_LEAD){
            if(flow_tabs[tab].at!=start || (flags&TB_TAB_WRAP))return 0;
            leading=(int)(flags&TB_TAB_X);
            ++tab;
        }
        /* A wrapped table row always continues in its final cell. A
         * two-cell row uses the first stop as before; a shared multi-cell
         * row can have several fixed stops before that continuation. */
        unsigned final_tab=(flags&TB_TAB_WRAP)?first_tab(stop)-1:tab;
        int divider=(flags&TB_TAB_WRAP)?(int)(flow_tabs[final_tab].x&TB_TAB_X):0;
        unsigned px=(flags&TB_TAB_SMALL)?TB_TABLE_SMALL_FONT:
                    (flags&TB_TAB_COMPACT)?TB_TABLE_COMPACT_FONT:band->font_size;
        if(!flow_font(px))return 0;
        int tab_step=-1;
        if(leading){
            /* Real cell separators include a space after their tab. Match
             * its glyph advance without adding a character to the row. */
            int width=space_width();
            if(width<0)return 0;
            leading+=width;
        }
        int h=flow_row_height(band),at=start;
        if(flags&TB_TAB_CELL){
            if(cell_rows(band,start,stop,h,tab))goto hard_row_done;
#ifdef TB_AUTO_DEBUG
            TB_DEBUG_LOG("table-wrap-fallback","native=%d end=%d",start,stop);
#endif
            grid=0;
        }
        do{
            unsigned inset=first_inset(at),next_tab=tab;
            int line=at,pen=at==start?leading:divider,wrap=at,wrap_pen=pen,box_end=at,right=0;
            while(at<stop){
                int n=1,w=0,left=0,trailing=0;
                unsigned flags=0;
                while(inset<flow_inset_count && flow_insets[inset].end<=at)++inset;
                if(at>=box_end && at>line && (east?tb_break_boundary(&probe_breaks,at-a):(unit_at(at-1)==' ' || unit_at(at-1)=='\t'))){
                    wrap=at;wrap_pen=pen;
                }
                if(padded && inset<flow_inset_count && flow_insets[inset].begin==at && flow_insets[inset].end<=stop){
                    const TbFlowInset *box=flow_insets+inset;
                    int needed=box->left+box->right;
                    for(int i=at;i<box->end && needed<=band->w;){
                        int len=1,step;
                        if(unit_at(i)=='\t'){
                            if(tab_step<0 && (tab_step=tab_interval(band->tab_size))<0)return 0;
                            step=tab_advance(pen+needed-box->right,tab_step);
                        }else step=measure_glyph(i,box->end,&len);
                        if(step<0)return 0;
                        needed+=step;i+=len;
                    }
                    if(needed<=band->w){
                        if(pen+needed>band->w && at>line)break;
                        box_end=box->end;left=box->left;right=box->right;
                    }
                }
                if(unit_at(at)=='\t'){
                    if(grid && next_tab<flow_tab_count && flow_tabs[next_tab].at==at){
                        w=(int)(flow_tabs[next_tab++].x&TB_TAB_X)-pen;if(w<0)return 0;
                        if(divider && next_tab==final_tab+1){wrap=at+1;wrap_pen=pen+w;}
                    }else if(grid && at>start && unit_at(at-1)=='\t'){
                        /* Consecutive table separator placeholders consume no width. */
                        w=0;
                    }else{
                        if(tab_step<0 && (tab_step=tab_interval(band->tab_size))<0)return 0;
                        w=tab_advance(pen+left,tab_step);
                        int room=band->w-left-(at+1==box_end?right:0);
                        if(at==line && w>room)w=room;
                        if(w<0)return 0;
                    }
                }else{w=measure_glyph(at,stop,&n);if(w<0)return 0;}
                if(at+n==box_end)trailing=right;
                if(pen+left+w+trailing>band->w || at-line+n>TB_FLOW_ROW_UNITS){
                    if(at==line)return 0;
                    if(wrap>line){at=wrap;pen=wrap_pen;}
                    break;
                }
                if(left)flags|=GLYPH_LEFT;
                if(trailing)flags|=GLYPH_RIGHT;
                glyphs[at]=(unsigned short)((pen+left)|flags);
                if(n==2)advances[at]=65535;
                advances[at+n-1]=(unsigned short)(pen+left+w);
                pen+=left+w+trailing;at+=n;
            }
            if(grid && at<stop && (!divider || at<=(int)flow_tabs[final_tab].at))return 0;
            if(!append_row(band,line,at,pen,h,1))return 0;
        }while(at<stop);
hard_row_done:
        if(stop==b)return 1;
        start=stop+1;
        if(unit_at(stop)=='\r' && start<b && unit_at(start)=='\n')++start;
    }while(start<b);
    return b!=units || (flow_font(band->font_size) && append_row(band,b,b,0,flow_row_height(band),1));
}

typedef struct {int y,bottom,limit,resume;} FloatPrefix;
static int add_chunk_with_inset(const TbFlowBand *band,int a,int b,int padded,FloatPrefix *wrap)
{
    HWND probe=job.probe;
    char *ansi=job.ansi;
    WCHAR *wide=job.wide;
    int u=wide_mode;
    UINT acp=job.acp;
    if(a)SetWindowTextA(probe,""); /* Avoid rewrapping the preceding chunk. */
    unsigned tab=first_tab(a);
    if(padded || (tab<flow_tab_count && flow_tabs[tab].at<b) || (band->tab_size && contains_tab(a,b))){
        if(wrap){wrap->resume=a;return 1;} /* No narrow positioned geometry. */
        return positioned_rows(band,a,b,padded);
    }
    if(!flow_font(band->font_size))return 0;
    int row_height=flow_row_height(band);
    RECT r=job.format;r.left=band->x;r.right=r.left+band->w;SendMessageA(probe,EM_SETRECTNP,0,(LPARAM)&r);
    int wb=(u || acp==936) && tb_break_map_prepare(&probe_breaks,u?(void*)(wide+a):(void*)(ansi+a),b-a,u);
    if(u){WCHAR save=wide[b];wide[b]=0;SendMessageW(probe,EM_SETWORDBREAKPROC,0,wb?(LPARAM)wrap_w:0);SetWindowTextW(probe,wide+a);wide[b]=save;}
    else{char save=ansi[b];ansi[b]=0;SendMessageA(probe,EM_SETWORDBREAKPROC,0,wb?(LPARAM)wrap_a:0);SetWindowTextA(probe,ansi+a);ansi[b]=save;}
    if((u?GetWindowTextLengthW(probe):GetWindowTextLengthA(probe))!=b-a)return 0;
    int lines=(int)SendMessageA(probe,EM_GETLINECOUNT,0,0);
    for(int l=0;l<lines;++l){int start=(int)SendMessageA(probe,EM_LINEINDEX,l,0);if(start<0)return 0;
        start+=a;if(start==b && b<units)break;
        int n=(int)SendMessageA(probe,EM_LINELENGTH,start-a,0),end=start+n;
        if(n<0 || end>b)return 0;
        /* EDIT can fit more thin glyphs than a display row can paint. Keep
         * the fixed row buffers and split at a glyph boundary, not a byte. */
        do{
            int at=start,pen=0;
            while(at<end){
                int len=1,w;
                if(unit_at(at)=='\t'){
                    w=tab_advance(pen,job.tab_width);
                    if(pen+w>band->w)w=pen<band->w?band->w-pen:0;
                }else w=measure_glyph(at,end,&len);
                if(w<0)return 0;
                if(at-start+len>TB_FLOW_ROW_UNITS)break;
                pen+=w;if(pen>=65535)return 0;
                if(len==2)advances[at]=65535;
                advances[at+len-1]=(unsigned short)pen;at+=len;
            }
            if(wrap){
                unsigned top=job.next_margin_top,bottom=job.next_margin_bottom;
                if(!append_row(band,start,at,pen,row_height,0))return 0;
                const struct Row *row=rows+job.used-1;
                int gap=vertical_space(row->before,wrap->bottom);
                if(wrap->y+gap>=wrap->limit){
                    job.next_margin_top=top;job.next_margin_bottom=bottom;--job.used;
                    wrap->resume=start;
                    return 1;
                }
                wrap->y+=gap+row->line_height;
                wrap->bottom=row->after;
            }else if(!append_row(band,start,at,pen,row_height,0))return 0;
            start=at;
        }while(start<end);
    }
    return 1;
}

static int add_chunk(const TbFlowBand *band,int a,int b,FloatPrefix *wrap)
{
    int labels=band->lane>=TB_FLOW_LABEL_FIRST && band->lane<=TB_FLOW_LABEL_LAST;
    unsigned inset=first_inset(a);
    int padded=!labels && inset<flow_inset_count && flow_insets[inset].begin<b;
    return add_chunk_with_inset(band,a,b,padded,wrap);
}

/* Retain the short three-link fast path. Do not fold soft-wrapped labels. */
static int fold_labels(unsigned g,int first)
{
    if(job.used-first<3)return 0;
    for(int i=first;i<job.used;++i)if(rows[i].before || rows[i].after)return 0;
    const TbFlowBand *items=job.groups+g-2;
    struct Row *r=rows+first;
    int widths[3],sum=2*items[2].gap;
    for(int k=0;k<3;++k){
        widths[k]=width_at(r+k,r[k].end);
        /* Label packing publishes widths smaller than the item boxes. A
         * common surrounding surface is safe; independent item paint is not. */
        if(r[k].at!=items[k].at || !widths[k] || r[k].surface!=r[0].surface)return 0;
        sum+=widths[k]+items[k].pad_left+items[k].pad_right;
    }
    for(int j=first+3;j<job.used;++j)if(rows[j].end!=rows[j].at)return 0;
    if(sum>items[2].w)return 0;
    int x=items[2].x+(items[2].center?(items[2].w-sum)/2:0);
    int step=0;
    for(int k=0;k<3;++k){
        x+=items[k].pad_left;
        r[k].x=(unsigned short)x;
        r[k].leading=items[k].pad_left;
        r[k].label=1;
        r[k].w=(unsigned short)(widths[k]+items[k].pad_right);
        r[k].y=(unsigned short)height;
        slots[height][k]=(unsigned short)(first+k+1);
        x+=widths[k]+items[k].pad_right+items[2].gap;
        if(step<r[k].line_height)step=r[k].line_height;
    }
    offsets[height+1]=offsets[height]+step;
    ++height;
    return 1;
}

static void publish_gap(int pixels);

static int fold_menu(unsigned g,int first)
{
    unsigned start=g;
    while(start && job.groups[start].lane!=TB_FLOW_MENU_FIRST && g-start+1<TB_FLEX_ITEMS)--start;
    unsigned n=g-start+1;
    if(job.groups[start].lane!=TB_FLOW_MENU_FIRST || n<2 || job.used-first<(int)n)return 0;
    const TbFlowBand *list=job.groups+start;
    struct Row *r=rows+first;
    int widths[TB_FLEX_ITEMS],sum=0,step=0,equal_height=1;
    for(unsigned k=0;k<n;++k){
        const TbFlowBand *item=list+k;
        if(r[k].at!=item->at || r[k].at==r[k].end || item->x!=list->x || item->w!=list->w ||
           r[k].image || r[k].before || r[k].after)return 0;
        /* An item that soft-wrapped is not a natural one-line float. */
        if(r[k].end<units && unit_at(r[k].end)!='\r' && unit_at(r[k].end)!='\n')return 0;
        int left,right;
        tb_flow_padding(first+(int)k,r[k].end-1,r[k].end,&left,&right);
        widths[k]=width_at(r+k,r[k].end)+right;
        if(widths[k]<=0)return 0;
        sum+=widths[k];
        if(step<r[k].line_height)step=r[k].line_height;
        if(r[k].line_height!=r[0].line_height)equal_height=0;
    }
    /* Equal heights allow us to place static floats in greedy rows without a
     * general exclusion map. Decide all breaks before publishing anything. */
    unsigned breaks=1u<<n,lines=1;
    if(sum>list->w){
        int pen=0;
        if(!equal_height)return 0;
        for(unsigned k=0;k<n;++k){
            if(widths[k]>list->w)return 0;
            if(pen+widths[k]>list->w){breaks|=1u<<k;++lines;pen=0;}
            pen+=widths[k];
        }
        if(lines==n)return 0;
    }
    publish_gap(vertical_space(0,job.pending_bottom));
    job.pending_bottom=0;
    for(unsigned a=0;a<n;){
        unsigned b=a+1;while(!(breaks&(1u<<b)))++b;
        int x=list->x;
        for(unsigned k=a;k<b;++k){
            if(k+1==n && job.groups[g].lane==TB_FLOW_MENU_RIGHT)x=list->x+list->w-widths[k];
            r[k].x=(unsigned short)x;r[k].w=(unsigned short)widths[k];r[k].y=(unsigned short)height;
            x+=widths[k];
        }
        slots[height][0]=(unsigned short)(first+a+1);
        slots[height][1]=MENU_SLOT;slots[height][2]=(unsigned short)(b-a);
        offsets[height+1]=offsets[height]+step;
        ++height;a=b;
    }
#ifdef TB_AUTO_DEBUG
    TB_DEBUG_LOG("float-menu","items=%u lines=%u content=%u px natural=%d px",n,lines,list->w,sum);
#endif
    return (int)n;
}

static int lane_extent(int first,int end)
{
    int total=0,bottom=0;
    for(int i=first;i<end;++i){
        const struct Row *r=rows+i;
        total+=vertical_space(r->before,bottom)+r->line_height;
        bottom=r->after;
    }
    return total+vertical_space(0,bottom);
}

static void paint_fixed_end(unsigned surface)
{
    if(!surface)return;
    if(card_end[active_bank][surface-1]<height)card_end[active_bank][surface-1]=(unsigned short)height;
    grow_surface(surface,INT_MAX,offsets[height]);
}

#define REVERSE_CROSS 8u
static void merge_lanes(int first,int split,int third,int end,unsigned grid_flags)
{
    int count=split<=first?1:third>split && third<end?3:2;
    int cursor[3]={first,split,third};
    int limit[3]={count==1?end:split,count==3?third:end,end};
    int reversed=(grid_flags&TB_GRID_REVERSE) && count==2;
    if(reversed){cursor[0]=split;cursor[1]=first;limit[0]=end;limit[1]=split;}
    int y=offsets[height];
    int event[3];
    unsigned short active[3]={0,0,0};
    for(int i=0;i<count;++i)event[i]=y+vertical_space(rows[cursor[i]].before,0);
    if(grid_flags&TB_GRID_VCENTER){
        int delta=lane_extent(cursor[0],limit[0])-lane_extent(cursor[1],limit[1]);
        if(delta>0)event[1]+=delta/2;
        else event[0]+=-delta/2;
    }
    int tail[3]={-1,-1,-1},extra[3]={0,0,0};
    unsigned surfaces[3]={0,0,0};
    if(job.card_lanes){
        int extent[3],highest=0;
        for(int i=0;i<count;++i){
            extent[i]=lane_extent(cursor[i],limit[i]);
            if(extent[i]>highest)highest=extent[i];
        }
        for(int i=0;i<count;++i){
            unsigned lane=(unsigned)(i^reversed);
            if(!(job.card_lanes&(1u<<lane)) || extent[i]==highest)continue;
            int at=(int)job.card_tail[lane]-1;
            if(at>cursor[i] && at<limit[i]){tail[i]=at;extra[i]=highest-extent[i];}
            surfaces[i]=job.card_surface[lane];
        }
    }
    int fixed_end[3]={0,0,0};
    unsigned fixed_surface[3]={0,0,0};
    if(job.fixed_item[0]){
        int cross=0,extent[3];
        if(grid_flags&REVERSE_CROSS)for(int i=0;i<count;++i){
            int natural=lane_extent(cursor[i],limit[i]);
            extent[i]=natural>job.fixed_item[i]?natural:job.fixed_item[i];
            if(extent[i]>cross)cross=extent[i];
        }
        for(int i=0;i<count;++i){
            if(cross)event[i]+=cross-extent[i];
            fixed_end[i]=event[i]+job.fixed_item[i]-vertical_space(rows[cursor[i]].before,0);
            fixed_surface[i]=rows[cursor[i]].surface;
        }
    }
    /* A margin or an elastic track can be blank while neighbors still draw. */
    for(int from=y;;){
        int next=INT_MAX;
        for(int i=0;i<count;++i)if(event[i]<next)next=event[i];
        if(next==INT_MAX)break;
        if(next>from){
            memcpy(slots[height],active,sizeof(active));
            offsets[++height]=next;
            from=next;
        }
        for(int i=0;i<count;++i){
            if(event[i]!=next)continue;
            if(active[i]){
                int bottom=rows[active[i]-1].after;
                int top=cursor[i]<limit[i]?rows[cursor[i]].before:0;
                active[i]=0;
                event[i]+=vertical_space(top,bottom);
                if(cursor[i]==tail[i])event[i]+=extra[i];
            }
            if(event[i]!=next)continue;
            if(cursor[i]<limit[i]){
                int row=cursor[i]++;
                rows[row].y=(unsigned short)height;
                event[i]+=rows[row].line_height;
                active[i]=(unsigned short)(row+1);
            }else if(fixed_end[i]>next)event[i]=fixed_end[i];
            else{
                if(fixed_end[i])paint_fixed_end(fixed_surface[i]);
                event[i]=INT_MAX;
            }
        }
    }
    if(job.card_lanes)for(int i=0;i<count;++i){
        unsigned s=surfaces[i];
        if(!s)continue;
        card_end[active_bank][s-1]=(unsigned short)height;
        grow_surface(s,INT_MAX,offsets[height]);
    }
}

/* Only nested axes need a separate scheduling pass. Each of the three
 * nonoverlapping horizontal streams is already ordered in Y; merge their
 * start/end boundaries without sorting or copying source rows. */
static int nested_y[ROW_LIMIT];
static int assign_run_y(int first,int end,int y,unsigned *tail)
{
    for(int i=first;i<end;++i){
        const struct Row *r=rows+i;
        y+=vertical_space(r->before,*tail);
        nested_y[i]=y;
        y+=r->line_height;
        *tail=r->after;
    }
    return y;
}

static int assign_row_y(int first,int end,int y)
{
    unsigned tail=0;
    int bottom=assign_run_y(first,end,y,&tail);
    return bottom+vertical_space(0,tail);
}

static void publish_assigned_rows(int cursor[3],const int limit[3],int start,int bottom,
                                  int nested_slot,int inner_split,int inner_end)
{
    unsigned short active[3]={0,0,0};
    for(int y=start;y<bottom;){
        int next=bottom;
        for(int i=0;i<3;++i){
            if(active[i] && nested_y[active[i]-1]+rows[active[i]-1].line_height==y)active[i]=0;
            if(i==nested_slot && cursor[i]==inner_split)cursor[i]=inner_end;
            if(cursor[i]<limit[i] && nested_y[cursor[i]]==y){
                int row=cursor[i]++;
                rows[row].y=(unsigned short)height;
                active[i]=(unsigned short)(row+1);
            }
            if(active[i]){
                int finish=nested_y[active[i]-1]+rows[active[i]-1].line_height;
                if(finish<next)next=finish;
            }
            if(i==nested_slot && cursor[i]==inner_split)cursor[i]=inner_end;
            if(cursor[i]<limit[i] && nested_y[cursor[i]]<next)next=nested_y[cursor[i]];
        }
        memcpy(slots[height],active,sizeof(active));
        offsets[++height]=next;
        y=next;
    }
}

static void merge_nested_lanes(int first,int split,int end)
{
    const int inner_first=job.inner_first,inner_split=job.inner_split,inner_end=job.inner_end;
    const int nested_slot=inner_first<split?0:1;
    const int start=offsets[height];
    int lane_first=nested_slot?split:first,lane_end=nested_slot?end:split;
    unsigned tail=0,inner=axis_edge(job.inner_axis);
    int child_y=assign_run_y(lane_first,inner_first,start,&tail);
    child_y+=vertical_space(inner,tail);
    int a=assign_row_y(inner_first,inner_split,child_y);
    int b=assign_row_y(inner_split,inner_end,child_y);
    int inner_bottom=a>b?a:b;
    finish_axis(job.inner_axis,child_y,inner_bottom);
    tail=inner;
    int nested_bottom=assign_run_y(inner_end,lane_end,inner_bottom+edge(inner)->inside_bottom,&tail);
    nested_bottom+=vertical_space(0,tail);
    int other_bottom=nested_slot?assign_row_y(first,split,start):assign_row_y(split,end,start);
    int bottom=nested_bottom>other_bottom?nested_bottom:other_bottom;
    /* Keep the hit-test slots in screen X order. The primary stream
     * includes the rows before/after the nested pair in the same lane. */
    int cursor[3]={first,nested_slot?split:inner_split,nested_slot?inner_split:split};
    int limit[3]={split,nested_slot?end:inner_end,nested_slot?inner_end:end};
    publish_assigned_rows(cursor,limit,start,bottom,nested_slot,inner_split,inner_end);
}

static void publish_gap(int pixels)
{
    if(!pixels)return;
    slots[height][0]=slots[height][1]=slots[height][2]=0;
    offsets[height+1]=offsets[height]+pixels;
    ++height;
}

static void paint_grid_range(unsigned surface,int first,int end)
{
    if(surface && first<end){
        card_top[active_bank][surface-1]=(unsigned short)(first+1);
        if(card_end[active_bank][surface-1]<end)card_end[active_bank][surface-1]=(unsigned short)end;
        grow_surface(surface,offsets[first],offsets[end]);
    }
}

static void paint_grid_surface(unsigned surface,int first)
{
    paint_grid_range(surface,first,height);
}

static void publish_paint_grid(const TbFlowBand *grid)
{
    int repeat=grid->x==TB_PAINT_GRID_REPEAT_ROWS;
    unsigned before=repeat && grid->pad_left?FLOW_PIXEL_MARGIN|grid->pad_left:0;
    publish_gap(vertical_space(before,job.pending_bottom));
    job.pending_bottom=0;
    int first=height,top=0;
    if(repeat){
        /* Visit distinct edges once. Overlapping rectangles share slices. */
        unsigned short starts[TB_PAINT_GRID_CELLS];
        int bottom=grid->line_height;
        for(;;){
            int next=bottom;
            for(unsigned i=0;i<grid->center;++i){
                const TbFlowBand *item=grid+i+1;
                int start=item->gap,end=start+item->line_height;
                if(start==top)starts[i]=(unsigned short)height;
                if(end==top)paint_grid_range(item->surface,starts[i],height);
                if(start>top && start<next)next=start;
                if(end>top && end<next)next=end;
            }
            if(top==bottom)break;
            publish_gap(next-top);
            top=next;
        }
        paint_grid_surface(grid->surface,first);
        if(grid->pad_right)job.pending_bottom=FLOW_PIXEL_MARGIN|grid->pad_right;
        job.group+=grid->center+1;
        return;
    }
    for(unsigned i=1;i<=grid->center;++i){
        const TbFlowBand *item=grid+i;
        publish_gap(item->gap-top);
        int start=height;
        publish_gap(item->line_height);
        paint_grid_surface(item->surface,start);
        top=item->gap+item->line_height;
    }
    publish_gap(grid->line_height-top);
    paint_grid_surface(grid->surface,first);
    job.group+=grid->center+1;
}

struct GridTextItem {int first,end,extent;const TbFlowBand *band;};

static void publish_spanning_grid(const TbFlowBand *grid,const struct GridTextItem *items)
{
    struct {int cursor,top,bottom,paint;} position[TB_PAINT_GRID_CELLS];
    int track[TB_PAINT_GRID_ROWS]={0},extent[TB_PAINT_GRID_CELLS],start[TB_PAINT_GRID_ROWS];
    unsigned n=grid->center,tracks=grid->w;
    int paint_only=grid->x==TB_PAINT_GRID_REPEAT;
    unsigned peer=grid->align==TB_GRID_PEER_FIRST?0:grid->align?n-1:n;
    for(unsigned i=0;i<n;++i){
        if(i==peer)continue;
        const TbFlowBand *b=items[i].band;
        if(paint_only && !b->gap)continue;
        unsigned row=(b->gap-1u)/3u,span=1+(b->center>>2);
        extent[i]=b->pad_left+lane_extent(items[i].first,items[i].end)+b->pad_right;
        if(span==1 && extent[i]>track[row])track[row]=extent[i];
        if(tracks<row+span)tracks=row+span;
    }
    /* Equal-span items use the same track bases. Merge their largest per-track
     * additions, then allow a longer span to grow those resolved bases. */
    for(unsigned span=2;span<=tracks;++span){
        int growth[TB_PAINT_GRID_ROWS]={0};
        for(unsigned i=0;i<n;++i){
            if(i==peer)continue;
            const TbFlowBand *b=items[i].band;
            if(1u+(b->center>>2)!=span)continue;
            unsigned row=(b->gap-1u)/3u;
            int deficit=extent[i]-(int)(span-1u)*grid->gap;
            for(unsigned k=0;k<span;++k)deficit-=track[row+k];
            if(deficit<=0)continue;
            if(grid->x==TB_PAINT_GRID_MEDIA && grid->pad_left && !row && span==2){
                if(growth[0]<deficit)growth[0]=deficit;
                continue;
            }
            int previous=0;
            for(unsigned k=0;k<span;++k){
                int step=deficit*(int)(k+1)/(int)span;
                if(growth[row+k]<step-previous)growth[row+k]=step-previous;
                previous=step;
            }
        }
        for(unsigned k=0;k<tracks;++k)track[k]+=growth[k];
    }
    int first=height,y=offsets[height],bottom=y;
    for(unsigned k=0;k<tracks;++k){
        start[k]=bottom;
        bottom+=track[k];
        if(k+1<tracks)bottom+=grid->gap;
    }
    for(unsigned i=0;i<n;++i){
        const TbFlowBand *b=items[i].band;
        if(paint_only && !b->gap)continue;
        unsigned row=(b->gap-1u)/3u,last=row+(b->center>>2);
        position[i].cursor=items[i].first;
        position[i].top=start[row];
        position[i].bottom=paint_only?start[row]+extent[i]:start[last]+track[last];
        position[i].paint=-1;
        if(i==peer){
            /* Let the sibling extend the outer row without stretching the
             * nested Grid's own tracks. */
            position[i].bottom=assign_row_y(items[i].first,items[i].end,y+b->pad_left)+b->pad_right;
            if(position[i].bottom>bottom)bottom=position[i].bottom;
        }else assign_row_y(items[i].first,items[i].end,start[row]+b->pad_left);
    }
    /* Disjoint rectangles can share one of the original three visual slots.
     * Split a slice at text or paint boundaries, never duplicate source rows. */
    unsigned short active[3]={0};
    for(;;){
        int next=bottom;
        for(unsigned col=0;col<3;++col){
            if(!active[col])continue;
            int finish=nested_y[active[col]-1]+rows[active[col]-1].line_height;
            if(finish==y)active[col]=0;
            else if(finish<next)next=finish;
        }
        for(unsigned i=0;i<n;++i){
            const TbFlowBand *b=items[i].band;
            if(paint_only && !b->gap)continue;
            if(b->inner && position[i].bottom>position[i].top){
                if(y==position[i].top)position[i].paint=height;
                if(y==position[i].bottom)paint_grid_range(b->inner,position[i].paint,height);
                if(position[i].top>y && position[i].top<next)next=position[i].top;
                if(position[i].bottom>y && position[i].bottom<next)next=position[i].bottom;
            }
            int cursor=position[i].cursor;
            if(cursor<items[i].end && nested_y[cursor]==y){
                rows[cursor].y=(unsigned short)height;
                unsigned column=(b->gap-1u)%3u;
                if(grid->align==TB_GRID_PEER_FIRST)column=i==peer?0:column+1;
                active[column]=(unsigned short)(cursor+1);
                int finish=y+rows[cursor].line_height;
                if(finish<next)next=finish;
                position[i].cursor=++cursor;
            }
            if(cursor<items[i].end && nested_y[cursor]<next)next=nested_y[cursor];
        }
        if(y==bottom)break;
        memcpy(slots[height],active,sizeof(active));
        offsets[++height]=next;
        y=next;
    }
    paint_grid_surface(grid->surface,first);
    if(paint_only){
        for(unsigned i=0;i<n;++i){
            const TbFlowBand *band=items[i].band;
            if(!band->gap && band->w)paint_grid_surface(band->inner,first);
        }
    }
}

static void publish_natural_grid(const TbFlowBand *grid,const struct GridTextItem *items)
{
    const struct GridTextItem *cell[3*TB_PAINT_GRID_ROWS]={0};
    unsigned last=grid->w?3u*(grid->w-1u):0;
    if(grid->align){publish_spanning_grid(grid,items);return;}
    for(unsigned i=0;i<grid->center;++i){
        if(items[i].band->center>=4){publish_spanning_grid(grid,items);return;}
        unsigned slot=items[i].band->gap-1;
        cell[slot]=items+i;
        if(slot>last)last=slot;
    }
    int first=height;
    for(unsigned i=0;i<=last;i+=3){
        if(i)publish_gap(grid->gap);
        int row_slot=height,top=offsets[height],bottom=top;
        int cursor[3]={0},limit[3]={0};
        for(unsigned k=0;k<3;++k){
            const struct GridTextItem *item=cell[i+k];
            if(!item)continue;
            int y=top+item->band->pad_left;
            int end=assign_row_y(item->first,item->end,y)+item->band->pad_right;
            if(end>bottom)bottom=end;
            cursor[k]=item->first;limit[k]=item->end;
        }
        publish_assigned_rows(cursor,limit,top,bottom,-1,0,0);
        for(unsigned k=0;k<3;++k)if(cell[i+k])paint_grid_surface(cell[i+k]->band->inner,row_slot);
    }
    paint_grid_surface(grid->surface,first);
}

static void publish_single_grid(const TbFlowBand *grid,const struct GridTextItem *items)
{
    const struct GridTextItem *track[TB_PAINT_GRID_CELLS]={0};
    for(unsigned i=0;i<grid->center;++i)track[items[i].band->gap-1]=items+i;
    int first=height,gap=0;
    for(unsigned row=0;row<grid->w;++row){
        const struct GridTextItem *item=track[row];
        if(item){
            const TbFlowBand *band=item->band;
            /* The source edges were checked at projection. Consume only
             * these two edges here, as margins of this visual Grid row. */
            rows[item->first].before=0;
            for(int j=item->end;j>item->first;){
                struct Row *last=rows+--j;
                if(last->after){last->after=0;break;}
            }
            publish_gap(gap+(band->axes&255u));
            int start=height;
            publish_gap(band->pad_left);
            merge_lanes(item->first,0,0,item->end,0);
            publish_gap(band->pad_right);
            paint_grid_surface(band->inner,start);
            gap=band->axes>>8;
        }
        if(row+1<grid->w)gap+=grid->gap;
    }
    publish_gap(gap);
    paint_grid_surface(grid->surface,first);
}

static int publish_text_grid(const TbFlowBand *grid)
{
    struct GridTextItem item[TB_PAINT_GRID_CELLS];
    unsigned n=grid->center,at=job.group+1;
    int end=job.at,overflow=0,natural=!grid->line_height;
    /* EDIT exposure and link offsets stay in source order. The visual bank
     * receives only small ranges into those same measured rows. */
    for(unsigned i=0;i<n;++i,++at){
        const TbFlowBand *band=job.groups+at;
        end=at+1<job.bands?band[1].at:units;
        int first=job.used;
        if(band->at<end){
            if(!add_chunk(band,band->at,end,NULL) || first==job.used)return 0;
            if(job.used>first+1 && rows[job.used-1].at==units && rows[job.used-1].end==units)--job.used;
        }
        int extent=natural?0:lane_extent(first,job.used);
        item[i]=(struct GridTextItem){first,job.used,extent,band};
        if(extent>band->center)overflow=1;
    }
    int single=natural && grid->x==TB_PAINT_GRID_SINGLE;
    int paint_only=natural && grid->x==TB_PAINT_GRID_REPEAT;
    int tail_gap=natural && grid->x==TB_PAINT_GRID_MEDIA?grid->pad_right:0;
    if(height+(natural?2:1)*(job.used-count)+(single?3:2)*(int)n+2+!!tail_gap>VISUAL_LIMIT)return 0;
    unsigned top=paint_only && grid->pad_left?FLOW_PIXEL_MARGIN|grid->pad_left:0;
    publish_gap(vertical_space(top,job.pending_bottom));
    job.pending_bottom=0;
    if(paint_only){
        publish_spanning_grid(grid,item);
        if(grid->pad_right)job.pending_bottom=FLOW_PIXEL_MARGIN|grid->pad_right;
    }else if(single)publish_single_grid(grid,item);
    else if(natural){
        publish_natural_grid(grid,item);
        publish_gap(tail_gap);
    }else {
    int first=height,top=0;
    unsigned used=0;
    for(unsigned i=0;i<n;++i){
        unsigned k=i;
        if(!overflow){
            k=n;
            for(unsigned j=0;j<n;++j)if(!(used&(1u<<j)) && (k==n || item[j].band->gap<item[k].band->gap))k=j;
            used|=1u<<k;
            publish_gap(item[k].band->gap-top);
        }
        int start=height;
        if(item[k].first<item[k].end)merge_lanes(item[k].first,0,0,item[k].end,0);
        if(!overflow){
            const TbFlowBand *band=item[k].band;
            publish_gap(band->center-item[k].extent);
            paint_grid_surface(band->inner,start);
            top=band->gap+band->center;
        }
    }
    if(!overflow)publish_gap(grid->line_height-top);
    paint_grid_surface(grid->surface,first);
    }
    extend_surfaces(count,job.used);
    count=job.used;
    job.group=at;
    job.at=end;
    return 1;
}

/* All cell fragments have the same height per hard row. Reuse two bounds
 * in the existing visual slot rather than widen both slot banks. */
static int publish_cells(int first,int limit)
{
    int end=first+1,depth=1;
    while(end<limit && rows[end].positioned==CELL_FRAGMENT)++end;
    struct Row *a=rows+first;
    publish_gap(vertical_space(a->before,job.pending_bottom));
    job.pending_bottom=rows[end-1].after;
    for(int i=first;i<end;++i){
        int d=rows[i].y+1;
        if(d>depth)depth=d;
        rows[i].y+=(unsigned short)height;
    }
    for(int d=0;d<depth;++d){
        slots[height][0]=(unsigned short)(first+1);
        slots[height][1]=CELL_SLOT;
        slots[height][2]=(unsigned short)end;
        offsets[height+1]=offsets[height]+a->line_height;
        ++height;
    }
    return end;
}

static void publish_viewport_tail(const TbFlowBand *band,int first,int *end)
{
    if(job.group!=job.bands || first>=*end || rows[first].at!=band->at)return;
    /* EDIT exposes an empty terminal caret row for the structural CRLF.
     * It is not an extra layout item or a reason to scroll a filled page. */
    int measured=*end;
    if(measured>first+1 && rows[measured-1].at==units && rows[measured-1].end==units)--measured;
    int extent=lane_extent(first,measured)+vertical_space(rows[first].before,job.pending_bottom)-
        vertical_space(rows[first].before,0);
    int slack=job.format.bottom-job.format.top-offsets[height]-extent;
    if(slack<0)return;
    *end=job.used=measured;
    if(!slack)return;
    publish_gap(slack);
    unsigned surface=(band->inner>>TB_FLOW_CARD_SHIFT)&TB_FLOW_CARD_SURFACE_MASK;
    if(surface && surface<=flow_surface_count){
        card_end[active_bank][surface-1]=(unsigned short)height;
        grow_surface(surface,INT_MAX,offsets[height]);
    }
}

static void publish_prefix(unsigned g)
{
    int first=count,split=job.split,end=job.used;
    if(job.fixed_item[0] && end>first+1 && rows[end-1].at==units && rows[end-1].end==units)
        end=--job.used;
    publish_gap(job.row_gap);
    job.row_gap=0;
    if(job.axis){
        publish_gap(vertical_space(axis_edge(job.axis),job.pending_bottom));
        job.pending_bottom=0;
        int top=offsets[height];
        axis_bounds[job.axis-1].top=top;
        /* A later prefix may close a wrapped/multi-row axis. Paint its
         * leading edge as soon as the first complete group is visible. */
        if(job.axis!=job.axis_end)grow_axis_top(job.axis-1,top,top);
    }
    if(split>first && split<end){
        publish_gap(vertical_space(0,job.pending_bottom));
        job.pending_bottom=0;
        if(job.inner_first>=first && job.inner_first<job.inner_split && job.inner_split<job.inner_end &&
           (job.inner_end<=split || (job.inner_first>=split && job.inner_end<=end)))
            merge_nested_lanes(first,split,end);
        else merge_lanes(first,split,job.third,end,job.reverse);
    }else{
        int fixed=job.fixed_item[0] && first<end?job.fixed_item[0]-lane_extent(first,end):0;
        if(job.groups[g].inner&TB_FLOW_VIEWPORT_TAIL)publish_viewport_tail(job.groups+g,first,&end);
        if(job.groups[g].lane==TB_FLOW_LABEL_LAST && fold_labels(g,first))first+=3;
        if(job.groups[g].lane==TB_FLOW_MENU_END || job.groups[g].lane==TB_FLOW_MENU_RIGHT)first+=fold_menu(g,first);
        for(int i=first;i<end;++i){
            if(rows[i].positioned==CELL_FIRST){i=publish_cells(i,end)-1;continue;}
            publish_gap(vertical_space(rows[i].before,job.pending_bottom));
            job.pending_bottom=rows[i].after;
            rows[i].y=(unsigned short)height;
            slots[height][0]=(unsigned short)(i+1);
            slots[height][1]=slots[height][2]=0;
            offsets[height+1]=offsets[height]+rows[i].line_height;
            ++height;
        }
        if(fixed>0){publish_gap(fixed);paint_fixed_end(rows[first].surface);}
    }
    if(job.axis_end){
        unsigned axis=axis_edge(job.axis_end);
        publish_gap(vertical_space(0,job.pending_bottom));
        finish_axis(job.axis_end,axis_bounds[job.axis_end-1].top,offsets[height]);
        publish_gap(edge(axis)->inside_bottom);
        job.pending_bottom=axis;
    }
    extend_surfaces(count,end);
    count=end;
    job.split=job.third=job.reverse=0;
    if(job.fixed_item[0])memset(job.fixed_item,0,sizeof(job.fixed_item));
    if(job.card_lanes){
        memset(job.card_tail,0,sizeof(job.card_tail));
        memset(job.card_surface,0,sizeof(job.card_surface));
        job.card_lanes=0;
    }
    job.axis=job.axis_end=job.inner_axis=0;
    job.inner_first=job.inner_split=job.inner_end=-1;
}

/* Measure once in source order, then publish the bounded list of line
 * ranges in visual order. The text and link offsets never move. */
static int publish_packed_axis(void)
{
    struct PackedLine {unsigned short first,split,third,h[3];} lines[TB_FLEX_ITEMS];
    unsigned first=job.group,g=first,n=0,lane=0,gap=0;
    int first_at=job.at,end;
    const TbFlowBand *head=job.groups+first;
    unsigned axis=head->axes&TB_FLOW_AXIS_MASK,last_axis;
    unsigned mode=head->center>>TB_FLOW_PACK_SHIFT;
    int reversed=!mode || (head->center&TB_FLOW_PACK_REVERSE);
    for(;;++g){
        if(g>=job.bands || g-first==TB_FLEX_ITEMS)return 0;
        const TbFlowBand *band=job.groups+g;
        end=g+1<job.bands?job.groups[g+1].at:units;
        if(!(band->inner&TB_FLOW_FIXED_ITEM) || (unsigned)(end-first_at)>TB_FLEX_PACK_UNITS ||
           (job.figure<job.float_count && job.floats[job.figure].begin<end))return 0;
        if(g==first || band->lane==TB_FLOW_WRAP_START){
            lines[n++]=(struct PackedLine){(unsigned short)job.used,0,0,{0,0,0}};
            lane=0;
            if(g!=first)gap=band->gap;
        }else if(band->lane==TB_FLOW_RIGHT && lane==0){lines[n-1].split=(unsigned short)job.used;++lane;}
        else if(band->lane==TB_FLOW_THIRD && lane==1){lines[n-1].third=(unsigned short)job.used;++lane;}
        else return 0;
        lines[n-1].h[lane]=(unsigned short)(band->inner&TB_FLOW_FIXED_MASK);
        int used=job.used;
        if(!add_chunk(band,band->at,end,NULL) || used==job.used)return 0;
        if(band->inner&TB_FLOW_PACK_LAST){last_axis=band->axes>>TB_FLOW_AXIS_END_SHIFT;break;}
    }
    if(job.used>count+1 && rows[job.used-1].at==units && rows[job.used-1].end==units)--job.used;
    publish_gap(vertical_space(axis_edge(axis),job.pending_bottom));
    job.pending_bottom=0;
    int start=height,top=offsets[height],slack=0;
    if(mode){
        int occupied=(int)(n-1)*gap;
        for(unsigned i=0;i<n;++i){
            const struct PackedLine *line=lines+i;
            int end=i+1<n?line[1].first:job.used;
            int begin[4]={line->first,line->split,line->third,end};
            int cross=0;
            for(unsigned k=0;k<3 && line->h[k];++k){
                int natural=lane_extent(begin[k],begin[k+1]?begin[k+1]:end);
                if(natural<(int)line->h[k])natural=line->h[k];
                if(natural>cross)cross=natural;
            }
            occupied+=cross;
        }
        if(occupied<head->gap)slack=head->gap-occupied;
    }
    /* A running numerator preserves odd pixels without a separate gap table. */
    int used_slack=0;
    TbFlowPack pack=tb_flow_pack(mode,(int)n,slack,reversed);
    for(unsigned j=0;j<n;++j){
        unsigned i=reversed?n-1-j:j;
        const struct PackedLine *line=lines+i;
        int next=pack.share?pack.share/pack.divisor:0;
        publish_gap((j?(int)gap:0)+next-used_slack);
        used_slack=next;pack.share+=pack.step;
        memcpy(job.fixed_item,line->h,sizeof(job.fixed_item));
        merge_lanes(line->first,line->split,line->third,i+1<n?line[1].first:job.used,reversed?REVERSE_CROSS:0);
    }
    memset(job.fixed_item,0,sizeof(job.fixed_item));
    if(mode){
        publish_gap(slack-used_slack);
        unsigned surface=head->center&TB_FLOW_CARD_SURFACE_MASK;
        if(surface && surface<=flow_surface_count){
            card_top[active_bank][surface-1]=(unsigned short)(start+1);
            paint_fixed_end(surface);
            grow_surface(surface,top,offsets[height]);
        }
    }
    if(last_axis){
        finish_axis(last_axis,top,offsets[height]);
        publish_gap(edge(axis_edge(last_axis))->inside_bottom);
        job.pending_bottom=axis_edge(last_axis);
    }
    extend_surfaces(count,job.used);
    count=job.used;
    job.at=end;job.group=g+1;
    return 1;
}

/* Cut only at hard breaks. A long paragraph or a set of Flex lanes can
 * exceed the target chunk length once so its wrapping and geometry agree. */
#define CHUNK_UNITS 768
static int hard_break_chunk(int a,int end)
{
    int cut=a+CHUNK_UNITS;
    if(end<=cut)return end;
    while(cut>a && (wide_mode?job.wide[cut-1]:job.ansi[cut-1])!='\n')--cut;
    if(cut>a)return cut;
    cut=a+CHUNK_UNITS;
    while(cut<end && (wide_mode?job.wide[cut-1]:job.ansi[cut-1])!='\n')++cut;
    return cut;
}

static int chunk_end(int a,int end)
{
    return job.groups[job.group].lane?end:hard_break_chunk(a,end);
}

static int next_band_end(void)
{ return job.group+1<job.bands?job.groups[job.group+1].at:units; }
static void float_advance(int at)
{
    job.at=at;
    if(at==next_band_end())++job.group;
}

/* Hold only this figure and the intersecting prose. Once a full line can
 * start at or below the float's bottom, resume at its native text offset;
 * the normal loop wraps the remainder with its unmodified band width. */
static int publish_float(const TbFlowFloat *f)
{
    unsigned last_group=job.group;
    while(job.at<f->after){
        int next=next_band_end();if(next>f->after)next=f->after;
        last_group=job.group;
        TbFlowBand band=job.groups[last_group];
        if(f->width)band.w=f->width;
        int x=band.x+f->shift;
        if(x<0 || x+(int)band.w>job.client_width || band.lane || band.inner || next<=job.at)return 0;
        band.x=(unsigned short)x;
        if(!add_chunk(&band,job.at,next,NULL))return 0;
        float_advance(next);
    }
    int split=job.used,pixels=0,bottom=0;
    for(int i=count;i<split;++i){const struct Row *r=rows+i;
        pixels+=vertical_space(r->before,bottom)+r->line_height;
        bottom=r->after;
    }
    FloatPrefix wrap={0,0,pixels+vertical_space(0,bottom),0};
    while(job.at<f->limit && wrap.y<wrap.limit){
        TbFlowBand band=job.groups[job.group];
        int left=band.x,right=left+band.w;
        if(f->right){if(right>f->edge)right=f->edge;}
        else if(left<f->edge)left=f->edge;
        if(band.lane || band.inner || right-left<96)break;
        int end=next_band_end();if(end>f->limit)end=f->limit;
        if(job.image<job.image_count && flow_images[job.image].at<(unsigned)end)
            end=(int)flow_images[job.image].at;
        if(end<=job.at || (end<units && unit_at(end-1)!='\n'))break;
        int next=chunk_end(job.at,end);
        /* Bounded ordinary-text probe; huge paragraphs or special bands
         * can still begin at their original width below the figure. */
        if(next-f->after>4096)break;
        band.x=(unsigned short)left;band.w=(unsigned short)(right-left);
        wrap.resume=next;
        if(!add_chunk(&band,job.at,next,&wrap))return 0;
        last_group=job.group;
        float_advance(wrap.resume);
        if(wrap.resume<next)break;
    }
    if(job.used>split){job.split=split;job.reverse=f->right?TB_GRID_REVERSE:0;}
#ifdef TB_AUTO_DEBUG
    TB_DEBUG_LOG("float-figure","side=%u edge=%u rows=%d prose=%d resume=%d",f->right,f->edge,split-count,job.used-split,job.at);
#endif
    publish_prefix(last_group);
    return 1;
}

/* A mixed table row has two nonoverlapping source spans. Its visual
 * height is the maximum lane height, not the sum of both cells. */
static int publish_cell_pair(const TbFlowFloat *f)
{
    unsigned g=job.group;
    TbFlowBand band=job.groups[g];
    if(band.lane || band.inner || f->limit>next_band_end() || f->edge!=band.x+f->width ||
       f->shift<=0 || f->edge+f->shift>band.x+band.w)return 0;
    /* The HTML separator is exactly " \t " in source and three spaces
     * in the display copy. Keep its indices but do not add a blank row. */
    if(f->after-f->begin<=3 || unit_at(f->after-1)!=' ' ||
       unit_at(f->after-2)!=' ' || unit_at(f->after-3)!=' ')return 0;
    band.w=f->width;
    if(!add_chunk(&band,f->begin,f->after-3,NULL))return 0;
    int split=job.used,n;
    if(!flow_font(band.font_size))return 0;
    int lead=measure_glyph(f->after-1,f->after,&n);
    if(lead<0 || lead>=f->shift)return 0;
    band.x=(unsigned short)(f->edge+lead);band.w=(unsigned short)(f->shift-lead);
    int start=f->after;
    if(start+2<f->limit && unit_at(start)=='\r' && unit_at(start+1)=='\n')start+=2;
    if(!add_chunk(&band,start,f->limit,NULL))return 0;
    float_advance(f->limit);
    if(split>count && split<job.used)job.split=split;
#ifdef TB_AUTO_DEBUG
    TB_DEBUG_LOG("picture-cell-row","left=%u right=%u rows=%d/%d",f->width,(unsigned)f->shift,split-count,job.used-split);
#endif
    publish_prefix(g);
    return 1;
}

/* Eligible runs already have source adjacency proven by the parser and
 * projected by the publisher. Keep the CRLF units for Edit/selection,
 * but commit one visual row with per-part coordinates. Band boundaries
 * and sparse block margins take precedence over packing. */
static int joined_pictures(unsigned i,int end)
{
    return i+1<job.image_count && flow_images[i+1].at==flow_images[i].at+2 &&
           (flow_images[i+1].flags&TB_PICTURE_JOIN) && flow_images[i+1].at+2<=(unsigned)end;
}
static int add_picture_row(const TbFlowBand *band,int end)
{
    unsigned start=job.image,last=start,width=flow_images[start].thumb->w,high=flow_images[start].thumb->h;
    unsigned lefts[TB_ART_IMAGE_VIEWS],m=job.next_margin_top;
    int space=-1;
    lefts[0]=0;
    if(!flow_font(band->font_size))return -1;
    /* Margins at an internal source boundary cannot be replaced by inline space. */
    while(m<job.margin_count && job.margins[m].at<=flow_images[start].at)++m;
    while(joined_pictures(last,end)){
        const TbFlowImage *p=flow_images+last+1;
        if(m<job.margin_count && job.margins[m].at<=p->at)break;
        unsigned gap=0;
        if(p->flags&TB_PICTURE_SPACE){
            if(space<0){SIZE size;if(!GetTextExtentPoint32A(job.dc," ",1,&size) || size.cx<0)return -1;space=size.cx;}
            gap=(unsigned)space;
        }
        if(width+gap+p->thumb->w>band->w)break;
        ++last;lefts[last-start]=width+gap;width+=gap+p->thumb->w;
        if(p->thumb->h>high)high=p->thumb->h;
    }
    if(!append_row(band,job.at,job.at,0,flow_row_height(band),0))return -1;
    if(last>start){
        struct Row *r=rows+job.used-1;
        unsigned x=band->x;
        if(band->align==TB_ALIGN_CENTER)x+=(band->w-width)/2;
        else if(band->align==TB_ALIGN_RIGHT)x+=band->w-width;
        for(unsigned i=start;i<=last;++i)picture[i]=(struct Picture){(unsigned short)(x+lefts[i-start]),0};
        picture[start].parts=(unsigned short)(last-start+1);
        r->x=(unsigned short)x;r->w=(unsigned short)width;r->line_height=(unsigned short)high;
        job.image=last+1;
    }
    return (int)flow_images[last].at+2;
}

static int lane_band_padded(unsigned group,int limit)
{
    unsigned inset=first_inset(job.groups[group].at);
    return inset<flow_inset_count && flow_insets[inset].begin<limit;
}

static struct LaneCursor lane_cursor(unsigned group,int at)
{
    return (struct LaneCursor){group,job.next_margin_top,job.next_margin_bottom,job.image,at};
}

/* Measure hard-line prefixes of two top-aligned lanes. The scrollbar
 * exposes only their common measured height until the full group is ready. */
static int preview_lane(unsigned first,unsigned end,int target,int *pixels,struct LaneCursor *resume)
{
    int bottom=0;
    *pixels=0;
    for(unsigned g=first;g<end;++g){
        int at=job.groups[g].at,limit=g+1<job.bands?job.groups[g+1].at:units;
        int padded=lane_band_padded(g,limit);
        while(at<limit){
            int next=hard_break_chunk(at,limit),row=job.used;
            if(!add_chunk_with_inset(job.groups+g,at,next,padded,NULL))return 0;
            for(;row<job.used;++row){
                *pixels+=vertical_space(rows[row].before,bottom)+rows[row].line_height;
                bottom=rows[row].after;
            }
            at=next;
            if(*pixels>=target && at<limit){
                *resume=lane_cursor(g,at);
                return 1;
            }
        }
        if(*pixels>=target && g+1<end){
            *resume=lane_cursor(g+1,limit);
            return 1;
        }
    }
    *resume=lane_cursor(end,end<job.bands?job.groups[end].at:units);
    return 1;
}

static void reverse_row_range(int first,int end)
{
    while(first<--end){
        struct Row temp=rows[first];
        rows[first++]=rows[end];
        rows[end]=temp;
    }
}

static void rotate_row_ranges(int first,int middle,int end)
{
    if(first==middle || middle==end)return;
    reverse_row_range(first,middle);
    reverse_row_range(middle,end);
    reverse_row_range(first,end);
}

static void rewind_lane_preview(void)
{
    height=job.preview.height;
    count=job.used=job.preview.count;
    job.at=job.preview.start;
    job.pending_bottom=job.preview.bottom;
    job.next_margin_top=job.preview.top_margin;
    job.next_margin_bottom=job.preview.bottom_margin;
    job.image=job.preview.image;
    job.preview.right_start=0;
}

static int preview_lanes(unsigned first,int target)
{
    const TbFlowBand *bands=job.groups;
    if(bands[first].lane!=TB_FLOW_LEFT || (bands[first].center&~TB_GRID_REVERSE) || job.axis || job.used!=count)return 0;
    unsigned second=first+1;
    while(second<job.bands && bands[second].lane==TB_FLOW_LEFT_MORE)++second;
    if(second==job.bands || bands[second].lane!=TB_FLOW_RIGHT)return 0;
    unsigned end=second+1;
    while(end<job.bands && bands[end].lane==TB_FLOW_RIGHT_MORE)++end;
    if(end<job.bands && bands[end].lane==TB_FLOW_THIRD)return 0;
    int split=bands[second].at,limit=end<job.bands?bands[end].at:units;
    if(limit-bands[first].at<4096 || job.at!=bands[first].at)return 0;
    for(unsigned g=first;g<end;++g)if(bands[g].inner || bands[g].axes)return 0;
    if(job.figure<job.float_count && job.floats[job.figure].begin<limit)return 0;
    unsigned tab=first_tab(job.at);
    if(tab<flow_tab_count && flow_tabs[tab].at<limit)return 0;

    job.preview.start=job.at;
    job.preview.count=count;
    job.preview.height=height;
    job.preview.bottom=job.pending_bottom;
    job.preview.top_margin=job.next_margin_top;
    job.preview.bottom_margin=job.next_margin_bottom;
    job.preview.image=job.image;
    int top=offsets[height]+vertical_space(0,job.pending_bottom);
    int remaining=target-top+64;
    if(remaining<64)remaining=64;
    int left,right;
    if(!preview_lane(first,second,remaining,&left,&job.preview.lane[0]))goto retry;
    int left_done=job.preview.lane[0].group==second;
    int middle=job.used;
    if(middle==count)goto retry;
    while(job.next_margin_top<job.margin_count && job.margins[job.next_margin_top].at<split)++job.next_margin_top;
    while(job.next_margin_bottom<job.margin_count && job.margins[job.next_margin_bottom].at<split)++job.next_margin_bottom;
    while(job.image<job.image_count && flow_images[job.image].at<(unsigned)split)++job.image;
    job.preview.second_image=job.image;
    if(!preview_lane(second,end,remaining,&right,&job.preview.lane[1]) || job.used==middle)goto retry;
    int right_done=job.preview.lane[1].group==end;
    if(left_done && right_done)goto retry;
    int safe=top+(left_done?right:right_done?left:left<right?left:right);
    publish_gap(vertical_space(0,job.pending_bottom));
    merge_lanes(count,middle,0,job.used,bands[first].center);
    if(offsets[height]>safe)height=tb_flow_row_at(safe);
    if(offsets[height]<target || height==job.preview.height)goto retry;

    /* Keep measured rows beyond the published boundary for continuation.
     * Move the visible second run in front of the hidden first-lane rows. */
    int left_end=middle,right_end=job.used;
    while(left_end>count && rows[left_end-1].y>=height)--left_end;
    while(right_end>middle && rows[right_end-1].y>=height)--right_end;
    if(left_end==count || right_end==middle)goto retry;
    int shift=middle-left_end;
    if(shift){
        rotate_row_ranges(left_end,middle,right_end);
        unsigned side=(bands[first].center&TB_GRID_REVERSE)?0:1;
        for(int y=job.preview.height;y<height;++y)if(slots[y][side])slots[y][side]-=(unsigned short)shift;
    }
    job.preview.measured_split=middle;
    job.preview.measured_end=job.used;
    job.preview.visible_split=left_end;
    job.preview.left_tail_end=job.used;
    job.preview.second_group=second;
    job.preview.group_end=end;
    int visible_end=left_end+right_end-middle;
    job.preview.left_end=rows[left_end-1].end+1;
    if(job.preview.left_end>split)job.preview.left_end=split;
    job.preview.right_start=split;
    job.preview.right_end=rows[visible_end-1].end+1;
    extend_surfaces(count,visible_end);
    count=visible_end;
#ifdef TB_AUTO_DEBUG
    TB_DEBUG_LOG("flow-lane-preview","left=%d right=%d height=%d",left_end-job.preview.count,right_end-middle,offsets[height]);
#endif
    return 1;
retry:
    rewind_lane_preview();
    return 0;
}

#ifdef TB_AUTO_DEBUG
static uint32_t lane_hash_value(uint32_t hash,unsigned value)
{
    return (hash^value)*16777619u;
}

/* Compare by source coordinates since the compact preview uses other row IDs.
 * Each visual slot records its occupant and the occupant's hit/paint geometry. */
static uint32_t lane_preview_hash(int first,int end)
{
    if(end>height)return 0;
    uint32_t hash=2166136261u;
    for(int y=first;y<end;++y){
        hash=lane_hash_value(hash,(unsigned)offsets[y]);
        for(int i=0;i<3;++i){
            int line=tb_flow_slot(y,i);
            if(line<0){hash=lane_hash_value(hash,0);continue;}
            const struct Row *row=rows+line;
            unsigned fields[]={row->at+1u,row->end,row->x,row->w,row->y,row->leading,row->font_size,
                row->line_height,row->glyph_top,row->positioned,row->image,row->surface};
            for(unsigned k=0;k<sizeof(fields)/sizeof(fields[0]);++k)
                hash=lane_hash_value(hash,fields[k]);
            if(row->y!=y)continue;
            for(int at=row->at;at<row->end;++at){
                hash=lane_hash_value(hash,advances[at]);
                if(row->positioned && (at==row->at || advances[at-1]!=65535))
                    hash=lane_hash_value(hash,glyphs[at]);
            }
        }
    }
    return lane_hash_value(hash,(unsigned)offsets[end]);
}
#endif

static int measure_lane_chunk(struct LaneCursor *cursor)
{
    unsigned group=cursor->group;
    int limit=group+1<job.bands?job.groups[group+1].at:units;
    int start=cursor->at,next=hard_break_chunk(start,limit);
    job.next_margin_top=cursor->top_margin;
    job.next_margin_bottom=cursor->bottom_margin;
    job.image=cursor->image;
    if(!add_chunk_with_inset(job.groups+group,start,next,lane_band_padded(group,limit),NULL))return 0;
    *cursor=lane_cursor(group+(next==limit),next);
    return next-start;
}

static void discard_paint_placeholder(unsigned group,int end)
{
    if(end!=units || group+1>=job.bands || job.used<=count+1 ||
       rows[job.used-1].at!=units || rows[job.used-1].end!=units)return;
    const TbFlowBand *after=job.groups+group+1;
    if(after->lane==TB_FLOW_PAINT_GRID ||
       (after->lane==TB_FLOW_TEXT_GRID && after->x==TB_PAINT_GRID_REPEAT))--job.used;
}

/* Keep the published rows and their visual slots stable. Both tails fit
 * after the original measured prefixes in the same row bank. */
#define LANE_SLICE_MS 8u
static int resume_lane_preview(unsigned budget)
{
    struct LaneCursor *left=job.preview.lane,*right=left+1;
    unsigned second=job.preview.second_group,end=job.preview.group_end;
    DWORD started=budget?GetTickCount():0;
    unsigned chunks=0,measured_units=0;
    while(left->group<second || right->group<end){
        int length;
        if(left->group<second){
            length=measure_lane_chunk(left);
            job.preview.left_tail_end=job.used;
            if(left->group==second && left->image!=job.preview.second_image)return -1;
        }else length=measure_lane_chunk(right);
        if(!length)return -1;
        if(budget){
            ++chunks;
            measured_units+=(unsigned)length;
            if(chunks>=budget*4u || measured_units>=budget*CHUNK_UNITS || GetTickCount()-started>=LANE_SLICE_MS){
                if(left->group==second && right->group==end)break;
#ifdef TB_AUTO_DEBUG
                TB_DEBUG_LOG("flow-lane-yield","rows=%d measured=%d left_at=%d right_at=%d chunks=%u units=%u elapsed=%lu",
                    count,job.used,left->at,right->at,chunks,measured_units,(unsigned long)(GetTickCount()-started));
#endif
                return 1;
            }
        }
    }
    if(end==job.bands && right->image!=job.image_count)return -1;
    int visible_split=job.preview.visible_split,measured_split=job.preview.measured_split;
    int measured_end=job.preview.measured_end,left_tail_end=job.preview.left_tail_end;
    int final_used=job.used;
#ifdef TB_AUTO_DEBUG
    int preview_height=height,verify=tb_debug_enabled();
    uint32_t first_hash=verify?lane_preview_hash(job.preview.height,preview_height):0;
#endif
    /* Restore source order, then insert the first-lane tail before the
     * second lane. Only this commit changes the published row IDs. */
    rotate_row_ranges(visible_split,count,count+measured_split-visible_split);
    rotate_row_ranges(measured_split,measured_end,left_tail_end);
    rewind_lane_preview();
    job.used=final_used;
    job.at=right->at;
    job.image=right->image;
    job.next_margin_top=right->top_margin;
    job.next_margin_bottom=right->bottom_margin;
    discard_paint_placeholder(end-1,job.at);
    job.split=measured_split+(left_tail_end-measured_end);
    job.reverse=job.groups[job.group].center;
    job.group=end;
    publish_prefix(end-1);
#ifdef TB_AUTO_DEBUG
    if(verify){
        uint32_t full_hash=lane_preview_hash(job.preview.height,preview_height);
        TB_DEBUG_LOG("flow-lane-verify","match=%d preview=%08lx final=%08lx",first_hash==full_hash,
            (unsigned long)first_hash,(unsigned long)full_hash);
        TB_DEBUG_LOG("flow-lane-reuse","rows=%d left=%d right=%d",measured_end-job.preview.count,
            measured_split-job.preview.count,measured_end-measured_split);
    }
#endif
    return 0;
}

/* -1: use native fallback. 0: complete. 1: published prefix with work pending. */
int tb_flow_continue(int pixel_target,unsigned chunk_budget)
{
    if(!tb_flow_pending())return height?0:-1;
    unsigned chunk=0;
    if(job.preview.right_start){
        int state=resume_lane_preview(chunk_budget);
        if(state<0){release_probe();return -1;}
        if(state>0)return 1;
        if(job.group<job.bands && (chunk_budget || (pixel_target>0 && offsets[height]>=pixel_target)))return 1;
    }
    while(job.group<job.bands){
        unsigned g=job.group;
        if(pixel_target>0 && preview_lanes(g,pixel_target))return 1;
        if(job.groups[g].lane==TB_FLOW_PAINT_GRID){
            publish_paint_grid(job.groups+g);
            if(job.group==job.bands)break;
            if(count && (++chunk==chunk_budget || (pixel_target>0 && offsets[height]>=pixel_target)))return 1;
            continue;
        }
        if(job.groups[g].lane==TB_FLOW_TEXT_GRID){
            if(!publish_text_grid(job.groups+g)){release_probe();return -1;}
            if(job.group==job.bands)break;
            if(++chunk==chunk_budget || (pixel_target>0 && offsets[height]>=pixel_target))return 1;
            continue;
        }
        if(job.groups[g].inner&TB_FLOW_PACK_FIRST){
            if(!publish_packed_axis()){release_probe();return -1;}
            if(job.group==job.bands)break;
            if(++chunk==chunk_budget || (pixel_target>0 && offsets[height]>=pixel_target))return 1;
            continue;
        }
        int end=g+1<job.bands?job.groups[g+1].at:units;
        int next=chunk_end(job.at,end);
        const TbFlowFloat *f=job.figure<job.float_count?job.floats+job.figure:NULL;
        if(f && f->begin==job.at){
            if(!(f->box?publish_float(f):publish_cell_pair(f))){release_probe();return -1;}
            ++job.figure;
            if(job.group==job.bands)break;
            if(++chunk==chunk_budget || (pixel_target>0 && offsets[height]>=pixel_target))return 1;
            continue;
        }
        if(f && next>f->begin && job.at<f->begin)next=f->begin;
        if(job.groups[g].lane==TB_FLOW_RIGHT)job.split=job.used;
        if(job.groups[g].lane==TB_FLOW_THIRD)job.third=job.used;
        if(job.groups[g].lane==TB_FLOW_WRAP_START)job.row_gap=job.groups[g].gap;
        if(job.groups[g].lane==TB_FLOW_LEFT || job.groups[g].lane==TB_FLOW_WRAP_START)job.reverse=job.groups[g].center;
        unsigned geometry=job.groups[g].inner;
        if(geometry&TB_FLOW_FIXED_ITEM){
            job.fixed_item[job.third?2:job.split?1:0]=(unsigned short)(geometry&TB_FLOW_FIXED_MASK);
            geometry=0;
        }
        unsigned inner=geometry&TB_FLOW_INNER_MASK;
        if((geometry&~TB_FLOW_INNER_MASK) && !(geometry&TB_FLOW_VIEWPORT_TAIL) && job.at==job.groups[g].at){
            unsigned lane=job.third?2:job.split?1:0;
            job.card_lanes|=1u<<lane;
            if(geometry&TB_FLOW_CARD_TAIL)job.card_tail[lane]=(unsigned short)(job.used+1);
            else job.card_surface[lane]=(unsigned short)((geometry>>TB_FLOW_CARD_SHIFT)&TB_FLOW_CARD_SURFACE_MASK);
        }
        unsigned axes=job.groups[g].axes;
        if(axes&TB_FLOW_AXIS_MASK)job.axis=axes&TB_FLOW_AXIS_MASK;
        if((axes>>TB_FLOW_AXIS_INNER_SHIFT)&TB_FLOW_AXIS_MASK)job.inner_axis=(axes>>TB_FLOW_AXIS_INNER_SHIFT)&TB_FLOW_AXIS_MASK;
        int gallery=0;
        if(!inner && !job.groups[g].lane && job.image_count>1){
            int bound=f && f->begin<end?f->begin:end;
            for(unsigned i=job.image;i+1<job.image_count && flow_images[i].at<(unsigned)next;++i){
                if(!joined_pictures(i,bound))continue;
                if(flow_images[i].at>(unsigned)job.at){next=(int)flow_images[i].at;break;}
                /* Publisher provides reserved CRLFs, never visible text. */
                next=add_picture_row(job.groups+g,bound);
                if(next<0){release_probe();return -1;}
                gallery=1;break;
            }
        }
        if(inner==TB_FLOW_INNER_FIRST)job.inner_first=job.used;
        else if(inner==TB_FLOW_INNER_RIGHT && job.inner_split<0)job.inner_split=job.used;
        if(!gallery && !add_chunk(job.groups+g,job.at,next,NULL)){
#ifdef TB_AUTO_DEBUG
            TB_DEBUG_LOG("flow-fallback","chunk=%u at=%d next=%d used=%u",g,job.at,next,(unsigned)job.used);
#endif
            release_probe();return -1;
        }
        if(next==units)discard_paint_placeholder(g,next);
        if(inner==TB_FLOW_INNER_RIGHT)job.inner_end=job.used;
        job.at=next;
        if(next==end){
            if(axes>>TB_FLOW_AXIS_END_SHIFT)job.axis_end=axes>>TB_FLOW_AXIS_END_SHIFT;
            ++job.group;
        }
        if(job.group<job.bands){
            unsigned lane=job.groups[job.group].lane;
            if(lane==TB_FLOW_LEFT_MORE || lane==TB_FLOW_RIGHT || lane==TB_FLOW_RIGHT_MORE ||
               lane==TB_FLOW_THIRD || lane==TB_FLOW_THIRD_MORE ||
               lane==TB_FLOW_LABEL_SECOND || lane==TB_FLOW_LABEL_LAST || lane==TB_FLOW_MENU_NEXT ||
               lane==TB_FLOW_MENU_END || lane==TB_FLOW_MENU_RIGHT)continue;
        }
        if(job.group==job.bands && (!job.used || job.image!=job.image_count)){
#ifdef TB_AUTO_DEBUG
            TB_DEBUG_LOG("flow-fallback","used=%u images=%u/%u",(unsigned)job.used,job.image,job.image_count);
#endif
            release_probe();
            return -1;
        }
        publish_prefix(g);
        if(job.group==job.bands)break;
        if(++chunk==chunk_budget || (pixel_target>0 && offsets[height]>=pixel_target))return 1;
    }
    if(!height || job.image!=job.image_count){release_probe();return -1;}
    publish_gap(vertical_space(0,job.pending_bottom));
    cache_layout();
    release_probe();
    return 0;
}
