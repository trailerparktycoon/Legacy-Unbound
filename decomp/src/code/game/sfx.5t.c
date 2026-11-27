/* code\game\sfx.c, StartFXTree (0x7AF60-0x7B0B0). Non-matching
 * (nonmatching.txt): 336 vs 334 bytes, the store of endtime is cross-jumped
 * to the tail of the if/else where the original stores it in each branch.
 * FindEffectIdx is a file static with no arguments. */
#include "shared/objgrp.h"
#include "shared/mb_node.h"
#include "game/anim.h"
#include "game/atree.h"
#include "game/effect.h"

extern struct effect Effects[];
extern float ATime;
extern float unitmat[4][4];
extern struct mbnode *MBFirstParentNode;
extern struct mbnode *MBObjectParentNode;
extern struct mbnode *lbl_00BAE764;

int FindEffectIdx(void);
struct anode *AtreeInitSub(struct atreeheader *atreeheader, struct atree *atree,
                           char *prefix, unsigned int flags, int fatal);
void AtreeDelete(struct atree *atree);
struct mbnode *MBNewNode(struct mbnode *parent, float (*mat)[4], int type);
void MBNodeSetParent(struct mbnode *node, struct mbnode *newparent);

int StartFXTree(struct atreeheader *hdr, float *pos, float maxlen, int flags,
                int mbflags)
{
    struct effect *e;
    struct mbnode *parent;
    int idx, n;

    if (!hdr)
        return -1;
    idx = FindEffectIdx();
    e = &Effects[idx];
    if (!(e->atree.root = AtreeInitSub(hdr, &e->atree, 0, mbflags, 0)))
        return -1;
    if (mbflags & 0x2000)
        parent = MBFirstParentNode;
    else if (mbflags & 0x800)
        parent = lbl_00BAE764;
    else
        parent = MBObjectParentNode;
    if (!(e->node = MBNewNode(parent, unitmat, 1))) {
        AtreeDelete(&e->atree);
        return -1;
    }
    MBNodeSetParent(e->atree.root->node, e->node);
    if (maxlen > 0.0) {
        e->endtime = maxlen + ATime;
        e->atree.animinfo.repeat = 1;
    } else {
        n = e->atree.animinfo.seqheader->numframes;
        if (!n) {
            n = 30;
            e->atree.animinfo.repeat = 1;
        }
        e->endtime = (float)e->atree.animinfo.seqheader->framerate * n * 0.00111111 + ATime;
    }
    if (flags & 0x20000000)
        e->atree.animinfo.repeat = 0;
    e->flags = flags;
    e->maxtime = e->endtime - ATime;
    if (pos) {
        e->node->mat[3][0] = pos[0];
        e->node->mat[3][1] = pos[1];
        e->node->mat[3][2] = pos[2];
    }
    return idx;
}
