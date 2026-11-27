/* code\game\sfx.c, part 34: 0x7C4E0-0x7C6A0 (_StartEnemyDeathFX,
 * _StartGenHitFx). */
#include "sfx_24_whole.h"

int StartEnemyDeathFX(float (*mat)[4])
{
    float vel[3];
    int ret = -1;

    if (EffectHeaders[88].hdr) {
        struct fxhdr *h = &EffectHeaders[88];
        int fx = -1;
        struct effect *p;

        if (h->hdr) {
            fx = StartFXTree(h->hdr, mat[3], 0, 0x8c01, 0x20800);
            if (fx >= 0) {
                MBTreeSetZMod(Effects[fx].node, h->zmod, 1);
                MBTreeSetAlpha(Effects[fx].node, h->alpha, 1);
                Effects[fx].type = 0x58;
            }
        }
        vel[0] = mat[2][0] * 20.0;
        vel[1] = mat[2][1] * 20.0;
        vel[2] = mat[2][2] * 20.0;
        SfxSetPhysics(fx, vel, 0, 0, 3.0f);
        ret = fx;
        if (fx >= 0) {
            p = &Effects[fx];
            p->damage = 50.0f;
            p->damagetype = 0x100020;
            p->damageradius = 0;
            p->damagedelay = 0;
            p->owner = 0;
            p->fxmorph = 0x59;
            p->fxmorph2 = -1;
            p->flags |= 0x4000;
            p->morphtime = 3.0f;
        }
    }
    return ret;
}

int StartGenHitFx(float (*mat)[4], int type, int die)
{
    int fx = -1;
    int fxtype;

    if (type < 0)
        type = 0;
    if (die) {
        fxtype = lbl_00BAF280[type];
        if (fxtype < 0) {
            if (type < 0 || type == 1 || type == 4)
                fxtype = 30;
        }
    } else {
        fxtype = lbl_00BAE780[type];
    }
    if (fxtype >= 0) {
        fx = StartFXSub(fxtype, mat[3], 0, 0, 0x800);
        if (fx >= 0) {
            struct effect *e = &Effects[fx];

            if (mat)
                CopyMat3(mat, e->node->mat);
        }
    }
    return fx;
}
