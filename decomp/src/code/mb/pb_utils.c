/* code\mb\pb_utils.c */
#include "mb/pb_modules.h"

gdl_ulong32 __stdcall GetTickCount(void);
long time(long *timer);

extern unsigned int pbFrameTime;
extern unsigned int vb_counter;

/* File statics in the original. */
extern unsigned int sStartTime;
extern unsigned int sCPUTime;
extern unsigned int sHBlnks;
extern char pbReachedMainLoop;
extern unsigned int pbPulseStartTime;
extern unsigned int sRandomSeed;
extern char sSeedPending;

void pbInitUtils(void)
{
    pbg->utils_p = &pb_global_utils;
}

void pbResetUtils(void)
{
    if (pbg->utils_p == 0)
        pbg->utils_p = &pb_global_utils;
}

/* pbCloseUtils was folded by the retail link (/OPT:ICF). */

/* pbPulseTime is the non-matching unit pb_utils.1b.c (docs/matching.md,
 * Parked); pbGetTime to rand are in pb_utils.2.c. */
