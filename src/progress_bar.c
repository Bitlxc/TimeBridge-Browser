#include "progress_bar.h"

#include <limits.h>
#include <string.h>

/* ------------------------------------------------------------------------- */
/* 5x7 glyph data                                                            */
/* ------------------------------------------------------------------------- */

/*
 * Index order is part of the table contract; keep it in sync with
 * g_glyph_index below. Each glyph is 7 rows of 5 bits, bit 4 = leftmost
 * column, rows top to bottom.
 */
static const uint8_t g_glyph_rows[18][TB_PROGRESS_GLYPH_H] = {
    {0x0E, 0x11, 0x13, 0x15, 0x19, 0x11, 0x0E}, /*  0: '0' */
    {0x04, 0x0C, 0x04, 0x04, 0x04, 0x04, 0x0E}, /*  1: '1' */
    {0x0E, 0x11, 0x01, 0x02, 0x04, 0x08, 0x1F}, /*  2: '2' */
    {0x1F, 0x02, 0x04, 0x02, 0x01, 0x11, 0x0E}, /*  3: '3' */
    {0x02, 0x06, 0x0A, 0x12, 0x1F, 0x02, 0x02}, /*  4: '4' */
    {0x1F, 0x10, 0x1E, 0x01, 0x01, 0x11, 0x0E}, /*  5: '5' */
    {0x06, 0x08, 0x10, 0x1E, 0x11, 0x11, 0x0E}, /*  6: '6' */
    {0x1F, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08}, /*  7: '7' */
    {0x0E, 0x11, 0x11, 0x0E, 0x11, 0x11, 0x0E}, /*  8: '8' */
    {0x0E, 0x11, 0x11, 0x0F, 0x01, 0x02, 0x0C}, /*  9: '9' */
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x0C, 0x0C}, /* 10: '.' */
    {0x00, 0x0C, 0x0C, 0x00, 0x0C, 0x0C, 0x00}, /* 11: ':' */
    {0x00, 0x00, 0x0E, 0x10, 0x0E, 0x01, 0x1E}, /* 12: 's' */
    {0x00, 0x00, 0x1A, 0x15, 0x15, 0x15, 0x15}, /* 13: 'm' */
    {0x18, 0x19, 0x02, 0x04, 0x08, 0x13, 0x03}, /* 14: '%' */
    {0x00, 0x00, 0x00, 0x1F, 0x00, 0x00, 0x00}, /* 15: '-' */
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00}, /* 16: ' ' */
    {0x0E, 0x11, 0x01, 0x02, 0x04, 0x00, 0x04}  /* 17: '?' */
};

#define TB_GLYPH_MISSING (-1)

/*
 * Printable ASCII 0x20..0x7F -> glyph index, -1 when unsupported. A flat table
 * keeps the per-byte cost to one bounds check and one load. Every one of the
 * 96 slots is spelled out: an abbreviated table would zero-fill the tail and
 * silently map 'm'/'s' (0x6D/0x73) onto glyph 0 = '0'.
 */
static const int8_t g_glyph_index[96] = {
    /* 0x20 ' ' .. 0x2F */  16,  -1,  -1,  -1,  -1,  14,  -1,  -1,
                           -1,  -1,  -1,  -1,  -1,  15,  10,  -1,
    /* 0x30 '0' .. 0x3F */   0,   1,   2,   3,   4,   5,   6,   7,
                            8,   9,  11,  -1,  -1,  -1,  -1,  17,
    /* 0x40 '@' .. 0x4F */  -1,  -1,  -1,  -1,  -1,  -1,  -1,  -1,
                           -1,  -1,  -1,  -1,  -1,  -1,  -1,  -1,
    /* 0x50 'P' .. 0x5F */  -1,  -1,  -1,  -1,  -1,  -1,  -1,  -1,
                           -1,  -1,  -1,  -1,  -1,  -1,  -1,  -1,
    /* 0x60 '`' .. 0x6F */  -1,  -1,  -1,  -1,  -1,  -1,  -1,  -1,
                           -1,  -1,  -1,  -1,  -1,  13,  -1,  -1,
    /* 0x70 'p' .. 0x7F */  -1,  -1,  -1,  12,  -1,  -1,  -1,  -1,
                           -1,  -1,  -1,  -1,  -1,  -1,  -1,  -1
};

/* ------------------------------------------------------------------------- */
/* Clipping and span primitives                                              */
/* ------------------------------------------------------------------------- */

/*
 * Intersect [*pos, *pos + *len) with [0, limit). Returns 0 when the result is
 * empty, otherwise rewrites both in place. Written to stay correct for
 * INT_MIN inputs and for lengths far larger than the canvas.
 */
static int tb_clip_axis(int *pos, int *len, int limit)
{
    int remaining;

    if (*len <= 0 || limit <= 0) {
        return 0;
    }
    if (*pos < 0) {
        int skip;
        /* *len > 0, so -*len cannot overflow. */
        if (*pos < -*len) {
            return 0; /* entirely left of / above the canvas */
        }
        skip = -*pos; /* safe: *pos >= -*len > INT_MIN */
        *pos = 0;
        *len -= skip;
    }
    if (*pos >= limit || *len <= 0) {
        return 0;
    }
    remaining = limit - *pos; /* both >= 0, *pos < limit: no overflow */
    if (*len > remaining) {
        *len = remaining;
    }
    return 1;
}

/* Fill count pixels with a constant; unrolled 4x, no division, no library. */
static void tb_fill_span(uint32_t *dst, int count, uint32_t color)
{
    int i = 0;

    while (count - i >= 4) {
        dst[i] = color;
        dst[i + 1] = color;
        dst[i + 2] = color;
        dst[i + 3] = color;
        i += 4;
    }
    while (i < count) {
        dst[i] = color;
        ++i;
    }
}

/* ------------------------------------------------------------------------- */
/* Canvas                                                                    */
/* ------------------------------------------------------------------------- */

int tb_canvas_init(TbCanvas *canvas,
                   uint32_t *pixels,
                   int width,
                   int height,
                   int stride)
{
    if (canvas == NULL) {
        return TB_PROGRESS_EINVAL;
    }
    canvas->pixels = NULL;
    canvas->width = 0;
    canvas->height = 0;
    canvas->stride = 0;

    if (pixels == NULL || width <= 0 || height <= 0) {
        return TB_PROGRESS_EINVAL;
    }
    if (width > TB_CANVAS_MAX_DIM || height > TB_CANVAS_MAX_DIM ||
        stride > TB_CANVAS_MAX_DIM) {
        return TB_PROGRESS_EINVAL;
    }
    if (stride < width) {
        return TB_PROGRESS_EINVAL;
    }
    /* Reject shapes whose pixel count cannot be indexed by size_t. */
    if ((size_t)stride > (size_t)-1 / (size_t)height) {
        return TB_PROGRESS_EINVAL;
    }

    canvas->pixels = pixels;
    canvas->width = width;
    canvas->height = height;
    canvas->stride = stride;
    return TB_PROGRESS_OK;
}

void tb_fill_rect(TbCanvas *canvas,
                  int x, int y, int w, int h,
                  uint32_t color)
{
    uint32_t *row;
    int count;

    if (canvas == NULL || canvas->pixels == NULL) {
        return;
    }
    if (w <= 0 || h <= 0) {
        return;
    }
    if (!tb_clip_axis(&x, &w, canvas->width)) {
        return;
    }
    if (!tb_clip_axis(&y, &h, canvas->height)) {
        return;
    }

    row = canvas->pixels + (size_t)y * (size_t)canvas->stride + x;
    for (count = 0; count < h; ++count) {
        tb_fill_span(row, w, color);
        row += canvas->stride;
    }
}

int tb_bar_fill_width(int track_width, uint32_t permille)
{
    uint32_t clamped;

    if (track_width <= 0) {
        return 0;
    }
    clamped = (permille > 1000U) ? 1000U : permille;
    /* Division by the constant 1000 becomes a reciprocal multiply. */
    return (int)(((uint32_t)track_width * clamped + 500U) / 1000U);
}

void tb_draw_bar(TbCanvas *canvas,
                 int x, int y, int w, int h,
                 uint32_t permille,
                 uint32_t track_color,
                 uint32_t fill_color)
{
    int filled;

    if (canvas == NULL || canvas->pixels == NULL || w <= 0 || h <= 0) {
        return;
    }
    tb_fill_rect(canvas, x, y, w, h, track_color);
    filled = tb_bar_fill_width(w, permille);
    if (filled > 0) {
        tb_fill_rect(canvas, x, y, filled, h, fill_color);
    }
}

/* ------------------------------------------------------------------------- */
/* Glyph blitting                                                            */
/* ------------------------------------------------------------------------- */

static void tb_blit_glyph(TbCanvas *canvas,
                          int x, int y, int scale,
                          const uint8_t rows[TB_PROGRESS_GLYPH_H],
                          uint32_t color)
{
    int row;

    if (scale == 1) {
        /* Fast path: one pixel per dot, one pointer bump per row. */
        for (row = 0; row < TB_PROGRESS_GLYPH_H; ++row) {
            unsigned bits = rows[row];
            int py = y + row;
            uint32_t *line;
            int col;

            if (bits == 0U) {
                continue;
            }
            if ((unsigned)py >= (unsigned)canvas->height) {
                continue;
            }
            line = canvas->pixels + (size_t)py * (size_t)canvas->stride;
            for (col = 0; col < TB_PROGRESS_GLYPH_W; ++col) {
                int px = x + col;
                if ((bits & (1U << (TB_PROGRESS_GLYPH_W - 1 - col))) == 0U) {
                    continue;
                }
                if ((unsigned)px >= (unsigned)canvas->width) {
                    continue;
                }
                line[px] = color;
            }
        }
        return;
    }

    /* Scaled path: each dot becomes a scale x scale solid block. */
    for (row = 0; row < TB_PROGRESS_GLYPH_H; ++row) {
        unsigned bits = rows[row];
        int col;

        if (bits == 0U) {
            continue;
        }
        for (col = 0; col < TB_PROGRESS_GLYPH_W; ++col) {
            if ((bits & (1U << (TB_PROGRESS_GLYPH_W - 1 - col))) == 0U) {
                continue;
            }
            tb_fill_rect(canvas,
                         x + col * scale, y + row * scale,
                         scale, scale, color);
        }
    }
}

/* ------------------------------------------------------------------------- */
/* Text                                                                      */
/* ------------------------------------------------------------------------- */

static int tb_glyph_for(unsigned char ch)
{
    if (ch < 0x20U || ch > 0x7FU) {
        return TB_GLYPH_MISSING;
    }
    return (int)g_glyph_index[ch - 0x20U];
}

int tb_text_width(int scale, const char *text, size_t len)
{
    size_t advance;
    size_t total;

    if (text == NULL || scale <= 0 || len == 0) {
        return 0;
    }
    if (scale > TB_PROGRESS_MAX_SCALE) {
        scale = TB_PROGRESS_MAX_SCALE;
    }
    if (len > 65535U) {
        len = 65535U;
    }
    advance = (size_t)TB_PROGRESS_GLYPH_ADVANCE * (size_t)scale;
    total = len * advance - (size_t)scale;
    if (total > (size_t)INT_MAX) {
        return INT_MAX;
    }
    return (int)total;
}

void tb_draw_text(TbCanvas *canvas,
                  int x, int y, int scale,
                  const char *text, size_t len,
                  uint32_t color)
{
    int pen;
    size_t i;

    if (canvas == NULL || canvas->pixels == NULL || text == NULL || len == 0) {
        return;
    }
    if (scale <= 0) {
        return;
    }
    if (scale > TB_PROGRESS_MAX_SCALE) {
        scale = TB_PROGRESS_MAX_SCALE;
    }
    if (len > 65535U) {
        len = 65535U;
    }
    /* Bounding the origin keeps every pen increment inside int range. */
    if (x <= -32768 || x >= 32768 || y <= -32768 || y >= 32768) {
        return;
    }

    pen = x;
    for (i = 0; i < len; ++i) {
        int index;

        if (pen >= canvas->width) {
            break; /* the rest would be entirely right of the canvas */
        }
        index = tb_glyph_for((unsigned char)text[i]);
        if (index != TB_GLYPH_MISSING) {
            tb_blit_glyph(canvas, pen, y, scale,
                          g_glyph_rows[index], color);
        }
        pen += TB_PROGRESS_GLYPH_ADVANCE * scale;
    }
}

/* ------------------------------------------------------------------------- */
/* Formatting                                                                */
/* ------------------------------------------------------------------------- */

/* Decimal digits of value, no leading zeros ("0" for zero). Returns count. */
static size_t tb_put_u32(char *dst, uint32_t value)
{
    char reversed[10];
    size_t n = 0;
    size_t i;

    if (value == 0U) {
        dst[0] = '0';
        return 1;
    }
    while (value != 0U) {
        /* Division by the constant 10 becomes a reciprocal multiply. */
        reversed[n++] = (char)('0' + (int)(value % 10U));
        value /= 10U;
    }
    for (i = 0; i < n; ++i) {
        dst[i] = reversed[n - 1 - i];
    }
    return n;
}

static size_t tb_copy_out(char *dst, size_t cap,
                          const char *src, size_t len)
{
    if (dst == NULL || cap == 0 || cap <= len) {
        return 0;
    }
    memcpy(dst, src, len);
    dst[len] = '\0';
    return len;
}

size_t tb_format_percent(char *dst, size_t cap, uint32_t permille)
{
    char out[8];
    size_t n;
    uint32_t percent;

    if (dst == NULL || cap == 0) {
        return 0;
    }
    if (permille > 1000U) {
        permille = 1000U;
    }
    percent = (permille + 5U) / 10U; /* round to nearest whole percent */
    if (percent > 100U) {
        percent = 100U;
    }
    n = tb_put_u32(out, percent);
    out[n++] = '%';
    return tb_copy_out(dst, cap, out, n);
}

size_t tb_format_eta(char *dst, size_t cap, uint32_t eta_ms)
{
    char out[24];
    size_t n = 0;

    if (dst == NULL || cap == 0) {
        return 0;
    }

    if (eta_ms == TB_ETA_UNKNOWN) {
        out[n++] = '-';
        out[n++] = '-';
    } else if ((eta_ms + 50U) / 100U >= 600U) {
        /* Minute format, also used when rounding pushes 59.96s to 60.0s. */
        uint32_t total_seconds = (eta_ms + 500U) / 1000U;
        uint32_t minutes = total_seconds / 60U;
        uint32_t seconds = total_seconds % 60U;

        n += tb_put_u32(out + n, minutes);
        out[n++] = 'm';
        out[n++] = (char)('0' + (int)(seconds / 10U));
        out[n++] = (char)('0' + (int)(seconds % 10U));
        out[n++] = 's';
    } else {
        uint32_t tenths = (eta_ms + 50U) / 100U; /* round to nearest 0.1s */

        n += tb_put_u32(out + n, tenths / 10U);
        out[n++] = '.';
        out[n++] = (char)('0' + (int)(tenths % 10U));
        out[n++] = 's';
    }
    return tb_copy_out(dst, cap, out, n);
}

void tb_draw_status(TbCanvas *canvas,
                    int x, int y, int scale,
                    uint32_t eta_ms, uint32_t permille,
                    uint32_t color)
{
    char percent[8];
    char eta[24];
    size_t percent_len;
    size_t eta_len;
    int pen;

    if (canvas == NULL || canvas->pixels == NULL) {
        return;
    }
    percent_len = tb_format_percent(percent, sizeof(percent), permille);
    eta_len = tb_format_eta(eta, sizeof(eta), eta_ms);

    pen = x;
    if (percent_len != 0) {
        tb_draw_text(canvas, pen, y, scale, percent, percent_len, color);
        pen += tb_text_width(scale, percent, percent_len) +
               TB_PROGRESS_GLYPH_ADVANCE * scale;
    }
    if (eta_len != 0) {
        tb_draw_text(canvas, pen, y, scale, eta, eta_len, color);
    }
}

/* ------------------------------------------------------------------------- */
/* ETA                                                                       */
/* ------------------------------------------------------------------------- */

void tb_eta_reset(TbEtaState *state)
{
    if (state == NULL) {
        return;
    }
    state->smoothed_ms = 0;
    state->elapsed_ms = 0;
    state->permille = 0;
    state->valid = 0;
}

uint32_t tb_eta_sample(uint32_t elapsed_ms, uint32_t permille)
{
    uint32_t span;
    uint32_t whole;
    uint32_t rest;
    uint32_t result;

    if (permille == 0U) {
        return TB_ETA_UNKNOWN; /* no measurable progress: ETA undefined */
    }
    if (permille >= 1000U) {
        return 0U; /* complete */
    }
    if (elapsed_ms == 0U) {
        return 0U;
    }

    span = 1000U - permille; /* 1..999 */

    /*
     * Split elapsed/permille so every product fits in 32 bits:
     *   round(elapsed * span / permille)
     *     = whole * span + round(rest * span / permille)
     * with rest < permille <= 1000, so rest * span <= 999000.
     * No 64-bit helper, no overflow, and the two divisions run at UI rate.
     */
    whole = elapsed_ms / permille;
    rest = elapsed_ms % permille;

    if (whole > TB_ETA_MAX_MS / span) {
        return TB_ETA_MAX_MS; /* would saturate anyway */
    }
    result = whole * span;
    result += (rest * span + permille / 2U) / permille;
    if (result > TB_ETA_MAX_MS) {
        result = TB_ETA_MAX_MS;
    }
    return result;
}

uint32_t tb_eta_update(TbEtaState *state,
                       uint32_t elapsed_ms,
                       uint32_t permille)
{
    uint32_t sample;

    if (state == NULL) {
        return TB_ETA_UNKNOWN;
    }
    state->elapsed_ms = elapsed_ms;
    state->permille = (permille > 1000U) ? 1000U : permille;

    if (state->permille >= 1000U) {
        /* Finished: pin to zero instead of letting the EMA lag behind. */
        state->smoothed_ms = 0;
        state->valid = 1;
        return 0;
    }

    sample = tb_eta_sample(elapsed_ms, permille);
    if (sample == TB_ETA_UNKNOWN) {
        state->valid = 0;
        state->smoothed_ms = 0;
        return TB_ETA_UNKNOWN;
    }
    if (!state->valid) {
        /* First real sample: adopt it, never decay from an implicit zero. */
        state->smoothed_ms = sample;
        state->valid = 1;
        return sample;
    }

    /*
     * smoothed = (3*previous + sample + 2) / 4, rounded to nearest.
     *
     * A direct 3*previous + sample would overflow near TB_ETA_MAX_MS. Split
     * previous into 4*quotient + remainder so the whole expression stays in
     * 32 bits and stays exact:
     *   (3*p + s + 2) / 4 = 3*q + (3*r + s + 2) / 4,  p = 4*q + r
     * with 3*q <= 1610612733 and 3*r + s + 2 <= 2147483657, whose sum is at
     * most 2147483647: no overflow, no clamp, no 64-bit helper.
     */
    {
        uint32_t previous = state->smoothed_ms;
        uint32_t quotient = previous / 4U;
        uint32_t remainder = previous % 4U;
        uint32_t next = quotient * 3U +
                        (remainder * 3U + sample + 2U) / 4U;

        state->smoothed_ms = next;
        return next;
    }
}

uint32_t tb_eta_update_limited(TbEtaState *state,
                               uint32_t elapsed_ms,
                               uint32_t permille,
                               uint32_t max_rise_ms)
{
    uint32_t previous;
    int was_valid;
    uint32_t result;
    uint32_t cap;

    if (state == NULL) {
        return TB_ETA_UNKNOWN;
    }
    previous = state->smoothed_ms;
    was_valid = state->valid;

    result = tb_eta_update(state, elapsed_ms, permille);
    if (!was_valid || result == TB_ETA_UNKNOWN) {
        return result; /* nothing to limit against yet */
    }
    if (result <= previous) {
        return result; /* decreases are always allowed */
    }

    if (max_rise_ms >= TB_ETA_MAX_MS - previous) {
        cap = TB_ETA_MAX_MS;
    } else {
        cap = previous + max_rise_ms;
    }
    if (result > cap) {
        result = cap;
        state->smoothed_ms = cap;
    }
    return result;
}
