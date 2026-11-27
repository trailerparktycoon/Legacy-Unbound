/* code\game\sfx.c, eleventh part: 0x7B560-0x7B5D0 (_StartFirework), on
 * game/effect.h's struct effect. */
#include "game/effect.h"

extern struct effect Effects[];
extern float bvector[4];

int StartFXMissile(int type, float *pos, float *dir, float maxlen, int flags,
                   short hit, int hita, int hitb);
struct mbnode *MBPsysFlame(float (*mtx)[4], struct mbnode *parent, float duration,
                           float radius, float length, float *direction);

int StartFirework(float *pos, float *vel, float maxlen, float maxrad, int avgnum)
{
    int fx = StartFXMissile(0, pos, vel, maxlen, 0x10020000, -1, -1, -1);

    if (fx < 0)
        return fx;
    Effects[fx].damageradius = maxrad;
    Effects[fx].hitcount = avgnum;
    MBPsysFlame(0, Effects[fx].node, maxlen, 0.5f, 2.0f, bvector);
    return fx;
}
