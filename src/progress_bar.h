#ifndef TB_PROGRESS_BAR_H
#define TB_PROGRESS_BAR_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * TimeBridge progress UI: ETA estimation plus direct pixel painting of a thin
 * progress bar and 5x7 bitmap status text.
 *
 * Constraints honoured by this module:
 *   - pure C99, no C++;
 *   - no malloc/free, no hidden allocation, no global mutable state;
 *   - no float/double anywhere;
 *   - no GDI, no USER32, no layout engine access: every routine writes
 *     0xAARRGGBB pixels straight into a caller-owned canvas;
 *   - the pixel hot paths (span fill, glyph blit, bar paint) contain no
 *     division and no per-pixel table indirection.
 *
 * Threading: all functions are reentrant. The only mutable state is the
 * caller-owned TbEtaState; there is no static writable data, so a background
 * re-layout thread may share these routines with the UI thread as long as each
 * canvas region and each TbEtaState has a single owner.
 *
 * ---------------------------------------------------------------------------
 * ROUNDING AND SMOOTHING CONTRACT (normative - tests depend on these rules)
 * ---------------------------------------------------------------------------
 *
 * ETA sample (tb_eta_sample):
 *      remaining = round(elapsed_ms * (1000 - permille) / permille)
 *      Rounding is "half up": permille/2 is added before the division.
 *      permille == 0        -> TB_ETA_UNKNOWN  (no measurable progress yet)
 *      permille >= 1000     -> 0               (complete)
 *      elapsed_ms == 0      -> 0 when permille is valid
 *      The result is saturated at TB_ETA_MAX_MS; it never wraps.
 *
 * EMA smoothing (tb_eta_update):
 *      smoothed = (3 * previous + sample + 2) / 4
 *      i.e. integer round-to-nearest, weighted 3:1 toward history.
 *      A state that has no valid previous value adopts the first sample
 *      unchanged: it never decays from an implicit zero.
 *      permille >= 1000 pins the smoothed value to 0 immediately, because a
 *      finished job must never keep showing a lingering estimate.
 *      A sample of TB_ETA_UNKNOWN invalidates the state (valid == 0).
 *
 * Rise limit (tb_eta_update_limited):
 *      The smoothed value may increase by at most max_rise_ms per update.
 *      Decreases are never limited (a page that suddenly speeds up must be
 *      allowed to report a smaller ETA). previous + max_rise saturates at
 *      TB_ETA_MAX_MS instead of wrapping.
 *
 * Bar fill (tb_bar_fill_width):
 *      filled = round(track_width * permille / 1000), clamped to
 *      [0, track_width]; permille > 1000 is treated as 1000.
 *
 * Text:
 *      Fixed 5x7 glyphs, horizontal advance 6*scale pixels, scale 1..512.
 *      Bytes without a glyph still advance but paint nothing, so a partially
 *      supported string keeps a stable width.
 *      ETA below 60 s shows tenths rounded half up ("3.2s"); at or above 60 s
 *      it shows minutes and whole seconds rounded to nearest ("1m23s").
 *      TB_ETA_UNKNOWN renders as "--". Percent renders as
 *      round(permille/10) clamped to 100 ("62%", "100%").
 * ---------------------------------------------------------------------------
 */

/* ------------------------------------------------------------------------- */
/* Canvas                                                                    */
/* ------------------------------------------------------------------------- */

/*
 * A caller-owned top-down pixel buffer. pixels[0] is the top-left pixel,
 * row r starts at pixels + r*stride. stride is in pixels (not bytes) and may
 * exceed width; the pixels in [width, stride) of every row are never touched.
 */
typedef struct TbCanvas {
    uint32_t *pixels;
    int width;   /* writable/visible width in pixels, > 0 */
    int height;  /* visible height in pixels, > 0 */
    int stride;  /* pixels per row, >= width */
} TbCanvas;

enum TbProgressStatus {
    TB_PROGRESS_OK = 0,
    TB_PROGRESS_EINVAL = -1
};

/*
 * Upper bound accepted for width/height/stride. It keeps every internal
 * product inside 32 bits even on a 32-bit size_t build (32768*32768 = 2^30),
 * so an absurd shape is rejected instead of wrapping. It is far above the
 * 1024x768 target screen.
 */
#define TB_CANVAS_MAX_DIM 32768

/* Suggested colors; the caller may pass any 0xAARRGGBB value instead. */
#define TB_PROGRESS_TRACK_COLOR UINT32_C(0xFFE4E4E4)
#define TB_PROGRESS_FILL_COLOR  UINT32_C(0xFF2F6FB5)
#define TB_PROGRESS_TEXT_COLOR  UINT32_C(0xFF202020)

/*
 * Bind a canvas. Invalid arguments return TB_PROGRESS_EINVAL and leave the
 * struct zeroed. Dimensions above TB_CANVAS_MAX_DIM are rejected.
 */
int tb_canvas_init(TbCanvas *canvas,
                   uint32_t *pixels,
                   int width,
                   int height,
                   int stride);

/* Intersect w/h rectangles with the canvas and paint them. Safe on garbage
 * coordinates; nothing is written outside [0,width) x [0,height). */
void tb_fill_rect(TbCanvas *canvas,
                  int x, int y, int w, int h,
                  uint32_t color);

/* Round(track_width * permille / 1000) clamped to [0, track_width]. */
int tb_bar_fill_width(int track_width, uint32_t permille);

/* Paint track, then the filled portion. permille > 1000 means complete. */
void tb_draw_bar(TbCanvas *canvas,
                 int x, int y, int w, int h,
                 uint32_t permille,
                 uint32_t track_color,
                 uint32_t fill_color);

/* ------------------------------------------------------------------------- */
/* ETA                                                                       */
/* ------------------------------------------------------------------------- */

#define TB_ETA_UNKNOWN UINT32_C(0xFFFFFFFF)
#define TB_ETA_MAX_MS  UINT32_C(0x7FFFFFFF)
#define TB_ETA_RISE_LIMIT_DEFAULT UINT32_C(250)

typedef struct TbEtaState {
    uint32_t smoothed_ms; /* last smoothed ETA; 0 when invalid */
    uint32_t elapsed_ms;  /* most recent elapsed input, for the caller/status */
    uint32_t permille;    /* most recent progress input, clamped to 1000 */
    int valid;            /* 0 until a real sample has been seen */
} TbEtaState;

void tb_eta_reset(TbEtaState *state);

/* Raw, unsmoothed estimate. See the rounding contract above. */
uint32_t tb_eta_sample(uint32_t elapsed_ms, uint32_t permille);

/* Smoothed estimate; returns the new smoothed value or TB_ETA_UNKNOWN. */
uint32_t tb_eta_update(TbEtaState *state,
                       uint32_t elapsed_ms,
                       uint32_t permille);

/* Same as tb_eta_update, then caps any per-update increase at max_rise_ms. */
uint32_t tb_eta_update_limited(TbEtaState *state,
                               uint32_t elapsed_ms,
                               uint32_t permille,
                               uint32_t max_rise_ms);

/* ------------------------------------------------------------------------- */
/* Text                                                                      */
/* ------------------------------------------------------------------------- */

#define TB_PROGRESS_GLYPH_W 5
#define TB_PROGRESS_GLYPH_H 7
#define TB_PROGRESS_GLYPH_ADVANCE 6
#define TB_PROGRESS_MAX_SCALE 512

/*
 * Width in pixels of the first len glyphs: len*6*scale - scale (no trailing
 * gap). Returns 0 for empty/invalid input and saturates at INT_MAX.
 */
int tb_text_width(int scale, const char *text, size_t len);

/* Paint the first len bytes; bytes outside 0x20..0x7E advance but draw
 * nothing. Coordinates may be off-canvas; clipping is automatic. */
void tb_draw_text(TbCanvas *canvas,
                  int x, int y, int scale,
                  const char *text, size_t len,
                  uint32_t color);

/* Write a NUL-terminated string; returns its length, or 0 if it does not fit
 * (cap must leave room for the terminator). Never writes past cap. */
size_t tb_format_eta(char *dst, size_t cap, uint32_t eta_ms);
size_t tb_format_percent(char *dst, size_t cap, uint32_t permille);

/* Convenience: "<pct>%  <eta>" at (x, y), one glyph advance between fields.
 * Example: "62%  3.2s", "0%  --", "100%  0.0s". */
void tb_draw_status(TbCanvas *canvas,
                    int x, int y, int scale,
                    uint32_t eta_ms, uint32_t permille,
                    uint32_t color);

#ifdef __cplusplus
}
#endif

#endif /* TB_PROGRESS_BAR_H */
