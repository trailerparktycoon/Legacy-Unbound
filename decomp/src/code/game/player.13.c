/* code\game\player.c, thirteenth part, first unit: 0x68A60-0x68B0F
 * (_PlayerUnsetParent, _PlayerUnsetGrabbed). _PlayerAttacking is player.13a.c,
 * not matching. */
#include "game/player.h"
#include "game/glue.h"

void MBNodeSetParent(struct mbnode *node, struct mbnode *newparent);

extern struct mbnode *PlayerRootNode;

void PlayerUnsetParent(struct player *p, int restore)
{
    if (restore == 1) {
        p->objgrp.worldmat[3][0] = p->savepos[0];
        p->objgrp.worldmat[3][1] = p->savepos[1];
        p->objgrp.worldmat[3][2] = p->savepos[2];
    }
    p->objgrp.node->mat[3][0] = p->objgrp.worldmat[3][0];
    p->objgrp.node->mat[3][1] = p->objgrp.worldmat[3][1];
    p->objgrp.node->mat[3][2] = p->objgrp.worldmat[3][2];
    MBNodeSetParent(p->objgrp.node, PlayerRootNode);
    p->anim_flag &= ~0x20;
}

void PlayerUnsetGrabbed(struct player *p)
{
    p->objgrp.node->mat[3][0] = p->objgrp.worldmat[3][0];
    p->objgrp.node->mat[3][1] = p->objgrp.worldmat[3][1];
    p->objgrp.node->mat[3][2] = p->objgrp.worldmat[3][2];
    MBNodeSetParent(p->objgrp.node, PlayerRootNode);
    p->anim_flag &= ~0x20;
    p->damagetype &= ~0x4000;
}
