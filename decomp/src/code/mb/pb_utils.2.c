/* code\mb\pb_utils.c, second unit: pbGetTime to rand, after the parked
 * pbPulseTime (docs/matching.md, Parked). */
#include "mb/pb_modules.h"

long time(long *timer);

/* File statics in the original. */
extern unsigned int sStartTime;
extern unsigned int sCPUTime;
extern unsigned int sHBlnks;
extern unsigned int sRandomSeed;
extern char sSeedPending;

unsigned int pbGetTime(void)
{
    return sHBlnks - sStartTime;
}

void pbSetTime(unsigned int Time)
{
    sStartTime = sHBlnks - Time;
}

unsigned int pbGetCPUTime(void)
{
    return sCPUTime;
}

/* sGetSeed, inlined into srand and rand. */
#define sGetSeed() do { long Time; sRandomSeed = time(&Time); sSeedPending = 0; } while (0)

void srand(unsigned int seed)
{
    if (sSeedPending)
        sGetSeed();
    sRandomSeed = seed;
}

int rand(void)
{
    if (sSeedPending)
        sGetSeed();
    sRandomSeed = sRandomSeed * 0x343FD + 0x269EC3;
    return sRandomSeed & 0x7FFF;
}
