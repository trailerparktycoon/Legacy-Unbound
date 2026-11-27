/* code\mb\pb_geom.c */
#include "mb/pb_modules.h"

void pbInitGeom(void)
{
    pbg->geom_p = &pb_global_geom;
}

void pbResetGeom(void)
{
    if (pbg->geom_p == 0)
        pbg->geom_p = &pb_global_geom;
}

/* pbCloseGeom was folded by the retail link (/OPT:ICF). */
