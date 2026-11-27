/* code\mb\pb_screen.c */
#include "mb/pb_global.h"

void pbInitScreen(void)
{
    pbg->screen_p = &pb_global_screen;
}

void pbResetScreen(void)
{
    if (pbg->screen_p == 0)
        pbg->screen_p = &pb_global_screen;
}

/* pbCloseScreen was folded by the retail link (/OPT:ICF). */
