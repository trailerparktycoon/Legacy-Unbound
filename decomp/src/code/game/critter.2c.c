/* code\game\critter.c, 0x31F80-0x32090 (CritterColnodeUpdateMoves,
 * CritterRemoveColnodeSub): PARKED DRAFT, not in splits.txt. Both match
 * under fncmp (fncmp.py cmp src/code/game/critter.2c.c), but
 * CritterColnodeUpdateMoves takes the crit in ecx and is also called from
 * CritterDamagedPlayer in the asm unit at 0x32090, so it only links once that
 * caller is C in the same unit. Land this with it (the asm names are
 * CritterColnodeUpdateMoves and CritterRemoveColnodeSub, which need
 * symbols_manual.txt entries `_CritterRemoveColnodeSub`).
 * CritterLoadAllTypes to CritterLoadDone, CritterAddAnimInsts,
 * CritterInitColnodes and CritterUpdateColnodes are parked too: they call or
 * are called with register arguments (CritterAllocType, CritterLoadFinish,
 * GetCritterDesc, CritterGetNodeIdx; edi and ebx for the last two). */
#include "game/critter.h"
#include "game/atree.h"

struct mbnode;

struct crit_wnode {
    char pad0[0x78];
    struct mbnode *child;            /* 0x78 */
    struct mbnode *sibling;          /* 0x7C */
};

extern void MBRemoveNode(struct mbnode *node, int flag);

static void CritterColnodeUpdateMoves(struct crit_inst *crit, struct mbnode *node)
{
    int i, j;

    for (i = 0; i < crit->atree.nanodes; i++) {
        if (crit->atree.firstanode[i].node == node) {
            crit->atree.firstanode[i].type = 0;
            crit->atree.firstanode[i].node = 0;
            for (j = 0; j < crit->type->nmoves; j++) {
                if (crit->type->moves[j].nodeidx == i)
                    crit->type->moves[j].nodeidx = -1;
            }
        }
    }
}

void CritterRemoveColnodeSub(struct crit_inst *crit, struct mbnode *node, int mode)
{
    struct mbnode *sibling;
    int i;

    if (!node)
        return;
    do {
        struct crit_wnode *w = (struct crit_wnode *)node;

        if (w->child)
            CritterRemoveColnodeSub(crit, w->child, 2);
        sibling = w->sibling;
        MBRemoveNode(node, 0);
        CritterColnodeUpdateMoves(crit, node);
        for (i = 0; i < crit->type->ncolnodes; i++) {
            if (crit->colnodes[i].mbnode == node)
                crit->colnodes[i].mbnode = 0;
        }
    } while (mode == 2 && (node = sibling));
}
