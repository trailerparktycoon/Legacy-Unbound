/* code\game\sfx.c, last part: 0x7B150-0x7B2D0 (_AddEnemyHitCol).
 * Not matching (nonmatching.txt), from the matching sfx-18/28 drafts: 384 of 372
 * bytes. Everything up to StartFXSub matches; in the tail the original
 * computes &Effects[fx] into eax for the CopyMat3 call and again into esi
 * (lea) for the rest, where cl folds the base into the displacement and
 * keeps esi live earlier. */
#include "shared/mb_node.h"
#include "game/effect.h"

struct fxhdr {
    void *hdr;
    int zmod;
    int alpha;
};

extern struct fxhdr EffectHeaders[];
extern struct effect Effects[64];
extern unsigned int KillHitEffects[];
extern unsigned int DamageHitEffects[];
extern unsigned int KillBloodEffects[];
extern unsigned int DamageBloodEffects[];
extern unsigned int KillAltEffects[];
extern unsigned int DamageAltEffects[];
extern int gore_level;
extern int sfx_ene_bloodidx;

int StartFXSub(int type, float *pos, float maxlen, int flags, int mbflags);
void CopyMat3(float (*src)[4], float (*dst)[4]);
void MBTreeSetFlags(struct mbnode *node, int flags, int subtree);
void MBTreeSetZMod(struct mbnode *node, int zmod, int subtree);

int AddEnemyHitCol(float *pos, float (*mat)[4], int idx, int kill, int type,
                   float scale)
{
    unsigned int fxtype;
    float size;
    int fx;
    struct effect *e;

    idx &= 0xf;
    if (type == 0xb || type == 0x15) {
        fxtype = kill ? KillAltEffects[idx] : DamageAltEffects[idx];
        size = scale * 0.5;
    } else if (type == 0x1d || type == 5 || gore_level) {
        fxtype = kill ? KillHitEffects[idx] : DamageHitEffects[idx];
        size = 1.0f;
    } else {
        fxtype = kill ? KillBloodEffects[idx] : DamageBloodEffects[idx];
        size = scale * 0.5;
    }
    if (fxtype == 4)
        fxtype = (sfx_ene_bloodidx++ & 1) + 6;
    if (fxtype == 5)
        fxtype = (sfx_ene_bloodidx++ & 1) + 8;
    fx = StartFXSub(fxtype, pos, 0, 0, 0x880);
    if (fx >= 0) {
        if (mat)
            CopyMat3(mat, Effects[fx].node);
        e = &Effects[fx];
        if (e->node) {
            MBTreeSetFlags(e->node, 8, 0);
            e->node->scale[0] = scale;
            e->node->scale[1] = scale;
            e->node->scale[2] = scale;
        }
        MBTreeSetZMod(e->node, (int)(EffectHeaders[idx].zmod * size + 0.5), 1);
    }
    return fx;
}
