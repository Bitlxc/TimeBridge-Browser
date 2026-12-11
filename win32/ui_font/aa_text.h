/* SPDX-License-Identifier: GPL-3.0-only
 * From TimeBridge-AI, adapted for TimeBridge Browser. See README.md.
 */
/* aa_text.h - software anti-aliased text for the 32bpp back buffer.
 *
 * Win9x GDI has no font smoothing: every glyph comes out as hard 1bpp pixels.
 * This module rasterises each glyph once (4x supersampled through GDI, then
 * box-filtered down to an 8-bit alpha mask) and blends the masks into the
 * shell's own top-down 32bpp DIB with the portable SWAR routine from
 * src/glyph_swar.h. No SSE, no MMX, no ClearType, no extra DLLs.
 *
 * The shell attaches its back buffer; every dr_text* call then goes through
 * here when the DC is the attached one, and silently falls back to DrawText
 * when a glyph cannot be cached (better a hard-edged label than a blank one).
 */
#ifndef AA_TEXT_H
#define AA_TEXT_H

#include <windows.h>
#include <stdint.h>

/* Attach the shell's back buffer (top-down 32bpp DIB section). w/h and pct
 * are the device size and the design->device scale. Pass NULL to detach. */
int aa_prepare(HDC dc);
void aa_attach(HDC dc, void *bits, int w, int h, int pct);
void aa_detach(void);
int  aa_ready(void);

/* One line, pen at logical (x, y) top-left. Returns 1 when it drew. */
int aa_text_at(HDC dc, const char *s, int n, int x, int y, HFONT font,
               COLORREF color);

/* Inside a logical rect, honouring DT_LEFT/CENTER/RIGHT, DT_VCENTER/BOTTOM,
 * DT_SINGLELINE and DT_END_ELLIPSIS. Returns 1 when it drew. */
int aa_text_rect(HDC dc, const char *s, int n, const RECT *rc, HFONT font,
                 COLORREF color, UINT fmt);

/* Blend one 8-bit alpha mask into a 32bpp surface. Exposed so tests can drive
 * the arithmetic without a window; clip may be NULL. */
void aa_blend_mask(void *bits, int bw, int bh, int stride_px,
                   int x, int y, const unsigned char *mask, int w, int h,
                   unsigned int color, const RECT *clip);

int aa_reader_run(uint32_t *pixels, int width, int height, const char *text,
                  int bytes, UINT acp, HFONT font, uint32_t color);
/* colors (optional) indexed by native EDIT offset, not rendered x. */
int aa_reader_inks(uint32_t *pixels,int width,int height,const char *text,int bytes,
                   UINT acp,HFONT font,uint32_t color,const uint32_t *colors,int unicode);
int aa_reader_tabs(uint32_t *pixels,int width,int pitch,int height,const char *text,int bytes,
                   UINT acp,HFONT font,uint32_t color,const uint32_t *colors,int unicode,const int *tabs,int origin,
                   const int *positions);
void aa_forget_fonts(void);
void aa_shutdown(void);

#endif /* AA_TEXT_H */
