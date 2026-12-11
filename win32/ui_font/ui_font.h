/* SPDX-License-Identifier: GPL-3.0-only
 * From TimeBridge-AI, adapted for TimeBridge Browser. See README.md.
 */
#ifndef UI_FONT_H
#define UI_FONT_H

/* Registers the font carried inside the executable (if the build embedded
 * one) with GDI.  Returns 1 when a face became available. */
int ui_font_embed_init(void);

/* The family name to pass to CreateFont, or NULL to use the system face. */
const char *ui_font_face(void);

/* Removes the temporary font file again.  Safe to call when nothing was
 * embedded. */
void ui_font_embed_shutdown(void);

#endif
