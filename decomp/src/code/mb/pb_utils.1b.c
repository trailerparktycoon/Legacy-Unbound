/* code\mb\pb_utils.c, continued: pbPulseTime (not matching yet; see the
 * Parked notes in docs/matching.md). cl 9466 folds the frame count
 * `t * 3 - StartTime * 3` into `3 * (t - StartTime)`; retail (cl 9254) keeps
 * both products. The two are equal modulo 2^32. */
#include "mb/pb_modules.h"

gdl_ulong32 __stdcall GetTickCount(void);

extern unsigned int pbFrameTime;
extern unsigned int vb_counter;

/* File statics in the original (src/bss/code/mb/pb_utils.c). */
extern unsigned int sCPUTime;
extern unsigned int sHBlnks;
extern char pbReachedMainLoop;
/* pbPulseTime's static local StartTime in the PDB. */
extern unsigned int pbPulseStartTime;

void pbPulseTime(void)
{
    unsigned int t = GetTickCount();

    sCPUTime = t * 300000;
    pbFrameTime = t;
    sHBlnks = (unsigned int)(((unsigned __int64)t * 15720 + 500) / 1000);
    if (pbReachedMainLoop) {
        if (pbPulseStartTime == 0)
            pbPulseStartTime = t;
        vb_counter = (t * 3 - pbPulseStartTime * 3) / 50;
    }
}