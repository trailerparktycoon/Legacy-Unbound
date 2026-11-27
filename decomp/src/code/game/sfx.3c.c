/* code\game\sfx.c, sixth part: 0x7A3C0-0x7A4C0 (SfxSetMorph to SfxSetLight). */
#include "game/sfx.h"

extern float unitvector[3];

void SfxSetMorph(int idx, short a, short b, float v)
{
    struct effect *e;

    if (idx < 0)
        return;
    e = &Effects[idx];
    e->morphA = a;
    e->flags |= 0x4000;
    e->morphB = b;
    e->morph = v;
}

void SfxSetOwner(int idx, short owner)
{
    if (idx < 0)
        return;
    Effects[idx].owner = owner;
}

void SfxSetHitTarget(int idx, struct fxnode *hittarget, float target)
{
    struct effect *e;
    unsigned int f;

    if (idx < 0)
        return;
    e = &Effects[idx];
    f = e->flags;
    e->targetnode = hittarget;
    f = e->flags | 0x40000000;
    e->target = target;
    e->flags = f;
}

void SfxSetLight(int idx, float light, float *v)
{
    if (idx < 0)
        return;
    Effects[idx].light = light;
    if (v) {
        Effects[idx].vec[0] = v[0];
        Effects[idx].vec[1] = v[1];
        Effects[idx].vec[2] = v[2];
    } else {
        Effects[idx].vec[0] = unitvector[0];
        Effects[idx].vec[1] = unitvector[1];
        Effects[idx].vec[2] = unitvector[2];
    }
}
