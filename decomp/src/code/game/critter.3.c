/* code\game\critter.c, 0x32290-0x323B0 (_CritterDelInst), on struct
 * crit_inst's fields. The coldbgnode test removing dmgdbgnode is the
 * original's. */
#include "game/critter.h"

struct mbnode;

void del_target(struct OBJGRP *obj);
void BossDeath(void);
void MBRemoveNode(struct mbnode *node, int delchildren);
void SfxDeleteParented(struct mbnode *p, int a, int b);
void AtreeDelete(struct atree *atree);

void CritterDelInst(struct crit_inst *critter)
{
    struct crit_animinst *animinst;

    if (critter->type->desc->etype == 4) {
        del_target(&critter->objgrp);
        if (!critter->parent)
            BossDeath();
    }
    if (critter->child) {
        CritterDelInst(critter->child);
        critter->child = 0;
    }
    if (critter->dmgdbgnode)
        MBRemoveNode(critter->dmgdbgnode, 1);
    if (critter->shadow)
        MBRemoveNode(critter->shadow, 0);
    SfxDeleteParented(critter->root, 1, -1);
    if (critter->coldbgnode)
        MBRemoveNode(critter->dmgdbgnode, 2);
    if (critter->atree.root)
        AtreeDelete(&critter->atree);
    if (critter->objgrp.node)
        MBRemoveNode(critter->objgrp.node, 0);
    critter->root = 0;
    if (critter->addaniminst) {
        do {
            animinst = critter->addaniminst;
            if (animinst->atree.root)
                AtreeDelete(&animinst->atree);
            if (animinst->root)
                MBRemoveNode(animinst->root, 1);
            animinst->root = 0;
            animinst = critter->addaniminst->next;
            critter->addaniminst = animinst;
        } while (animinst);
    }
    critter->type = 0;
    critter->state = 0;
}
