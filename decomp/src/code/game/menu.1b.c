/* code\game\menu.c: set_arrows (0x57F50-0x57FAC), the debug menu item that
 * shows the camera and milestone markers. */
#include "game/menu.h"

void set_arrows(int *var, int inc, int max)
{
    int v = *var;
    int old = v;

    if (inc && (inc <= 997 || inc > 999)) {
        v += inc;
        *var = v;
        if (v > max)
            *var = 0;
        else if (v < 0)
            *var = max;
    }
    v = *var;
    if (v != old) {
        ShowCameras(v & 1);
        ShowMilestones(v & 2);
    }
}
