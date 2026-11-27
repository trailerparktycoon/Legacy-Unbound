/* code\game\sfx.c: 0x7BC10-0x7BD40 (_StartThrowMagicFX), on game/effect.h's
 * struct effect. Not matching (nonmatching.txt), 296 bytes: the original keeps
 * the effect index in esi and the type in edi (ours swaps them) and tests
 * fx >= 0 a second time without merging the two blocks; ours merges them. */
#include "sfx_24_whole.h"

extern unsigned int MagicEffects[5];
extern unsigned int ThrowMagicEffects[5];
extern int mclr_idx[5];
extern float light_color[];
extern float pyrvel_00127810[3];

void SfxSetLight(int idx, float light, float *v);

int StartThrowMagicFX(float *pos, float *vel, float weight, float amt, float rad, int dmgtype,
                      int owner, int aud)
{
    float scale = rad * 0.03125;
    int fx;
    int idx;

    if (scale > 1.0)
        scale = 1.0f;
    idx = dmgtype & 0xf;
    fx = StartFXSub(ThrowMagicEffects[idx], pos, 0.667f, 0x20010e, 0x800);
    SfxSetPhysics(fx, vel, pyrvel_00127810, weight, 0.5f);
    if (fx >= 0) {
        struct effect *e = &Effects[fx];
        e->fxhit = MagicEffects[idx];
        e->hit_audio = aud;
        e->wall_sound = aud;
    }
    if (fx >= 0) {
        if (idx >= 5)
            dmgtype &= ~0xc;
        Effects[fx].damage = amt;
        Effects[fx].damagetype = dmgtype;
        Effects[fx].damageradius = rad;
        Effects[fx].damagedelay = 0;
        Effects[fx].owner = owner + 1;
    }
    /* The Xbox writes Effects[-1] when there is no slot; other builds
     * don't. */
#if !defined(_M_IX86) && !defined(__i386__)
    if (fx >= 0)
#endif
    Effects[fx].hitscale = scale;
    SfxSetLight(fx, rad * 1.5, &light_color[mclr_idx[idx] * 3]);
    return fx;
}
