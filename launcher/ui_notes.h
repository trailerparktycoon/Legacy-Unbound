/* A release's notes (gdl_release_notes's lines) drawn in a box: headings
 * in bold, list items hung from their marker, **bold** runs, wrapped to
 * the box and scrolled. The launcher's update dialog and the start
 * screen's update page (ui_net.c) both use it. */
#ifndef UI_NOTES_H
#define UI_NOTES_H

#include "ui_draw.h"

typedef struct UiNotesStyle {
    float size, lh;                 /* body text size and line height */
    uint32_t text, head, mark, bar; /* body, headings, list markers, scroll bar */
    uint32_t bg;                    /* the panel behind, for the fades at a cut edge */
} UiNotesStyle;

/* The notes' whole height laid out in width w (nothing drawn). */
float ui_notes_height(UiCanvas *c, const UiNotesStyle *st, const char *notes, float w);
/* Draws them in the box (x, y, w, h), scroll layout units down, clipped,
 * with a scroll bar at the right when they don't fit (the text keeps
 * clear of it). Returns the most scroll can be (0 when they fit). */
float ui_notes_draw(UiCanvas *c, const UiNotesStyle *st, const char *notes, float x, float y, float w, float h,
                    float scroll);

#endif
