/* code\game\sfx.c, 0x7A210-0x7A270 (SfxSetDamage). */
#include "game/sfx.h"

void SfxSetDamage(int idx, float damage, int type, float radius, float delay, short owner)
{
    struct effect *e;

    if (idx < 0)
        return;
    e = &Effects[idx];
    if ((type & 0xf) >= 5)
        type &= ~0xc;
    e->damage = damage;
    e->dmgflags = type;
    e->dmgval = radius;
    e->dmgpos = delay;
    e->owner = owner;
}
