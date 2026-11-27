/* code\game\sfx.c, tenth part: 0x7B2D0-0x7B460 (_AddItemHitCol to
 * _StartFXNoLoop, 5 functions). Everything before it is parked or asm. */
#include "game/sfx.h"

extern unsigned int KillHitEffects[];
extern unsigned int DamageHitEffects[];
extern unsigned int KillBloodEffects[];
extern unsigned int DamageBloodEffects[];
extern unsigned int WallHitEffects[];
extern int gore_level;

int StartFXSub(int type, float *pos, float maxlen, int flags, int mbflags);
void SfxSetPhysics(int idx, float *dir, float *vel, float size, float speed);
void AudioEffect(int a, float *pos);

int AddItemHitCol(float *pos, int idx, int kill)
{
    idx &= 0xf;
    if (kill)
        return StartFXSub(KillHitEffects[idx], pos, 0, 0, 0x880);
    return StartFXSub(DamageHitEffects[idx], pos, 0, 0, 0x880);
}

int AddPlayerHitCol(float *pos, int idx, int kill)
{
    idx &= 0xf;
    if (gore_level) {
        if (kill)
            return StartFXSub(KillHitEffects[idx], pos, 0, 0, 0x880);
        return StartFXSub(DamageHitEffects[idx], pos, 0, 0, 0x880);
    }
    if (kill)
        return StartFXSub(KillBloodEffects[idx], pos, 0, 0, 0x880);
    return StartFXSub(DamageBloodEffects[idx], pos, 0, 0, 0x880);
}

int AddWallHitCol(float *pos, int idx)
{
    int fx = StartFXSub(WallHitEffects[idx & 0xf], pos, 0, 0, 0x880);

    AudioEffect(5, pos);
    return fx;
}

int StartFXMissile(int type, float *pos, float *dir, float maxlen, int flags,
                   short hit, int hita, int hitb)
{
    int fx = StartFXSub(type, pos, maxlen, flags, 0x800);

    if (fx < 0)
        return -1;
    SfxSetPhysics(fx, dir, 0, 0, 0);
    Effects[fx].hit = hit;
    Effects[fx].hitA = hita;
    Effects[fx].hitB = hitb;
    return fx;
}

int StartFXNoLoop(int type, float *pos)
{
    return StartFXSub(type, pos, 0, 0, 0x800);
}
