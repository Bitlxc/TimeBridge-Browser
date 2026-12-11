#ifndef TB_ARTICLE_H
#define TB_ARTICLE_H
#include <stddef.h>
#include "browser_state.h"
#include "author_css.h"
/* UTF-8 bytes and ordered marks in the original content flow, single worker. */
#define TB_ART_TEXT 28000
#define TB_ART_MARKS 192
#define TB_ART_PICS 4
#define TB_ART_SMALL_PICS 16u
#define TB_ART_IMAGE_VIEWS (TB_ART_PICS+TB_ART_SMALL_PICS)
#define TB_ART_NAV_LINKS 64
enum { TB_ART_LINK, TB_ART_IMAGE, TB_ART_SECTION, TB_ART_NAMED_SECTION, TB_ART_DISCLOSURE,
       TB_ART_VIDEO_CANDIDATE, TB_ART_VIDEO, TB_ART_VIDEO_ALTERNATE, TB_ART_LATE_SECTION, TB_ART_SEARCH, TB_ART_SEARCH_READY, TB_ART_INERT_LABEL };
#define TB_ART_DISCLOSURES 32u
#define TB_ART_FRAGMENT_MAX 256
/* Decode one spelling for a fragment lookup, without '+' or NUL folding. */
int tb_article_fragment_decode(const char *value,char out[TB_ART_FRAGMENT_MAX+1]);
enum { TB_PICTURE_NAV_LINK=1, TB_PICTURE_NARROW_CELL=2, TB_PICTURE_JOIN=4, TB_PICTURE_SPACE=8, TB_PICTURE_COVER=16, TB_PICTURE_CONTAIN=32,
       TB_PICTURE_NONE=64, TB_PICTURE_SCALE_DOWN=128, TB_PICTURE_INVISIBLE=256 };
/* For an image, [offset,alt_end) is the optional replacement text on its
 * reserved source row; owner is the enclosing link mark (1-based).
 * NAV_LINK/NARROW_CELL rank fetches. JOIN/SPACE retain source adjacency
 * lost when the parser reserves a fallback row for each image. */
typedef struct { unsigned offset; unsigned char kind,nav_link,local_target; unsigned short picture_flags; char *value;
    unsigned short box,width,height,max_width,alt_end; unsigned char owner,surface; uint32_t image_position,image_position_offset; } TbArticleMark;
#define TB_ART_RUNS 512
#define TB_ART_COLUMNS 8
#define TB_TABLE_ROWS 256
#define TB_TABLE_COLS 12
#define TB_TABLE_VSPANS 64
#define TB_ROW_SECTION 1u
#define TB_ROW_VSPAN 2u
#define TB_ROW_PICTURE 4u
typedef struct { unsigned short key, height; } TbTableVSpan;
#define TB_LONG_TABLE_ROWS 512
#define TB_LONG_TABLE_BYTES (24u*1024u)
#define TB_LONG_TABLE_COLS 4
typedef struct {
    unsigned short begin,end,group,box,font;
    unsigned char header,unsupported,cells,span[(TB_TABLE_COLS+1)/2],flags;
} TbTableRow;
/* A single overflow group per document. Tail rows reuse one parser scratch
 * record; publication derives their separators from the bounded source span. */
typedef struct { unsigned short group,end,rows; unsigned char cols,bad; TbTableRow row; } TbLongTable;
static inline unsigned tb_table_span(const TbTableRow *row,unsigned cell)
{ return (row->span[cell>>1]>>((cell&1u)*4))&15u; }
#define TB_ART_BOXES 256
#define TB_ART_BANDS 384
#define TB_ART_MARGINS 192
#define TB_ART_SURFACES 64
#define TB_PAINT_GRIDS 8u
#define TB_PAINT_GRID_ROWS 3u
#define TB_PAINT_GRID_CELLS 6u
#define TB_PAINT_GRID_MEDIA 252u
#define TB_GRID_PEER_LAST 1u
#define TB_GRID_PEER_FIRST 2u
#define TB_PAINT_GRID_REPEAT_ROWS 253u
#define TB_PAINT_GRID_REPEAT 254u
#define TB_PAINT_REPEAT_FIT 1u
#define TB_PAINT_REPEAT_FLEX 2u
#define TB_PAINT_REPEAT_POSITIONED 4u
#define TB_PAINT_REPEAT_STACKING 8u
#define TB_REPEAT_PAINT_HEIGHT 1u
#define TB_REPEAT_PAINT_OVERLAY 2u
#define TB_PAINT_GRID_SINGLE 255u /* mode: natural single-column Grid */
typedef struct { unsigned short width,height,begin,end; unsigned char surface,row,zero,margin_bottom; } TbPaintItem;
/* Repeated columns use two bits for a row. Both repeat modes pack the two
 * endpoints of their repeated axis into the remaining fourteen bits. */
static inline unsigned tb_repeat_item_lines(const TbPaintItem *item)
{
    return ((unsigned)item->row>>2)|((unsigned)item->zero<<6);
}
/* Natural Grid reuses zero: bits 0–1 are extra columns, 2–3 extra rows. */
static inline unsigned tb_grid_occupancy(unsigned slot,unsigned span)
{
    if(!slot || slot>3*TB_PAINT_GRID_ROWS || span>=16)return 0;
    unsigned col=(slot-1u)%3u, row=(slot-1u)/3u;
    unsigned cols=1+(span&3u),rows=1+(span>>2);
    if(col+cols>3 || row+rows>TB_PAINT_GRID_ROWS)return 0;
    unsigned mask=0,part=((1u<<cols)-1u)<<(slot-1u);
    for(unsigned i=0;i<rows;++i){mask|=part;part<<=3;}
    return mask;
}
typedef struct {
    unsigned short at,end,box,height,gap,width,marks,track[TB_PAINT_GRID_ROWS];
    unsigned char surface,mode,rows,n;
    unsigned short tail_box; /* Media: nested Grid in the third row. */
    unsigned char tail_peer; /* Source position of the companion in the nested group. */
    unsigned char tail_right; /* Outer group: use the second column for the nested Grid. */
    /* Natural grids (height == 0) use track[] as three column widths, width
     * as column gap, rows as the explicit minimum row count, and each item's
     * width/height as packed side padding. Media grids use the nonzero
     * column as the image cap, track[2] for the flexible first row, and
     * marks for the one-based image mark after validation. For repeats, track[0] is the
     * pixel track minimum, track[1] stores the repeat flags, and track[2] is the
     * fixed implicit column width. Repeated rows use the same first two
     * fields for their vertical axis, with height and width the container
     * height and fixed column width. After closing a paint-only repeat on
     * either axis, marks holds two packed outer margins. A repeat
     * item with margin_bottom set stores a fixed height or a positioned fill. */
    TbPaintItem item[TB_PAINT_GRID_CELLS];
} TbPaintGrid;
#define TB_ART_PAD_PAINT 128
#define TB_SURFACE_OWN_BOX 0x8000u
/* At a content edge, ordinary positive margins collapse; everything inside
 * the first nonzero padding stays additive. Paint links are one-based. */
typedef struct {unsigned short at,top,bottom,gap,inside_top,inside_bottom,axis;
    unsigned char paint_top,paint_bottom;} TbBlockMargin;
typedef struct {unsigned short extent;unsigned char surface,next;} TbPadPaint;
typedef struct { unsigned short offset,box,align,font_size,line_height,surface,tab_size; } TbBand;
typedef struct { unsigned short parent; TbColumn value; } TbBox;
/* Paint identity, not a new geometry box. The high bit means the parser
 * created this block's own box; only then does its paint include padding. */
typedef struct {unsigned short parent,box;unsigned char invisible;uint32_t color;} TbArticleSurface;
#define TB_MULTI_GROUPS 8
#define TB_MULTI_BYTES (12*1024)
#define TB_MULTI_LANES 3
/* The parser retains the first/last item and count. Finalization recovers
 * the three possible cuts from the bounded range of one-row items. */
typedef struct {unsigned short first,last,n,end,cut2,cut3[2],box,list_box,width,gap,count;unsigned char state;} TbMulticol;
#define TB_ART_FLOATS TB_ART_PICS
/* Sparse source ranges; a figure and its following prose remain in source order. */
typedef struct {unsigned short begin,after,limit,box,intrinsic;unsigned char scope,side;} TbFloatFigure;
#define TB_FLEX_PAIRS 24
#define TB_FLEX_ITEMS 8
#define TB_FLEX_HEIGHT_MAX 1024u
#define TB_FLEX_PACK_UNITS 2048u
enum { TB_GRID_REVERSE=1, TB_GRID_VCENTER=2, TB_GRID_NO_STRETCH=4 };
typedef struct {
    unsigned short item[TB_FLEX_ITEMS],gap,n,disabled,links,justify;
    unsigned short wrap,row_gap,single_child_flex,parent_pair;
    unsigned short last_order,full_items,fixed_height,menu,menu_right,grid_flags;
    /* Flex: definite width +1 for auto-basis items; cross height +1 for
     * fixed-height wrap with explicit bases. Grid: 1 for a stretchable
     * card without a tail; otherwise its last child source offset +2. */
    unsigned short child_width[TB_FLEX_ITEMS];
    unsigned short margin_left[TB_FLEX_ITEMS],margin_right[TB_FLEX_ITEMS];
    unsigned tracks;
    unsigned short begin,end; /* Source extent of a possible horizontal axis. */
    unsigned char cross_pack,cross_surface;
    TbFlexItem flex[TB_FLEX_ITEMS];
} TbFlexPair;
enum { TB_RUN_BOLD=1, TB_RUN_CODE=2, TB_RUN_BUTTON=4, TB_RUN_INVISIBLE=1024, TB_RUN_COLOR_SHIFT=3 };
/* Source byte offsets until publication, then native EDIT character offsets.
 * link is 1-based (zero means no action). */
typedef struct { unsigned short begin,end,flags,link,pad_left,pad_right,border_width,radius; uint32_t background,border_color; } TbTextRun;
typedef struct { char text[TB_ART_TEXT+1]; unsigned len,count; unsigned short text_limit; unsigned char passive,truncated; int fragment_at;
    unsigned range_at,next_range; /* Source byte offsets in the normalized HTML. */
    unsigned short viewport_tail,viewport_surface; /* footer source offset +1; optional stretchable middle surface */
    unsigned char page_box[TB_ART_BOXES]; /* Visible body/main with explicit width. */
    unsigned columns; TbColumn column[TB_ART_COLUMNS];
    unsigned boxes,bands; int band_overflow; TbBox box[TB_ART_BOXES]; TbBand band[TB_ART_BANDS];
    unsigned margins,pad_paints; TbBlockMargin margin[TB_ART_MARGINS];
    TbPadPaint pad_paint[TB_ART_PAD_PAINT];
    unsigned surfaces; TbArticleSurface surface[TB_ART_SURFACES];
    unsigned paint_grids; TbPaintGrid paint_grid[TB_PAINT_GRIDS];
    unsigned pairs; TbFlexPair pair[TB_FLEX_PAIRS];
    unsigned multicol; TbMulticol multi[TB_MULTI_GROUPS];
    unsigned figures; TbFloatFigure figure[TB_ART_FLOATS];
    unsigned table_rows; TbTableRow table_row[TB_TABLE_ROWS]; TbLongTable long_table;
    unsigned table_vspans; TbTableVSpan table_vspan[TB_TABLE_VSPANS];
    unsigned colors; uint32_t palette[TB_CSS_COLORS];
    unsigned short runs; unsigned char run_pressure,rail_mark; TbTextRun run[TB_ART_RUNS];
    unsigned ref_used,disclosures;
    uint32_t disclosure_open,disclosure_changed,disclosure_touched;
    unsigned char disclosure_group[TB_ART_DISCLOSURES]; /* zero is ungrouped */
    char refs[65536];
    TbArticleMark mark[TB_ART_MARKS]; } TbArticle;
void tb_markdown_read(const char *p,TbArticle *a);
int tb_article_ascii(const char *p,size_t bytes);
unsigned tb_article_profile(const char *host,const char *path);
/* The network worker removes comments once per downloaded resource. */
/* url is non-NULL only for an import-capable source. It is a stable,
 * interned final URL, also used as the active-chain key. */
typedef struct {const char *text;size_t length;const char *url;} TbCssSource;
/* parent is NULL for HTML links, otherwise the importing stylesheet's URL.
 * more_external reports a possible later stylesheet, not a new URL. */
typedef TbCssSource (*TbCssLoad)(void *ctx,const char *parent,const char *ref,int anonymous,int more_external);
int tb_article_resources(unsigned profile,const char *html,TbArticle *out,TbCssLoad load,void *ctx,unsigned viewport_width);
typedef struct {
    const char *arrival;
    int (*same_doc)(void *ctx,const char *href);
    void *ctx;
    unsigned range_at;
    int reading_windows;
} TbArticleNavigation;
/* Network-owned document identity is optional; the parser itself never
 * resolves URLs or holds network state. */
int tb_article_navigate(unsigned profile,const char *html,TbArticle *out,TbCssLoad load,void *ctx,
                        unsigned width,int disclosures,uint32_t changed,uint32_t touched,const TbArticleNavigation *nav);
/* Initial navigation: one requested URL fragment; no dependency on the
 * set of local hrefs, mark counts, or the COMBOBOX. */
int tb_article_page(unsigned profile,const char *html,TbArticle *out,TbCssLoad load,void *ctx,
                    unsigned viewport_width,int disclosures,const char *fragment);
/* In the supported original-source path, changed toggles ordinal bits relative
 * to each element's boolean open attribute. No site or HTML id dependency. */
int tb_article_disclosures(const char *html,TbArticle *out,TbCssLoad load,void *ctx,
                           unsigned viewport_width,uint32_t changed,uint32_t touched);
int tb_article_toggle(const TbArticle *article,unsigned slot,uint32_t *changed,uint32_t *touched);
int tb_article_read(unsigned profile,const char *html,TbArticle *out);
#endif
