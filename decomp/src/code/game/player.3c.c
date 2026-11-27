/* code\game\player.c: 0x62DA0-0x62E10 (ReplaceTree). A static with the
 * tree in esi and the header in edi; statics.txt exports it for the asm
 * callers. */
#include "shared/gdl_static.h"
#include "game/player.h"
#include "game/atree.h"

#pragma auto_inline(off)

struct anode *AtreeInit(struct atreeheader *atreeheader, struct atree *atree,
                        char *prefix, int flags);
void AtreeDelete(struct atree *atree);
void MBTreeSetFlags(struct mbnode *node, int flags, int subtree);
void MBNodeSetParent(struct mbnode *node, struct mbnode *parent);
void MBTreeSetAlpha(struct mbnode *node, int alpha, int subtree);

GDL_STATIC int ReplaceTree(struct atree *atree, struct atreeheader *header,
                       struct mbnode *mbnode, int flags)
{
    if (atree->root) {
        if (!header || (void *)atree->animinfo.animheader !=
                           (void *)GDL_FILEPTR_AT0(struct animheader, header,
                                                   header->animheader))
            AtreeDelete(atree);
    }
    if (!atree->root && header) {
        atree->root = AtreeInit(header, atree, 0, flags);
        MBTreeSetFlags(atree->root->node, 0x10, 0);
        MBNodeSetParent(atree->root->node, mbnode);
        MBTreeSetAlpha(atree->root->node, 0, 1);
        return 1;
    }
    return 0;
}

/* Stand-in caller, so cl keeps the static; objfix drops it. */
#ifdef _MSC_VER
void PlayerProcessFamiliar(struct player *pp)
{
    ReplaceTree(&pp->familiar, 0, pp->objgrp.node, 0x800);
}
#endif
