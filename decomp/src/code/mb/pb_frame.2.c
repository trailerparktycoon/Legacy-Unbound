/* code\mb\pb_frame.c, continued: pbScreenSetAdjust. */
#include "mb/pb_window.h"
#include "mb/pb_modules.h"

extern int screen_adjust_dx;
extern int screen_adjust_dy;

void pbScreenSetAdjust(int dx, int dy)
{
    if (pb_global_ok) {
        screen_adjust_dx = dx;
        screen_adjust_dy = dy;
        pbg->frame_p->reset = 1;
    }
}
