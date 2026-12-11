#include "folio.h"
#include "geometric_ui.h"
#include "../demo/reading_font.h"
#include "../src/render_layout.h"
#include "../src/glyph_swar.h"
#ifdef TB_USE_X86_COPY
#include "../src/pixel_x86.h"
#endif
#include <string.h>

/* Sprite coordinates and word positions use the same document space as links. */
typedef struct { uint16_t left, top, right, bottom; TbPage target; } FolioLink;
#include "../demo/folio/specimen.inc"

#define COUNT(a) ((int)(sizeof(a) / sizeof((a)[0])))
#define VIEW_H (TB_UI_STATUS_Y - TB_UI_BODY_Y)
static const TbFolioScene builtin = { FOLIO_HEIGHT, FOLIO_LEFT, FOLIO_RIGHT,
    COUNT(sprites), COUNT(words), sprites, words, raster_rows, raster_data };
static const TbFolioScene *current = &builtin;
void tb_folio_select(const TbFolioScene *scene) { current = scene ? scene : &builtin; }
static uint32_t palette[3][256];
static const uint8_t *atlas[95];
static uint8_t advances[95];

void tb_folio_init(uint32_t background, uint32_t ink, uint32_t muted, uint32_t accent)
{
    uint32_t colors[3] = {ink, muted, accent};
    int i, a;
    for (i = 0; i < 3; ++i)
        for (a = 0; a < 256; ++a)
            palette[i][a] = tb_blend_one_swar(background, (uint32_t)a, colors[i]);
    for (i = 0; i < 95; ++i) {
        int w, h;
        atlas[i] = get_glyph_bitmap((char)(i + 32), &w, &h);
        advances[i] = (uint8_t)w;
    }
}

int tb_folio_limit(void) { return current->height - VIEW_H; }
void tb_folio_columns(int *left, int *right) { *left = current->left; *right = current->right; }

int tb_folio_link(int x, int document_y, TbPage *target)
{
    int i;
    for (i = 0; i < COUNT(links); ++i) {
        const FolioLink *link = links + i;
        if (x >= link->left && x < link->right && document_y >= link->top && document_y < link->bottom) {
            *target = link->target;
            return 1;
        }
    }
    return 0;
}

static void fill(uint32_t *dst, int n, uint32_t color)
{
    while (n-- > 0) *dst++ = color;
}

static void decode_row(uint32_t *dst, const uint8_t *data, const uint32_t *colors)
{
    unsigned cmd;
    while ((cmd = *data++) != 0) {
        unsigned n = cmd & 63;
        if (cmd < 64) dst += n;
        else if (cmd < 128) {
            fill(dst, (int)n, colors[*data++]);
            dst += n;
        } else {
            while (n--) *dst++ = colors[*data++];
        }
    }
}

static void color_row(uint32_t *dst,const uint8_t *p,int width)
{
    while (width-- > 0) {
        uint32_t rgb=((uint32_t)p[0]<<16)|((uint32_t)p[1]<<8)|p[2];
        *dst=tb_blend_one_swar(*dst,p[3],rgb);
        ++dst; p+=4;
    }
}

static void draw_rows(uint32_t *view, int origin, int top, int bottom)
{
    int i, lo = 0, hi = current->word_count;
    int y;
    for (y = top; y < bottom; ++y)
        fill(view + (y-origin)*TB_UI_WIDTH + current->left, current->right-current->left, palette[0][0]);
    for (i = 0; i < current->sprite_count; ++i) {
        const FolioSprite *s = current->sprites + i;
        int end = s->y+s->h < bottom ? s->y+s->h : bottom;
        for (y = s->y > top ? s->y : top; y < end; ++y) {
            const uint8_t *row = current->raster + current->rows[s->row + y-s->y];
            uint32_t *dst=view + (y-origin)*TB_UI_WIDTH + s->x;
            if (s->role==3) color_row(dst,row,s->w);
            else decode_row(dst,row,palette[s->role]);
        }
    }
    /* Find the first intersecting word even on a jump straight to the footer. */
    while (lo < hi) {
        int mid = lo + (hi-lo)/2;
        if (current->words[mid].y + TB_READING_GLYPH_H <= top) lo = mid+1;
        else hi = mid;
    }
    for (i = lo; i < current->word_count && current->words[i].y < bottom; ++i) {
        const FolioWord *word = current->words+i;
        const char *ch = word->text;
        int x = word->x;
        int first = word->y > top ? word->y : top;
        int end = word->y + TB_READING_GLYPH_H;
        if (end > bottom) end = bottom;
        while (*ch) {
            int code = (unsigned char)*ch++ - 32;
            int w = advances[code];
            const uint8_t *mask = atlas[code] + (first-word->y)*w;
            for (y = first; y < end; ++y, mask += w)
                tb_blend_scanline(view + (y-origin)*TB_UI_WIDTH + x, mask, w, palette[word->role][255]);
            x += w;
        }
    }
}

/* Live article layouts consist of raster slots. Recompose their overlap in
 * document order, clipping every write to the visible dirty rectangle. */
void tb_folio_patch(uint32_t *view,int origin,const FolioSprite *bounds,HWND window)
{
    int left=bounds->x,right=left+bounds->w;
    int top=bounds->y>origin ? bounds->y : origin;
    int bottom=bounds->y+bounds->h, i,y;
    RECT dirty;
    if (bottom>origin+VIEW_H) bottom=origin+VIEW_H;
    if (top>=bottom) return;
    for (y=top;y<bottom;++y) fill(view+(y-origin)*TB_UI_WIDTH+left,right-left,palette[0][0]);
    for (i=0;i<current->sprite_count;++i) {
        const FolioSprite *s=current->sprites+i;
        if (s->x>=right || s->x+s->w<=left) continue;
        for (y=s->y>top ? s->y : top;y<bottom && y<s->y+s->h;++y) {
            const uint8_t *p=current->raster+current->rows[s->row+y-s->y];
            uint32_t *row=view+(y-origin)*TB_UI_WIDTH;
            int x=s->x;
            if (s->role==3) {
                int start=x>left?x:left,end=x+s->w<right?x+s->w:right;
                color_row(row+start,p+4*(start-x),end-start);
                continue;
            }
            while (*p && x<right) {
                int cmd=*p++,n=cmd&63, start=x>left?x:left, end=x+n<right?x+n:right;
                if (cmd>=128) {
                    int k;
                    for (k=start;k<end;++k) row[k]=palette[s->role][p[k-x]];
                    p+=n;
                } else if (cmd>=64) {
                    uint32_t color=palette[s->role][*p++];
                    if (end>start) fill(row+start,end-start,color);
                }
                x+=n;
            }
        }
    }
    if (window) {
        SetRect(&dirty,left,top-origin+TB_UI_BODY_Y,right,bottom-origin+TB_UI_BODY_Y);
        InvalidateRect(window,&dirty,FALSE);
    }
}

int tb_folio_draw(uint32_t *view, int old_y, int new_y)
{
    int delta = new_y-old_y;
    int rows = delta < 0 ? -delta : delta;
    int start = 0;
    if (old_y < 0 || rows >= VIEW_H) {
        int y;
        for (y = 0; y < VIEW_H; ++y) {
            uint32_t *row = view + y*TB_UI_WIDTH;
            fill(row, current->left, palette[0][0]);
            fill(row + current->right, TB_UI_WIDTH-current->right, palette[0][0]);
        }
        rows = VIEW_H;
    } else {
        uint32_t *src, *dst;
        size_t count;
        if (!rows) return 0;
        start = delta > 0 ? VIEW_H-rows : 0;
        src = view + (delta > 0 ? rows*TB_UI_WIDTH : 0);
        dst = view + (delta < 0 ? rows*TB_UI_WIDTH : 0);
        count = (size_t)(VIEW_H-rows)*TB_UI_WIDTH;
#ifdef TB_USE_X86_COPY
        tb_x86_move_words(dst, src, count);
#else
        memmove(dst, src, count*sizeof(*dst));
#endif
    }
    draw_rows(view, new_y, new_y+start, new_y+start+rows);
    return rows;
}
