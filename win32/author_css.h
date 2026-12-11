#ifndef TB_AUTHOR_CSS_H
#define TB_AUTHOR_CSS_H
#include <stddef.h>
#include <stdint.h>
/* Page-local scratch; only the article worker owns this sheet. Zero it on navigation. */
#define TB_CSS_RULES 512
#define TB_CSS_INLINE_BYTES (128u*1024u)
#define TB_CSS_RESOURCE_BYTES (768u*1024u)
#define TB_CSS_BYTES (2u*1024u*1024u)
#define TB_CSS_COLORS 64
enum { CSS_WEIGHT,CSS_SPACE,CSS_DISPLAY,CSS_COLOR,CSS_WIDTH,CSS_MAX_WIDTH,CSS_ML,CSS_MR,CSS_PL,CSS_PR,CSS_GAP,CSS_GROW,CSS_DIRECTION,CSS_WRAP,CSS_SIZING,CSS_OPACITY,CSS_POSITION,CSS_ALIGN,CSS_JUSTIFY,CSS_BACKGROUND,CSS_BORDER_COLOR,CSS_BORDER_WIDTH,CSS_PT,CSS_PB,CSS_RADIUS,CSS_FONT_SIZE,CSS_LINE_HEIGHT,CSS_HEIGHT,CSS_GRID_TRACKS,CSS_GRID_CONFIG,CSS_GRID_ITEM,CSS_FLEX_BASIS,CSS_FLEX_SHRINK,CSS_MIN_WIDTH,CSS_ROW_GAP,CSS_MT,CSS_MB,CSS_ORDER,CSS_CLIP,CSS_CLIP_PATH,CSS_FLOAT,CSS_CLEAR,CSS_OVERFLOW_X,CSS_OVERFLOW_Y,CSS_LIST_TYPE,CSS_MULTI_WIDTH,CSS_MULTI_COUNT,CSS_MULTI_SPAN,CSS_ALIGN_ITEMS,CSS_OBJECT_FIT,CSS_GRID_ROWS,CSS_MIN_HEIGHT,CSS_MAX_HEIGHT,CSS_ALIGN_CONTENT,CSS_GRID_ROW_START,CSS_GRID_COLUMN_START,CSS_GRID_ROW_END,CSS_GRID_COLUMN_END,CSS_GRID_AREAS,CSS_GRID_AUTO_COLUMNS,CSS_INSET,CSS_POSITION_COMPLEX,CSS_OBJECT_POSITION,CSS_TAB_SIZE,CSS_VISIBILITY,CSS_PROPS };
enum { TB_FLOAT_NONE=1, TB_FLOAT_LEFT, TB_FLOAT_RIGHT, TB_FLOAT_OTHER };
enum { TB_POSITION_STATIC=1, TB_POSITION_FIXED, TB_POSITION_RELATIVE, TB_POSITION_ABSOLUTE, TB_POSITION_STICKY };
static inline int tb_css_out_of_flow(unsigned position)
{
    return position==TB_POSITION_ABSOLUTE || position==TB_POSITION_FIXED;
}
enum { TB_ALIGN_LEFT=1, TB_ALIGN_CENTER, TB_ALIGN_RIGHT };
#define TB_ALIGN_GRID_START 5u
#define TB_JUSTIFY_BETWEEN 4u
enum { TB_ALIGN_CONTENT_NORMAL=1, TB_ALIGN_CONTENT_BETWEEN, TB_ALIGN_CONTENT_AROUND,
       TB_ALIGN_CONTENT_EVENLY, TB_ALIGN_CONTENT_CENTER, TB_ALIGN_CONTENT_START,
       TB_ALIGN_CONTENT_END, TB_ALIGN_CONTENT_FLEX_START, TB_ALIGN_CONTENT_FLEX_END,
       TB_ALIGN_CONTENT_OTHER };
enum { CSS_NORMAL=1,CSS_BOLD,CSS_PRE,CSS_NONE,CSS_BLOCK,CSS_INLINE,CSS_FLEX,CSS_GRID,CSS_HIDDEN,CSS_VISIBLE };
typedef struct {
    unsigned value[CSS_PROPS];
    uint32_t important[(CSS_PROPS+31)/32], deferred[(CSS_PROPS+31)/32];
    unsigned short custom;
} TbDecl;
/* Geometry values: zero means unspecified; pixels are biased by one. */
#define TB_CSS_PERCENT 8192u
#define TB_CSS_EM 16384u
#define TB_CSS_AUTO 65535u
#define TB_CSS_GAP_NORMAL 65533u
#define TB_CSS_FIT_COVER 2u
#define TB_CSS_FIT_CONTAIN 3u
#define TB_CSS_FIT_NONE 4u
#define TB_CSS_FIT_SCALE_DOWN 5u
#define TB_CSS_FILL_HEIGHT (TB_CSS_PERCENT+100u)
#define TB_CSS_GRID_VIEWPORT_ROWS (TB_CSS_AUTO-1u)
#define TB_CSS_GRID_PX_COLUMN 0x8000u
#define TB_CSS_GRID_FIXED_REPEAT 0x9000u
#define TB_CSS_GRID_FIXED_REPEAT_MASK 0xfffff800u
#define TB_CSS_GRID_FIXED_REPEAT_FIT 0x0400u
#define TB_CSS_GRID_PX_ROWS 0x80000000u
#define TB_CSS_GRID_INTRINSIC_ROWS 0x40000000u /* 1fr auto */
#define TB_CSS_GRID_FIT_MASK 0xfffff800u
#define TB_CSS_GRID_FIT 0xf2000000u
#define TB_CSS_GRID_FIT_RIGHT 0x0400u
#define TB_CSS_GRID_PX_MASK 1023u
#define TB_CSS_GRID_TRIPLE_MASK 0xf8000000u
#define TB_CSS_GRID_TRIPLE 0xe0000000u
#define TB_CSS_GRID_TRIPLE_PX 511u
#define TB_CSS_GRID_LINE_OTHER 255u
#define TB_CSS_MULTI_AUTO 0xffffffffu
#define TB_CSS_FLEX_MAX_FACTOR 16u
#define TB_CSS_FLEX_LINE_ITEMS 3
#define TB_CSS_FLEX_ROW 1u
#define TB_CSS_FLEX_ROW_REVERSE 2u
#define TB_CSS_FLEX_COLUMN 3u
#define TB_CSS_FLEX_COLUMN_REVERSE 4u
#define TB_CSS_FLEX_UNSUPPORTED 65534u
#define TB_CSS_GRID_UNSUPPORTED 0xffffffffu
#define TB_CSS_FONT_INITIAL (16u<<16)
#define TB_READER_FONT_SIZE 20u
#define TB_READER_FONT_MIN 8u
#define TB_READER_FONT_MAX 36u
#define TB_READER_ROW_MAX 64u
/* Unitless line height as a ratio in hundredths, applied to each inherited font size. */
#define TB_CSS_LINE_RATIO 256u
/* Hundredths plus one. Zero is the legacy reader default. */
#define TB_CSS_TAB_PIXELS 0x8000u
#define TB_CSS_TAB_INHERIT 0xffffu
typedef struct { unsigned short width,max_width,ml,mr,pl,pr,border_box; } TbColumn;
uint32_t tb_css_object_position(uint32_t axes,uint32_t *offset);
void tb_css_column(const TbColumn *box,int *x,int *width);
int tb_css_grid_widths(unsigned tracks,int width,int gap,int *left,int *right);
/* Decode a named template after cascade. Map IDs are navigation scratch. */
unsigned tb_css_grid_template(unsigned *tracks);
#define TB_CSS_GRID_AREAS_NONE 254u
unsigned tb_css_grid_area_size(unsigned areas,int column);
unsigned tb_css_grid_axis_size(unsigned map);
unsigned tb_css_grid_position(unsigned map,unsigned areas,unsigned start,unsigned end,int column,int fixed);
unsigned tb_css_grid_cell(unsigned start,unsigned end);
unsigned tb_css_grid_single_row(unsigned start,unsigned end);
/* Packed repeated-grid endpoints. Each uses seven bits. */
#define TB_REPEAT_LINE_LIMIT 33u
#define TB_REPEAT_LINE_NEGATIVE 34u
#define TB_REPEAT_LINE_SPAN 67u
#define TB_REPEAT_LINE_INVALID 16384u
unsigned tb_css_grid_repeat_lines(unsigned start,unsigned end);
/* Low two bits: one-based start (zero is auto). High bits: span minus one. */
unsigned tb_css_grid_range(unsigned start,unsigned end);
/* Three-track encoding reserves zero for the one automatic column. */
void tb_css_grid_three_tracks(unsigned tracks,unsigned short widths[3]);
/* Decode the pixel minimum plus one for an elastic repeat. Zero means no repeat. */
unsigned tb_css_grid_auto_minimum(unsigned tracks,int *fit);
/* Equal automatic tracks: zero on fallback, otherwise the committed track count. */
unsigned tb_css_grid_repeat(unsigned tracks,int width,int gap,unsigned items,int widths[TB_CSS_FLEX_LINE_ITEMS]);
typedef struct {
    unsigned short basis, min_width, max_width;
    unsigned char grow, shrink;
} TbFlexItem;
int tb_css_flex_widths(const TbFlexItem item[2],int width,int gap,int *left,int *right);
int tb_css_flex_hypothetical(const TbFlexItem *item,int width);
int tb_css_flex_wrap_line(const TbFlexItem *items,unsigned count,int width,int gap,int *result);
void tb_css_reset_math(unsigned viewport);
int tb_css_pixels(unsigned value,int basis);
unsigned tb_css_font_length(unsigned value,unsigned font);
void tb_css_resolve_dimensions(TbDecl *style,unsigned computed,unsigned root);
unsigned tb_css_font_size(unsigned value,unsigned inherited,unsigned root);
unsigned tb_css_reader_font(unsigned computed);
/* One reachability bit per nonterminal prefix, indexed by ancestor or sibling axis. */
#define TB_CSS_STEPS 4
/* Preserve the previous total step and prefix arenas. A long selector pays
 * only for steps present on this page, not a fourth slot in every rule. */
#define TB_CSS_STEP_CAP (TB_CSS_RULES*3)
#define TB_CSS_PREFIX_CAP (TB_CSS_RULES*2)
#define TB_CSS_INPUTS 32
#define TB_CSS_FETCHES 24
#define TB_CSS_PRESENCE_BYTES 8192
typedef struct { uint32_t bits[(TB_CSS_PREFIX_CAP+31)/32]; } TbCssTrail;
#define TB_CSS_ATTR_RULES 128
#define TB_CSS_ATTR_INPUTS 16
#define TB_CSS_ATTR_PER_STEP 3
#define TB_CSS_ATTR_VALUE_SCAN 4096u
typedef struct { const char *name,*value; size_t name_len,value_len; unsigned bucket; } TbCssAttrInput;
typedef struct { unsigned count,details_open; TbCssAttrInput item[TB_CSS_ATTR_INPUTS]; } TbCssAttrs;
typedef struct { char name[32],value[64]; unsigned short next; unsigned char name_len,length,op,fold; } TbCssAttrRule;
#define TB_CSS_KEY_MAX 127
#define TB_CSS_KEY_BYTES (48u*1024u)
typedef struct {
    char tag[32];
    unsigned short next,attribute,key,extra_class;
    unsigned char kind,relation,attribute_count,key_length,extra_length,required_state;
} TbCssStep;
typedef struct { unsigned short first,prefix,specificity; unsigned char count,layer; TbDecl decl; } TbCssRule;
#define TB_CSS_ORDER_ZERO 32768u
#define TB_CSS_ORDER_UNKNOWN 65535u
#define TB_CSS_LAYERS 32
typedef struct { unsigned char length; char name[63]; } TbCssLayer;
#define TB_CSS_VARIABLES 256
#define TB_CSS_EXPRESSIONS 2048
#define TB_CSS_CUSTOM_DECLS 1024
#define TB_CSS_VALUE_BYTES (32u*1024u)
typedef struct { unsigned short value[TB_CSS_VARIABLES]; } TbCssScope;
typedef struct { unsigned short offset,length,fallback,name; } TbCssExpr;
typedef struct { unsigned short next,name,expr,important; } TbCssCustom;
typedef struct { unsigned short next; unsigned char length; char text[63]; } TbCssVarName;
typedef struct { unsigned char bits[TB_CSS_PRESENCE_BYTES]; } TbCssPresence;
typedef struct { const TbCssPresence *presence; TbCssRule rules[TB_CSS_RULES]; TbCssStep steps[TB_CSS_STEP_CAP];
    unsigned short buckets[64]; unsigned count,step_count,prefixes,bytes; TbCssTrail propagate;
    unsigned layer_count;
    TbCssLayer layer[TB_CSS_LAYERS];
    unsigned var_names,expressions,customs,value_bytes;
    unsigned short var_buckets[128];
    TbCssVarName var_name[TB_CSS_VARIABLES];
    TbCssExpr expression[TB_CSS_EXPRESSIONS];
    TbCssCustom custom[TB_CSS_CUSTOM_DECLS];
    char values[TB_CSS_VALUE_BYTES];
    unsigned attributes,siblings,key_bytes;
    char keys[TB_CSS_KEY_BYTES];
    TbCssTrail sibling_mask,following;
    unsigned short attribute_heads[64];
    TbCssAttrRule attribute[TB_CSS_ATTR_RULES];
} TbSheet;
void tb_css_presence_add(TbCssPresence *presence,const char *tag,const char *id,size_t ni,
                         const char *classes,size_t nc);
int tb_css_media_matches(const char *source,size_t n,unsigned width);
void tb_css_begin_variables(void);
void tb_css_note_inline_vars(TbSheet *s,const char *source,size_t n);
void tb_css_finish_variables(TbSheet *s);
void tb_css_sheet(TbSheet *s,const char *p,size_t n,unsigned width);
size_t tb_css_clean(char *output,const char *source,size_t length);
typedef void (*TbCssImport)(void *ctx,const char *ref,size_t length,int more_imports);
void tb_css_sheet_clean(TbSheet *s,const char *source,size_t length,unsigned width,
                       TbCssImport import_sheet,void *ctx);
void tb_css_note_attr(const TbSheet *s,TbCssAttrs *attrs,const char *name,size_t name_len,const char *value,size_t value_len);
TbDecl tb_css_match(TbSheet *s,const char *tag,const char *id,size_t ni,const char *classes,size_t nc,const char *attr,size_t na,
                    const TbCssAttrs *attrs,const TbCssTrail *parent,TbCssTrail *child,TbCssTrail *siblings,
                    const TbCssScope **scope,TbCssScope *local_scope);
#endif
