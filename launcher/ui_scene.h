/* The hero scene: a walled town, torches either side of its gate, the town
 * held by monsters and burning, four adventurers on the road coming to
 * clear them out, under a day and night sky. A pure function of t
 * (seconds), so any moment can be screenshotted. */
#ifndef UI_SCENE_H
#define UI_SCENE_H

#include "ui_draw.h"

#define UI_SCENE_DAY 48.0 /* seconds in one day */

/* Covers the box (units), centred, clipped to it. */
void ui_scene_draw(UiCanvas *c, float x, float y, float w, float h, double t);

#endif
