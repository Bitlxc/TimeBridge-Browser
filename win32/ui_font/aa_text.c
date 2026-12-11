/* SPDX-License-Identifier: GPL-3.0-only
 * From TimeBridge-AI, adapted for TimeBridge Browser. See README.md.
 */
/* aa_text.c - glyph cache + SWAR blending for anti-aliased text.
 *
 * Layout: the shell paints into a top-down 32bpp DIB section, so we own the
 * pixels. Every glyph is rasterised once through GDI at AA_SS times the target
 * size (NONANTIALIASED, black on white), box-filtered down to an 8-bit alpha
 * mask and kept in a fixed arena. Drawing is then a run of masked blends with
 * the shared SWAR scanline routine: two 16-bit lanes, no SSE, no
 * divides, no per-pixel GDI call.
 *
 * Everything degrades to the caller's DrawText path when memory runs out or a
 * glyph cannot be read back, so a full cache costs sharpness, never text.
 */
#include "aa_text.h"

#include "../../src/glyph_swar.h"
#include <string.h>

#define AA_SS           4
#define AA_MAX_FONTS    48
#define AA_MAX_GLYPHS   2400
#define AA_HASH         4096
#define AA_ARENA_BYTES  (256 * 1024)
#define AA_MAX_RUN      512
/* Room for a 64 px line at 4x with an 8 px border on each side. */
#define AA_SCRATCH      272

typedef struct {
    HFONT design;               /* design-sized handle the caller passes in   */
    HFONT dev;                  /* device-sized twin, used for metrics        */
    HFONT oversampled;
    int   pct;
    int   ascent;
    int   line_h;
    int   dbcs;                 /* charset wants 2-byte glyph codes         */
} AA_FONT;

typedef struct {
    unsigned short font;        /* index into g_fonts                         */
    uint32_t cp;                /* packed bytes of one GDI character */
    short w, h;                 /* mask size in device pixels                 */
    short ox, oy;               /* mask offset from the pen position          */
    short adv;                  /* advance width in device pixels             */
    unsigned char *mask;
} AA_GLYPH;

static HDC      g_dc = NULL;
static unsigned char *g_bits = NULL;
static int      g_bw = 0;
static int      g_bh = 0;
static int      g_pct = 100;

static AA_FONT  g_fonts[AA_MAX_FONTS];
static int      g_font_n = 0;

static AA_GLYPH g_glyphs[AA_MAX_GLYPHS];
static int      g_glyph_n = 0;

static unsigned short g_hash[AA_HASH];

static unsigned char g_arena[AA_ARENA_BYTES];
static int      g_arena_used = 0;

/* Set when the cache can no longer take a glyph: every later run then falls
 * back to GDI instead of silently drawing gaps.  Cleared by
 * aa_forget_fonts(), which runs whenever the caller rebuilds its fonts. */
static int      g_degraded = 0;

static HDC      g_ss_dc = NULL;
static HBITMAP  g_ss_bitmap;
static HGDIOBJ  g_ss_old;
static uint32_t *g_ss_pixels;

void aa_blend_mask(void *bits, int bw, int bh, int stride_px,
                   int x, int y, const unsigned char *mask, int w, int h,
                   unsigned int color, const RECT *clip)
{
    int row;
    unsigned char *base = (unsigned char *)bits;
    int cx0 = x, cy0 = y, cx1 = x + w, cy1 = y + h;

    if (!bits || !mask || w <= 0 || h <= 0 || stride_px <= 0)
        return;
    if (clip) {
        if (cx0 < clip->left) cx0 = clip->left;
        if (cy0 < clip->top) cy0 = clip->top;
        if (cx1 > clip->right) cx1 = clip->right;
        if (cy1 > clip->bottom) cy1 = clip->bottom;
    }
    if (cx0 < 0) cx0 = 0;
    if (cy0 < 0) cy0 = 0;
    if (cx1 > bw) cx1 = bw;
    if (cy1 > bh) cy1 = bh;
    if (cx0 >= cx1 || cy0 >= cy1)
        return;

    for (row = cy0; row < cy1; row++) {
        uint32_t *dst = (uint32_t *)base +
                        (size_t)row * (size_t)stride_px + cx0;
        const unsigned char *a = mask + (row - y) * w + (cx0 - x);
        tb_blend_scanline(dst, a, cx1 - cx0, color);
    }
}

/* ====================================================================== */
/* target / scaling helpers                                               */
/* ====================================================================== */

void aa_attach(HDC dc, void *bits, int w, int h, int pct)
{
    g_dc = dc;
    g_bits = (unsigned char *)bits;
    g_bw = w;
    g_bh = h;
    g_pct = (pct > 0) ? pct : 100;
}

void aa_detach(void)
{
    g_dc = NULL;
    g_bits = NULL;
    g_bw = 0;
    g_bh = 0;
}

int aa_ready(void)
{
    return g_bits != NULL && g_dc != NULL && g_bw > 0 && g_bh > 0;
}

void aa_forget_fonts(void)
{
    int i;

    for (i = 0; i < g_font_n; i++) {
        if (g_fonts[i].dev)
            DeleteObject(g_fonts[i].dev);
        if (g_fonts[i].oversampled)
            DeleteObject(g_fonts[i].oversampled);
        g_fonts[i].oversampled = NULL;
        g_fonts[i].dev = NULL;
        g_fonts[i].design = NULL;
    }
    g_font_n = 0;
    for (i = 0; i < AA_HASH; i++)
        g_hash[i] = 0;
    g_glyph_n = 0;
    g_arena_used = 0;
    g_degraded = 0;
}

void aa_shutdown(void)
{
    aa_forget_fonts();
    if (g_ss_dc && g_ss_old) {
        SelectObject(g_ss_dc, g_ss_old);
    }
    if (g_ss_bitmap) {
        DeleteObject(g_ss_bitmap);
    }
    if (g_ss_dc) {
        DeleteDC(g_ss_dc);
    }
    g_ss_bitmap = NULL;
    g_ss_old = NULL;
    g_ss_pixels = NULL;
    g_ss_dc = NULL;
    aa_detach();
}

/* design -> device, same rounding as ui_dev_pct() */
static int aa_l2d(int v)
{
    if (g_pct == 100)
        return v;
    if (v >= 0)
        return (v * g_pct + 50) / 100;
    return -((-v * g_pct + 50) / 100);
}

static int aa_floor_div(int v, int m)
{
    return (v >= 0) ? (v / m) : -(((-v) + m - 1) / m);
}

static int aa_ceil_div(int v, int m)
{
    return (v >= 0) ? ((v + m - 1) / m) : -((-v) / m);
}

/* Device-space clip of the DC, so direct pixel writes still honour the
 * IntersectClipRect() the paint functions set up. */
static int aa_clip_dev(HDC dc, RECT *out)
{
    RECT c;

    if (!GetClipBox(dc, &c))
        return 0;
    if (c.right <= c.left || c.bottom <= c.top)
        return 0;
    out->left = aa_floor_div(c.left * g_pct, 100);
    out->top = aa_floor_div(c.top * g_pct, 100);
    out->right = aa_ceil_div(c.right * g_pct, 100);
    out->bottom = aa_ceil_div(c.bottom * g_pct, 100);
    return 1;
}

/* ====================================================================== */
/* font table                                                             */
/* ====================================================================== */

static AA_FONT *aa_font(HFONT design)
{
    int i;
    AA_FONT *fe;
    LOGFONTA lf;
    TEXTMETRICA tm;
    HGDIOBJ old;

    if (!design)
        return NULL;
    for (i = 0; i < g_font_n; i++) {
        if (g_fonts[i].design == design)
            return &g_fonts[i];
    }
    if (g_font_n >= AA_MAX_FONTS)
        return NULL;
    if (!GetObjectA(design, sizeof(lf), &lf))
        return NULL;

    lf.lfHeight = aa_l2d(lf.lfHeight);
    if (lf.lfWidth)
        lf.lfWidth = aa_l2d(lf.lfWidth);
    if (lf.lfHeight == 0)
        return NULL;
    /* Supersampling does the smoothing; ask GDI for hard pixels so the
     * down-filter sees coverage and not an already-filtered edge. */
    lf.lfQuality = NONANTIALIASED_QUALITY;

    fe = &g_fonts[g_font_n];
    fe->design = design;
    fe->dev = CreateFontIndirectA(&lf);
    if (!fe->dev) {
        fe->design = NULL;
        return NULL;
    }
    fe->pct = g_pct;
    old = SelectObject(g_ss_dc, fe->dev);
    if (!old || old == HGDI_ERROR) {
        DeleteObject(fe->dev);
        fe->design = NULL;
        return NULL;
    }
    tm.tmHeight = lf.lfHeight;
    if (!GetTextMetricsA(g_ss_dc, &tm)) {
        tm.tmAscent = -lf.lfHeight * 3 / 4;
        tm.tmHeight = -lf.lfHeight;
    }
    fe->ascent = tm.tmAscent;
    fe->line_h = tm.tmHeight;
    /* Trust the font, not GetACP(): a UTF-8 ANSI code page still gets GBK
     * bytes for the built-in Chinese strings. */
    fe->dbcs = (GetTextCharset(g_ss_dc) == GB2312_CHARSET) ? 1 :
               (IsDBCSLeadByte(0x81) ? 1 : 0);
    SelectObject(g_ss_dc, old);
    lf.lfHeight = (lf.lfHeight < 0 ? lf.lfHeight : -lf.lfHeight) * AA_SS;
    lf.lfWidth *= AA_SS;
    fe->oversampled = CreateFontIndirectA(&lf);
    if (!fe->oversampled) {
        DeleteObject(fe->dev);
        fe->design = NULL;
        return NULL;
    }
    g_font_n++;
    return fe;
}

/* ====================================================================== */
/* glyph rasteriser                                                       */
/* ====================================================================== */

/* Read a glyph back from a 4x GDI raster into an 8-bit alpha mask. */
/* Allocate one fixed GDI surface at startup and reuse it on every miss. */
int aa_prepare(HDC dc)
{
    BITMAPINFO bi;
    void *bits = NULL;
    g_ss_dc = CreateCompatibleDC(dc);
    if (!g_ss_dc) {
        return 0;
    }
    memset(&bi, 0, sizeof(bi));
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = AA_SCRATCH;
    bi.bmiHeader.biHeight = -AA_SCRATCH;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    g_ss_bitmap = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, NULL, 0);
    if (!g_ss_bitmap || !bits) {
        aa_shutdown();
        return 0;
    }
    g_ss_old = SelectObject(g_ss_dc, g_ss_bitmap);
    if (!g_ss_old || g_ss_old == HGDI_ERROR) {
        g_ss_old = NULL;
        aa_shutdown();
        return 0;
    }
    g_ss_pixels = (uint32_t *)bits;
    return 1;
}

static int aa_rasterise(AA_FONT *fe, uint32_t cp, AA_GLYPH *g)
{
    char bytes[4];
    int n = 0;
    SIZE sz4;
    TEXTMETRICA tm4;
    int w4, h4, x, y, minx, miny, maxx, maxy, adv;
    int gw, gh;
    int ok = 1;
    const uint32_t *px = g_ss_pixels;
    HGDIOBJ old_font;

    uint32_t packed = cp;
    do { ++n; packed >>= 8; } while (packed);
    for (int i = 0; i < n; ++i)
        bytes[n - i - 1] = (char)(cp >> (i * 8));
    g->font = (unsigned short)(fe - g_fonts);
    g->cp = cp;
    g->mask = NULL;
    g->w = 0;
    g->h = 0;
    g->ox = 0;
    g->oy = 0;

    /* advance from the device font: this is what the layout already uses */
    {
        HGDIOBJ o = SelectObject(g_ss_dc, fe->dev);
        sz4.cx = 0;
        sz4.cy = 0;
        if (!GetTextExtentPoint32A(g_ss_dc, bytes, n, &sz4))
            sz4.cx = 0;
        SelectObject(g_ss_dc, o);
    }
    adv = (int)sz4.cx;
    if (adv <= 0)
        adv = 1;
    g->adv = (short)adv;

    old_font = SelectObject(g_ss_dc, fe->oversampled);
    if (!old_font || old_font == HGDI_ERROR) {
        return 0;
    }
    SetBkMode(g_ss_dc, TRANSPARENT);
    SetTextColor(g_ss_dc, RGB(0, 0, 0));
    SetTextAlign(g_ss_dc, TA_LEFT | TA_TOP);
    sz4.cx = 0;
    sz4.cy = 0;
    GetTextExtentPoint32A(g_ss_dc, bytes, n, &sz4);
    tm4.tmHeight = fe->line_h * AA_SS;
    GetTextMetricsA(g_ss_dc, &tm4);

    w4 = (int)sz4.cx + 16;
    h4 = (int)tm4.tmHeight + 16;
    if (w4 < 8)
        w4 = 8;
    if (h4 < 8)
        h4 = 8;
    if (w4 > AA_SCRATCH || h4 > AA_SCRATCH) {
        SelectObject(g_ss_dc, old_font);
        return 0;
    }
    for (y = 0; y < h4; y++) {
        for (x = 0; x < w4; x++) {
            g_ss_pixels[y * AA_SCRATCH + x] = UINT32_C(0x00FFFFFF);
        }
    }
    if (!TextOutA(g_ss_dc, 8, 8, bytes, n)) {
        SelectObject(g_ss_dc, old_font);
        return 0;
    }
    GdiFlush();
    minx = w4;
    miny = h4;
    maxx = -1;
    maxy = -1;
    for (y = 0; y < h4; y++) {
        for (x = 0; x < w4; x++) {
            unsigned int v = px[y * AA_SCRATCH + x];
            unsigned int r = (v >> 16) & 0xFFu;

            if (r < 250u) {
                if (x < minx) minx = x;
                if (y < miny) miny = y;
                if (x > maxx) maxx = x;
                if (y > maxy) maxy = y;
            }
        }
    }

    if (maxx < minx || maxy < miny) {
        /* no ink (space, tab): nothing to store, the advance is the glyph */
        gw = 0;
        gh = 0;
    } else {
        gw = (maxx - minx + 1 + AA_SS - 1) / AA_SS;
        gh = (maxy - miny + 1 + AA_SS - 1) / AA_SS;
        if (gw <= 0 || gh <= 0)
            gw = gh = 0;
        else if (gw > 128 || gh > 128)
            ok = 0;             /* absurd size: let GDI draw this run */
    }

    if (gw > 0 && gh > 0) {
        /* The glyph's position relative to the pen: the 4x draw puts the ink
         * at the same offset, divided by AA_SS. */
        g->ox = (short)aa_floor_div(minx - 8, AA_SS);
        g->oy = (short)aa_floor_div(miny - 8, AA_SS);
        g->w = (short)gw;
        g->h = (short)gh;

        if (g_arena_used + gw * gh <= AA_ARENA_BYTES) {
            int gy, gx;
            unsigned char *m;

            g->mask = g_arena + g_arena_used;
            g_arena_used += gw * gh;
            m = g->mask;

            for (gy = 0; gy < gh; gy++) {
                for (gx = 0; gx < gw; gx++) {
                    unsigned int sum = 0;
                    int sy, sx;

                    for (sy = 0; sy < AA_SS; sy++) {
                        int yy = miny + gy * AA_SS + sy;

                        if (yy > maxy || yy >= h4)
                            break;
                        for (sx = 0; sx < AA_SS; sx++) {
                            int xx = minx + gx * AA_SS + sx;
                            unsigned int v;

                            if (xx > maxx || xx >= w4)
                                break;
                            v = px[yy * AA_SCRATCH + xx];
                            sum += 255u - ((v >> 16) & 0xFFu);
                        }
                    }
                    *m++ = (unsigned char)(sum / (AA_SS * AA_SS));
                }
            }
        } else {
            /* No room in the arena: draw this run with GDI instead, and
             * stop trying for the rest of the session. */
            g->w = 0;
            g->h = 0;
            g->mask = NULL;
            g_degraded = 1;
            ok = 0;
        }
    }

    /* Keep the DIB selected until the mask has been sampled: px points
     * straight into its pixels, and deleting it first frees them. */
    SelectObject(g_ss_dc, old_font);
    return ok;
}

static unsigned int aa_hash_key(AA_FONT *fe, uint32_t cp)
{
    unsigned int h = (unsigned int)(fe - g_fonts) * 2654435761u + cp * 40503u;

    return (h >> 8) & (AA_HASH - 1);
}

static AA_GLYPH *aa_lookup(AA_FONT *fe, uint32_t cp, int reader)
{
    unsigned int slot = aa_hash_key(fe, cp);
    unsigned int probe = 0;
    AA_GLYPH *g;

    while (probe < AA_HASH) {
        unsigned int at = (slot + probe) & (AA_HASH - 1);
        unsigned short n = g_hash[at];

        if (n == 0)
            break;
        g = &g_glyphs[n - 1];
        if (g->cp == cp && g->font == (unsigned short)(fe - g_fonts))
            return g;
        probe++;
    }
    /* Leave capacity for chrome when an article contains many unique glyphs. */
    if (reader && (g_arena_used >= AA_ARENA_BYTES * 3 / 4 || g_glyph_n >= AA_MAX_GLYPHS * 3 / 4))
        return NULL;
    if (g_glyph_n >= AA_MAX_GLYPHS) {
        g_degraded = 1;
        return NULL;
    }
    g = &g_glyphs[g_glyph_n];
    if (!aa_rasterise(fe, cp, g)) {
        memset(&g_glyphs[g_glyph_n], 0, sizeof(AA_GLYPH));
        return NULL;
    }
    g_glyph_n++;
    g_hash[(slot + probe) & (AA_HASH - 1)] = (unsigned short)g_glyph_n;
    return g;
}

/* ====================================================================== */
/* drawing                                                                */
/* ====================================================================== */

static int aa_decode(AA_FONT *fe, const char *s, int n, int *i)
{
    unsigned char c = (unsigned char)s[*i];

    if (fe->dbcs && c >= 0x81 && c <= 0xFE && *i + 1 < n) {
        int cp = (c << 8) | (unsigned char)s[*i + 1];

        *i += 2;
        return cp;
    }
    *i += 1;
    return c;
}

static int aa_ok(HDC dc)
{
    return !g_degraded && aa_ready() && dc != NULL && dc == g_dc;
}

static void aa_draw_glyphs(int x, int y, AA_GLYPH **list,
                           int count, int *adv, unsigned int color,
                           const RECT *clip)
{
    int i, pen = x;

    for (i = 0; i < count; i++) {
        AA_GLYPH *g = list[i];

        if (g && g->mask && g->w > 0) {
            aa_blend_mask(g_bits, g_bw, g_bh, g_bw, pen + g->ox, y + g->oy,
                          g->mask, g->w, g->h, color, clip);
        }
        pen += adv[i];
    }
}

/* Draw one native EDIT line to an independent fixed-size strip. A failed
 * run is discarded by the caller, leaving the original native pixels. */
int aa_reader_run(uint32_t *pixels, int width, int height, const char *text,
                  int bytes, UINT acp, HFONT font, uint32_t color)
{
    return aa_reader_inks(pixels,width,height,text,bytes,acp,font,color,NULL,0);
}
int aa_reader_inks(uint32_t *pixels,int width,int height,const char *text,int bytes,
                   UINT acp,HFONT font,uint32_t color,const uint32_t *colors,int unicode)
{
    return aa_reader_tabs(pixels,width,width,height,text,bytes,acp,font,color,colors,unicode,NULL,0,NULL);
}
int aa_reader_tabs(uint32_t *pixels,int width,int pitch,int height,const char *text,int bytes,
                   UINT acp,HFONT font,uint32_t color,const uint32_t *colors,int unicode,const int *tabs,int origin,
                   const int *positions)
{
    AA_FONT *fe;
    int pen = origin, units=0;
    if (!g_ss_pixels || !aa_ready() || !font || !(fe = aa_font(font))) return 0;
    for (int i = 0; i < bytes;) {
        int offset=i;
        unsigned char first = (unsigned char)text[i++];
        uint32_t cp = first;
        int extra = 0;
        AA_GLYPH *glyph;
        if(first=='\t' && tabs){pen=tabs[offset];++units;continue;}
        if (first < 32) return 0; /* EDIT expands tabs using its tab stops. */
        if (acp == CP_UTF8 && first >= 128) {
            if (first < 0xc2 || first > 0xf4) return 0;
            extra = first < 0xe0 ? 1 : first < 0xf0 ? 2 : 3;
        } else if (first >= 128 && IsDBCSLeadByteEx(acp, first)) extra = 1;
        if (extra > bytes - i) return 0;
        while (extra--) cp = (cp << 8) | (unsigned char)text[i++];
        glyph = aa_lookup(fe, cp, 1);
        if (!glyph) return 0;
        if(positions)pen=positions[unicode?units:offset];
        if ((!colors || colors[unicode?units:offset]!=UINT32_MAX) && glyph->mask)
            aa_blend_mask(pixels, width, height, pitch, pen + glyph->ox, glyph->oy,
                          glyph->mask, glyph->w, glyph->h, colors?colors[unicode?units:offset]:color, NULL);
        units+=first>=0xf0?2:1;
        pen += glyph->adv;
    }
    return 1;
}

int aa_text_at(HDC dc, const char *s, int n, int x, int y, HFONT font,
               COLORREF color)
{
    AA_FONT *fe;
    AA_GLYPH *list[AA_MAX_RUN];
    int adv[AA_MAX_RUN];
    int i = 0, count = 0;
    RECT clip;
    unsigned int col;

    if (!g_ss_pixels || !aa_ok(dc) || !s || !font)
        return 0;
    if (n < 0)
        n = (int)strlen(s);
    if (n <= 0)
        return 1;
    fe = aa_font(font);
    if (!fe || !aa_clip_dev(dc, &clip))
        return 0;

    while (i < n && count < AA_MAX_RUN) {
        unsigned short cp = (unsigned short)aa_decode(fe, s, n, &i);
        AA_GLYPH *g = aa_lookup(fe, cp, 0);

        if (!g)
            return 0;                    /* let GDI render the whole run */
        list[count] = g;
        adv[count] = g->adv;
        count++;
    }
    if (i < n)
        return 0;

    col = ((unsigned int)GetRValue(color) << 16) |
          ((unsigned int)GetGValue(color) << 8) |
          (unsigned int)GetBValue(color);
    GdiFlush();
    aa_draw_glyphs(aa_l2d(x), aa_l2d(y), list, count, adv, col, &clip);
    return 1;
}

int aa_text_rect(HDC dc, const char *s, int n, const RECT *rc, HFONT font,
                 COLORREF color, UINT fmt)
{
    AA_FONT *fe;
    AA_GLYPH *list[AA_MAX_RUN];
    int adv[AA_MAX_RUN];
    int i = 0, count = 0, total = 0, used = 0;
    int x, y, avail;
    RECT clip, box;
    unsigned int col;
    AA_GLYPH *dots[3];
    int dot_adv[3], dot_w = 0, dots_n = 0;

    if (!g_ss_pixels || !aa_ok(dc) || !s || !rc || !font)
        return 0;
    if (n < 0)
        n = (int)strlen(s);
    if (n <= 0)
        return 1;
    fe = aa_font(font);
    if (!fe || !aa_clip_dev(dc, &clip))
        return 0;

    box.left = aa_l2d(rc->left);
    box.top = aa_l2d(rc->top);
    box.right = aa_l2d(rc->right);
    box.bottom = aa_l2d(rc->bottom);
    avail = box.right - box.left;
    if (clip.left < box.left) clip.left = box.left;
    if (clip.top < box.top) clip.top = box.top;
    if (clip.right > box.right) clip.right = box.right;
    if (clip.bottom > box.bottom) clip.bottom = box.bottom;
    if (clip.left >= clip.right || clip.top >= clip.bottom) return 1;

    while (i < n && count < AA_MAX_RUN) {
        int next = i;
        unsigned short cp = (unsigned short)aa_decode(fe, s, n, &next);
        AA_GLYPH *g = aa_lookup(fe, cp, 0);

        if (!g)
            return 0;
        if ((fmt & DT_END_ELLIPSIS) && total + g->adv > avail)
            break;
        i = next;
        list[count] = g;
        adv[count] = g->adv;
        total += g->adv;
        count++;
    }
    used = i;
    if (!(fmt & DT_END_ELLIPSIS) && used < n)
        return 0;               /* run truncated: GDI draws the whole line */

    if ((fmt & DT_END_ELLIPSIS) && used < n) {
        /* cut back and append "..." so the string still says something */
        int k = 0;
        AA_GLYPH *dl;
        int da;

        for (k = 0; k < 3; k++) {
            dl = aa_lookup(fe, (unsigned short)'.', 0);
            if (!dl)
                break;
            dots[k] = dl;
            da = dl->adv;
            dot_adv[k] = da;
            dot_w += da;
            dots_n++;
        }
        if (dots_n == 3 && dot_w <= avail) {
            while (count > 0 && (total + dot_w > avail ||
                                 count > AA_MAX_RUN - dots_n)) {
                count--;
                total -= adv[count];
            }
        } else {
            dots_n = 0;
        }
        for (k = 0; k < dots_n; k++) {
            list[count] = dots[k];
            adv[count] = dot_adv[k];
            total += dot_adv[k];
            count++;
        }
    }
    y = box.top;
    if (fmt & DT_VCENTER)
        y = box.top + (box.bottom - box.top - fe->line_h) / 2;
    else if (fmt & DT_BOTTOM)
        y = box.bottom - fe->line_h;

    x = box.left;
    if (fmt & DT_CENTER)
        x = box.left + (avail - total) / 2;
    else if (fmt & DT_RIGHT)
        x = box.right - total;

    col = ((unsigned int)GetRValue(color) << 16) |
          ((unsigned int)GetGValue(color) << 8) |
          (unsigned int)GetBValue(color);
    GdiFlush();
    aa_draw_glyphs(x, y, list, count, adv, col, &clip);
    return 1;
}
