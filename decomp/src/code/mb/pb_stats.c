/* code\mb\pb_stats.c */
#include "mb/pb_global.h"

void pbInitStats(void)
{
    pbg->stats_p = &pb_global_stats;
}

void pbResetStats(void)
{
    if (pbg->stats_p == 0)
        pbg->stats_p = &pb_global_stats;
}

/* pbCloseStats was folded by the retail link (/OPT:ICF). */
