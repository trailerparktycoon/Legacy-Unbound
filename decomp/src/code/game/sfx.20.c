/* code\game\sfx.c, fourteenth part: 0x7BB00-0x7BC10 (_StartMagicFX).
 * _StartExplosion and _SuicideExplosion before it and _StartThrowMagicFX
 * after it are parked. */
#include "shared/mb_node.h"
#include "game/effect.h"

extern struct effect Effects[];
extern unsigned int MagicEffects[5];
extern int mclr_idx[5];
extern float light_color[];

int StartFXMissile(int type, float *pos, float *dir, float maxlen, int flags,
                   short hit, int hita, int hitb);
void SfxSetLight(int idx, float light, float *v);
void MBTreeSetFlags(struct mbnode *node, int flags, int subtree);

int StartMagicFX(float *pos, float damage, float radius, int type, int plyr)
{
    float scale = radius * 0.03125;
    int idx = type & 0xf;
    int fx;
    struct effect *e;

    fx = StartFXMissile(MagicEffects[idx], pos, 0, 0, 0x12a, 0, 0, 0);
    if (fx >= 0) {
        e = &Effects[fx];
        if (idx >= 5)
            type &= ~0xc;
        e->damage = damage;
        e->damagetype = type;
        e->damageradius = radius;
        e->damagedelay = 0;
        e->owner = plyr + 1;
    }
    if (scale > 1.0)
        scale = 1.0f;
    e = &Effects[fx];
    /* As in StartDeathFX (sfx.24.c): Effects[-1] is only the Xbox's
     * neighbour, so other builds skip it when there is no slot. */
#if !defined(_M_IX86) && !defined(__i386__)
    if (fx >= 0)
#endif
    if (e->node) {
        MBTreeSetFlags(e->node, 8, 0);
        e->node->scale[0] = scale;
        e->node->scale[1] = scale;
        e->node->scale[2] = scale;
    }
    SfxSetLight(fx, radius * 1.5, &light_color[mclr_idx[idx] * 3]);
    return fx;
}

