/* Text: the launcher's three built-in faces (launcher/fonts, SIL OFL),
 * read with stb_truetype, and a glyph cache keyed by face, code point and
 * pixel size. Sizes and positions are layout units; y is the baseline. */
#ifndef UI_FONT_H
#define UI_FONT_H

#include "ui_draw.h"

enum { UI_REGULAR, UI_BOLD, UI_DISPLAY, UI_NFACES };

int ui_font_init(void);
/* Drop every cached glyph (after the canvas scale changes). */
void ui_font_flush(void);

float ui_text_width(UiCanvas *c, int face, float size, const char *s);
float ui_text_width_tracked(UiCanvas *c, int face, float size, float track, const char *s);
float ui_font_ascent(UiCanvas *c, int face, float size);
/* GDL_UI_TEXTLOG=<file>: every string drawn goes to the file, a line each
 * ("text <string>"), and ui_text_log_page marks where a page starts
 * ("page <name>"): the screen tour's check of the start screen's pages
 * (docs/screen-tour.md). Off unless set. */
void ui_text_log_page(const char *name);
/* Draws s; returns the x it ended at. */
float ui_text(UiCanvas *c, int face, float size, float x, float y, uint32_t color, const char *s);
float ui_text_tracked(UiCanvas *c, int face, float size, float track, float x, float y, uint32_t color,
                      const char *s);
/* Word wrap within w at line height lh; returns the height used. */
float ui_text_wrap(UiCanvas *c, int face, float size, float x, float y, float w, float lh, uint32_t color,
                   const char *s);
/* s cut to fit w with "..." at the end (fit_end) or in the middle
 * (fit_mid, for paths), UTF-8 safe, into out. */
const char *ui_fit_end(UiCanvas *c, int face, float size, float w, const char *s, char *out, int outsz);
const char *ui_fit_mid(UiCanvas *c, int face, float size, float w, const char *s, char *out, int outsz);
/* s centred in a box, vertically by the ascent. */
void ui_center_text(UiCanvas *c, int face, float size, float x, float y, float w, float h, uint32_t color,
                    const char *s);

#endif
