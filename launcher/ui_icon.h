/* The app icon: a stone gate glowing with firelight, a torch either side,
 * on a night-sky tile. Drawn in code at any size; launcher/app.ico is made
 * from it with `gdl-launcher --cli icon launcher/app.ico`. */
#ifndef UI_ICON_H
#define UI_ICON_H

#include "ui_draw.h"

/* Fills a size x size pixel canvas (transparent outside the tile). */
void ui_icon_draw(UiCanvas *c, int size);
/* size x size RGBA bytes with transparent corners (malloc'd). */
unsigned char *ui_icon_rgba(int size);
/* Writes a multi-size .ico (PNG images, 16 to 256 px). 0 on success. */
int ui_icon_write_ico(const char *path);

#endif
