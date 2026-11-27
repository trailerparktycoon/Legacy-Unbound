/* code\game\player.c, twelfth part, third unit: 0x68960-0x68A53
 * (_PlayerSetParent, _PlayerSetGrabbed). */
#include "game/player.h"
#include "game/glue.h"

void MBNodeSetParent(struct mbnode *node, struct mbnode *newparent);

extern float lbl_0014E320[3];

void PlayerSetParent(struct player *p, struct mbnode *parent, float *pos)
{
    p->savepos[0] = p->objgrp.worldmat[3][0];
    p->savepos[1] = p->objgrp.worldmat[3][1];
    p->savepos[2] = p->objgrp.worldmat[3][2];
    MBNodeSetParent(p->objgrp.node, parent);
    CopyMat4(unitmat, p->objgrp.node->mat);
    if (pos) {
        p->objgrp.node->mat[3][0] = pos[0];
        p->objgrp.node->mat[3][1] = pos[1];
        p->objgrp.node->mat[3][2] = pos[2];
    }
    GetObjWorldMat(&p->objgrp, p->coll_offset, p->attn_offset);
    p->anim_flag |= 0x20;
}

void PlayerSetGrabbed(struct player *p, struct mbnode *parent, float *pos)
{
    float d[3];

    if (!pos)
        pos = lbl_0014E320;
    d[0] = pos[0] - p->attn_offset[0];
    d[1] = pos[1] - p->attn_offset[1];
    d[2] = pos[2] - p->attn_offset[2];
    PlayerSetParent(p, parent, d);
    p->damagetype |= 0x4000;
}
