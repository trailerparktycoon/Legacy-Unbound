/* code\game\sfx.c: 0x7BE90-0x7C020 (_StartShieldFX), on game/effect.h's
 * struct effect. The two slot blocks are SfxSetPhysics and SfxSetDamage
 * inlined (each keeps its own idx < 0 test), copied here as static inline
 * helpers so this compiler inlines them the same way. Not matching: 384 of
 * 387 bytes, the one difference being that cl 9466 adds _Effects into the
 * slot offset for the node block where the original folds it into each
 * load's displacement (indexing Effects[fx].node directly makes 9466
 * hoist &Effects[fx].node instead). */
#include "sfx_24_whole.h"

extern unsigned int ShieldEffects[5];
extern int mclr_idx[5];
extern float light_color[];

int StartFXMissile(int type, float *pos, float *dir, float maxlen, int flags,
                   short hit, int hita, int hitb);
void SfxSetLight(int idx, float light, float *v);

static __inline void shield_set_physics(int idx, float weight, float colrad)
{
    struct effect *e;

    if (idx < 0)
        return;
    e = &Effects[idx];
    if (weight >= 0.0)
        e->weight = weight;
    if (colrad >= 0.0)
        e->colrad = colrad;
}

static __inline void shield_set_damage(int idx, float damage, int type, float radius,
                                       float delay, short owner)
{
    struct effect *e;

    if (idx < 0)
        return;
    e = &Effects[idx];
    if ((type & 0xf) >= 5)
        type &= ~0xc;
    e->damage = damage;
    e->damagetype = type;
    e->damageradius = radius;
    e->damagedelay = delay;
    e->owner = owner;
}

int StartShieldFX(float *pos, float amt, float rad, int dmgtype, int owner)
{
    float scale = rad * 0.08333333333333333;
    int idx = dmgtype & 0xf;
    int fx;

    fx = StartFXMissile(ShieldEffects[idx], pos, 0, 3.0f, 0x13a, 0, 0, 0);
    shield_set_physics(fx, 0, rad);
    shield_set_damage(fx, amt, dmgtype, rad, 0, owner + 1);
    scale = scale < 0.33 ? 0.33 : scale > 1.0 ? 1.0 : scale;
    /* The Xbox reads Effects[-1] when there is no slot; other builds
     * don't. */
#if !defined(_M_IX86) && !defined(__i386__)
    if (fx >= 0)
#endif
    {
        struct effect *e = &Effects[fx];

        if (e->node) {
            MBTreeSetFlags(e->node, 8, 0);
            e->node->scale[0] = scale;
            e->node->scale[1] = 1.0f;
            e->node->scale[2] = scale;
        }
        MBTreeSetFlags(e->node, 0x90800, 1);
    }
    SfxSetLight(fx, rad * 1.5, &light_color[mclr_idx[idx] * 3]);
    return fx;
}
