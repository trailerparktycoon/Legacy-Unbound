/* code\game\view.c, second unit: DisplayMenu (0x89AA0-0x89AF0), the
 * debug viewer's top menu line. MenuGetModelInfo after it is parked
 * (view_3.c); InitMenu is in view_3.c. */
#include "game/view.h"

/* Draws the five top menu items, the selected one in yellow. */
void DisplayMenu(void)
{
    int i;
    int x;
    struct MENU *m;
    int n;

    x = 0;
    i = 0;
    m = lbl_0012BB8C;
    n = 5;
    do {
        xyechofc(i == MenuSelect ? 0xFFFF00 : 0xFFFFFF, x, 2, m->desc);
        x += 8;
        i++;
        m++;
    } while (--n);
}
