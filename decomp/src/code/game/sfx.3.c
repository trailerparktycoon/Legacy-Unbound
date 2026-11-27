/* code\game\sfx.c, fourth part: 0x7A1D0-0x7A204 (SfxSetHit). */
#include "game/sfx.h"

void SfxSetHit(int idx, short hit, int a, int b)
{
    struct effect *e;

    if (idx < 0)
        return;
    e = &Effects[idx];
    e->hit = hit;
    e->hitA = a;
    e->hitB = b;
}
