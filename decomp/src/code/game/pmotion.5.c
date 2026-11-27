/* code\game\pmotion.c (PMOTION.OBJ), 0x6E050-0x6E100. */
#include "shared/player.h"
#include "game/gamemain.h"

void MBTreeSetFlags(struct mbnode *node, int flags, int subtree);
void MBTreeClearFlags(struct mbnode *node, int flags, int subtree);
void DoPlayerAction(struct player *p);

void DoPlayerStart(struct player *p)
{
    if (start_of_stage >= 2) {
        MBTreeClearFlags(p->objgrp.node, 2, 0);
        if (p->shadow)
            MBTreeClearFlags(p->shadow, 2, 0);
        if (p->action == 0x7c)
            p->anim_flag |= 0x1000;
        if (p->anim_flag & 0x1000)
            p->daction = 0;
        else
            p->daction = 0x7c;
    } else {
        p->daction = 0;
        MBTreeSetFlags(p->objgrp.node, 2, 0);
        if (p->shadow)
            MBTreeSetFlags(p->shadow, 2, 0);
    }
    DoPlayerAction(p);
}
