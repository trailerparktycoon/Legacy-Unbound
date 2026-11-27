/* code\game\sfx.c, eleventh part: 0x7AD50-0x7AF60 (FindEffectIdx).
 * _StartFXTree (0x7AF60) is parked: 336 vs 334 bytes, the store of endtime
 * is cross-jumped to the tail of the if/else where the original keeps it in
 * the maxlen branch. */
#include "shared/mb_node.h"
#include "shared/objgrp.h"

struct polyinst;
struct item;
struct atreeheader;
struct atreeseq;

/* The PDB's struct effect. */
#include "game/effect.h"

/* The first words of an atreeseq that StartFXTree reads. */
struct fxseq {
    char pad00[0x20];
    short numframes;                         /* 0x20 */
    short framerate;                         /* 0x22 */
};

struct anodehead {
    struct mbnode *node;
};

extern struct effect Effects[64];
extern int lbl_00BAE838;
#define NumEffects lbl_00BAE838
extern struct mbnode *lbl_00BAE764;
extern struct mbnode *MBFirstParentNode;
extern struct mbnode *MBObjectParentNode;
extern float ATime;
extern float unitmat[4][4];

void DeleteEffect(int idx, int force);
struct anode *AtreeInitSub(struct atreeheader *hdr, struct atree *atree,
                           char *prefix, int flags, int mbflags);
void AtreeDelete(struct atree *atree);
struct mbnode *MBNewNode(struct mbnode *parent, float (*mat)[4], int type);
void MBNodeSetParent(struct mbnode *node, struct mbnode *parent);

int FindEffectIdx(void)
{
    int i, best = 0;
    float bestend = 0.0f;

    for (i = 0; i < NumEffects; i++) {
        if (Effects[i].endtime <= 0.0)
            break;
        if (!(Effects[i].flags & 0x80080000)) {
            if (bestend == 0.0 || Effects[i].endtime < bestend) {
                bestend = Effects[i].endtime;
                best = i;
            }
        }
    }
    if (i >= 64)
        i = best;
    else if (i == NumEffects)
        NumEffects++;
    Effects[i].type = 0;
    DeleteEffect(i, 1);
    return i;
}
