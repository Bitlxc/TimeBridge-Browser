#ifndef TB_FLOW_LAYOUT_H
#define TB_FLOW_LAYOUT_H
#include <windows.h>
#include "article.h"
#include "../src/image.h"
enum { TB_FLOW_INNER_FIRST=1, TB_FLOW_INNER_LEFT, TB_FLOW_INNER_RIGHT };
#define TB_FLOW_INNER_MASK 3u
#define TB_FLOW_CARD_SHIFT 2u
#define TB_FLOW_CARD_SURFACE_MASK 127u
#define TB_FLOW_CARD_TAIL (1u<<9)
#define TB_FLOW_VIEWPORT_TAIL (1u<<10) /* shares the surface ID bits, never a card */
#define TB_FLOW_FIXED_ITEM (1u<<15)
#define TB_FLOW_PACK_FIRST (1u<<14)
#define TB_FLOW_PACK_LAST (1u<<13)
#define TB_FLOW_PACK_DISTRIBUTE (1u<<12) /* first band's gap = height; center = owner, direction and mode */
#define TB_FLOW_PACK_REVERSE (1u<<8)
#define TB_FLOW_PACK_SHIFT 9u
#define TB_FLOW_FIXED_MASK 0x07ffu /* integer cross height */
#if TB_FLEX_HEIGHT_MAX > TB_FLOW_FIXED_MASK
#error Fixed item heights must fit in the band key
#endif
#if TB_ART_SURFACES > TB_FLOW_CARD_SURFACE_MASK
#error Card surface IDs must fit in a flow band
#endif
enum {
    TB_FLOW_LEFT=1, TB_FLOW_RIGHT, TB_FLOW_LEFT_MORE,
    TB_FLOW_LABEL_FIRST, TB_FLOW_LABEL_SECOND, TB_FLOW_LABEL_LAST, TB_FLOW_RIGHT_MORE,
    TB_FLOW_WRAP_START, TB_FLOW_THIRD, TB_FLOW_THIRD_MORE,
    TB_FLOW_MENU_FIRST, TB_FLOW_MENU_NEXT, TB_FLOW_MENU_END, TB_FLOW_MENU_RIGHT,
    TB_FLOW_PAINT_GRID, TB_FLOW_PAINT_ITEM, TB_FLOW_TEXT_GRID, TB_FLOW_TEXT_ITEM
};
typedef struct {unsigned short at,x,w,lane,align,gap,center,pad_left,pad_right,font_size,line_height,inner,surface,axes,tab_size;} TbFlowBand;
typedef struct { int share,step,divisor; } TbFlowPack;
static inline TbFlowPack tb_flow_pack(unsigned mode,int n,int slack,int reverse)
{
    TbFlowPack p={0,0,1};
    if(slack<=0)return p;
    if(mode==TB_ALIGN_CONTENT_AROUND)p=(TbFlowPack){slack,2*slack,2*n};
    else if(mode==TB_ALIGN_CONTENT_EVENLY)p=(TbFlowPack){slack,slack,n+1};
    else if(mode==TB_ALIGN_CONTENT_BETWEEN){
        if(n>1)p=(TbFlowPack){0,slack,n-1};
        else if(reverse)p.share=slack;
    }else if(mode==TB_ALIGN_CONTENT_CENTER)p=(TbFlowPack){slack,0,2};
    else if(mode==TB_ALIGN_CONTENT_END || mode==(reverse?TB_ALIGN_CONTENT_FLEX_START:TB_ALIGN_CONTENT_FLEX_END))p.share=slack;
    return p;
}
#define TB_FLOW_AXIS_MASK 31u
#define TB_FLOW_AXIS_INNER_SHIFT 5u
#define TB_FLOW_AXIS_END_SHIFT 10u
#if TB_FLEX_PAIRS > TB_FLOW_AXIS_MASK
#error Axis owner IDs must fit in the band key
#endif
typedef struct {unsigned short left,right,parent,positioned;uint32_t color;unsigned char invisible;} TbFlowSurface;
unsigned tb_flow_surfaces(void);
uint32_t tb_flow_surface_rect(unsigned i,RECT *rect,int *positioned);
uint32_t tb_flow_surface_color(int line);
/* UI-thread data, valid only for the current immutable static article. */
typedef struct {unsigned at; const TbImageView *thumb; unsigned flags,link;} TbFlowImage;
#define TB_FLOW_IMAGE_ROOT 16u
#define TB_FLOW_IMAGE_HIDDEN 256u
typedef struct {unsigned short begin,end,left,right;} TbFlowInset;
/* Native-unit boundaries. box!=0: shifted figure then intersecting prose.
 * box==0: two-cell row, after is split, edge is second X, width and
 * shift are first and second cell widths. Same source order. */
typedef struct {unsigned short begin,after,limit,edge,box,right;short shift;unsigned short width;} TbFlowFloat;
#define TB_FLOW_ROW_UNITS 255
#define TB_FLOW_TABS (TB_TABLE_ROWS*7)
typedef struct {unsigned short at,x;} TbFlowTab;
#define TB_TAB_WRAP 0x8000u
#define TB_TAB_COMPACT 0x4000u
#define TB_TAB_SMALL 0x2000u
/* No text byte is consumed by the virtual tab at a hard-row start. */
#define TB_TAB_LEAD 0x1000u
/* The viewport is at most 1024 px; bit 11 marks a parallel table cell stop. */
#define TB_TAB_CELL 0x0800u
#define TB_TAB_X 0x07ffu
#define TB_CELL_INSET 3u
#define TB_CELL_FRAGMENTS 64
/* Keep numeric dates and unbreakable addresses intact. The byte-side
 * intrinsic pass and native-unit layout use the same ASCII break rule. */
static inline int tb_cell_break(unsigned prev,unsigned c,unsigned next)
{
    return c==' ' || (c=='-' && ((prev|32u)-'a')<26u && ((next|32u)-'a')<26u);
}
#define TB_TABLE_COMPACT_FONT 14u
#define TB_TABLE_SMALL_FONT 12u
int tb_flow_begin(HWND edit,const char *url,const TbFlowBand *groups,unsigned count,
                  const TbFlowImage *images,unsigned image_count,const TbFlowInset *insets,unsigned inset_count,
                  const TbFlowTab *tabs,unsigned tab_count,
                  const TbBlockMargin *margins,unsigned margin_count,const TbPadPaint *pad_paint,
                  const TbBlockMargin *axes,unsigned axis_count,
                  const TbFlowSurface *surfaces,unsigned surface_count,const TbFlowFloat *floats,unsigned float_count,
                  char *ansi,WCHAR *wide,int unicode);
/* Zero pixel target disables the viewport stop. Zero chunk budget drains the job.
 * Returns -1 on failure, 0 on completion, or 1 while work remains. */
int tb_flow_continue(int pixel_target,unsigned chunk_budget);
int tb_flow_pending(void);
unsigned tb_flow_permille(void);
int tb_flow_ready_at(int at);
const TbImageView *tb_flow_picture(int line,unsigned part,int *x,int *dy,unsigned *link);
void tb_flow_clear(void);
int tb_flow_count(void);
int tb_flow_height(void);
int tb_flow_y(int line);
int tb_flow_offset(int visual);
int tb_flow_row_at(int offset);
int tb_flow_row_height(int line);
int tb_flow_glyph_top(int line);
HFONT tb_flow_font(int line);
int tb_flow_slot_count(int y);
/* First source fragment of a wrapped grid row, or -1 for an ordinary slice. */
int tb_flow_table_row(int y,int *top,int *bottom);
int tb_flow_slot(int y,int slot);
int tb_flow_pick(int y,int x);
int tb_flow_vertical(int line,int x,int direction);
int tb_flow_start(int line);
int tb_flow_length(int line);
int tb_flow_width(int line);
int tb_flow_leading(int line);
int tb_flow_line(int index);
int tb_flow_x(int line,int index);
int tb_flow_origin(int line);
int tb_flow_positioned(int line);
int tb_flow_label(int line);
int tb_flow_glyph_end(int line,int index);
void tb_flow_padding(int line,int begin,int end,int *left,int *right);
int tb_flow_hit(int line,int x);
int tb_flow_text(int line,void *out,int cap);
#endif


