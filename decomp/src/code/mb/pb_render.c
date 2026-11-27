/* code\mb\pb_render.c */
#include "mb/pb_global.h"

void pbInitRender(void)
{
    pbg->render_p = &pb_global_render;
}

void pbResetRender(void)
{
    if (pbg->render_p == 0)
        pbg->render_p = &pb_global_render;
}

/* pbCloseRender is not here: the retail link folded it (/OPT:ICF) into an
 * identical function elsewhere. */
