/* code\game\sfx.c, parts 24 and 24b: the declarations _StartEnemyDeathFX,
 * _StartGenHitFx and _StartDeathFX share. struct effect is game/effect.h's
 * (the PDB's layout), so 64-bit builds place its fields where the rest of
 * the game does. */
#ifndef SFX_24_WHOLE_H
#define SFX_24_WHOLE_H

#include "game/effect.h"
#include "game/atree.h"
#include "shared/mb_node.h"

struct atreeheader;
struct mbnode;

struct fxhdr {
    struct atreeheader *hdr;
    int zmod;
    int alpha;
};

extern struct fxhdr EffectHeaders[0xda];
extern struct effect Effects[];
extern int lbl_00BAF280[];
extern int lbl_00BAE780[];
extern float ATime;

int StartFXSub(int type, float *pos, float maxlen, int flags, int mbflags);
int StartFXTree(struct atreeheader *hdr, float *pos, float maxlen, int flags,
                int mbflags);
void MBTreeSetZMod(struct mbnode *node, int zmod, int subtree);
void MBTreeSetAlpha(struct mbnode *node, int alpha, int subtree);
void MBTreeSetFlags(struct mbnode *node, int flags, int subtree);
void MBNodeSetParent(struct mbnode *node, struct mbnode *parent);
void CopyMat3(float (*a)[4], float (*b)[4]);
void SfxSetPhysics(int idx, float *vel, float *pyrvel, float weight, float colrad);

#endif
