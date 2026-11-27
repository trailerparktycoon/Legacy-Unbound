/* code\game\player.c: 0x63200-0x63410 (_PlayerProcessFamiliar).
 * ReplaceTree (0x62DA0, player.3c.c) takes the tree in esi and the header in
 * edi; cl only gives a call that convention with the static's body in the
 * same translation unit, so it is written out here and cc.py drops this
 * copy (symbols.txt names it outside the unit). 64-bit builds declare it.
 * The final root test reads the root through a volatile pointer: without it
 * cl 13.00.9466 threads the null-root jumps past that test, which the
 * original doesn't. */
#include "game/player.h"
#include "game/atree.h"

struct plyr_data {
    char pad00[0x164];
    float familiar_offset[3];                    /* 0x164 */
};

extern struct plyr_data *lbl_00BB4EE0[4];
extern struct atreeheader *lbl_00BEB1A0[4][2];
extern int game_mode;

#define PlayerData lbl_00BB4EE0
#define FamiliarTree lbl_00BEB1A0

struct anode *AtreeInit(struct atreeheader *atreeheader, struct atree *atree,
                        char *prefix, int flags);
void AtreeDelete(struct atree *atree);
int AnimateATree(struct atree *atree, int nextseq, int interrupt);
void MBTreeSetFlags(struct mbnode *node, int flags, int subtree);
void MBTreeClearFlags(struct mbnode *node, int flags, int subtree);
void MBNodeSetParent(struct mbnode *node, struct mbnode *parent);
void MBTreeSetAlpha(struct mbnode *node, int alpha, int subtree);

#ifdef _MSC_VER
static int ReplaceTree(struct atree *atree, struct atreeheader *header,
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
#else
int ReplaceTree(struct atree *atree, struct atreeheader *header,
                struct mbnode *mbnode, int flags);
#endif

/* The familiar sits at the class's offset, 1.2 times out at level 99. */
#define SetFamiliarOffset(pp, familiar)                                       \
    if ((pp)->lv >= 99) {                                                     \
        (familiar)->root->initpos[0] = PlayerData[(pp)->index]->familiar_offset[0] * 1.2; \
        (familiar)->root->initpos[1] = PlayerData[(pp)->index]->familiar_offset[1] * 1.2; \
        (familiar)->root->initpos[2] = PlayerData[(pp)->index]->familiar_offset[2] * 1.2; \
        (familiar)->root->node->mat[3][0] = PlayerData[(pp)->index]->familiar_offset[0] * 1.2; \
        (familiar)->root->node->mat[3][1] = PlayerData[(pp)->index]->familiar_offset[1] * 1.2; \
        (familiar)->root->node->mat[3][2] = PlayerData[(pp)->index]->familiar_offset[2] * 1.2; \
    } else {                                                                  \
        (familiar)->root->initpos[0] = PlayerData[(pp)->index]->familiar_offset[0]; \
        (familiar)->root->initpos[1] = PlayerData[(pp)->index]->familiar_offset[1]; \
        (familiar)->root->initpos[2] = PlayerData[(pp)->index]->familiar_offset[2]; \
        (familiar)->root->node->mat[3][0] = PlayerData[(pp)->index]->familiar_offset[0]; \
        (familiar)->root->node->mat[3][1] = PlayerData[(pp)->index]->familiar_offset[1]; \
        (familiar)->root->node->mat[3][2] = PlayerData[(pp)->index]->familiar_offset[2]; \
    }

void PlayerProcessFamiliar(struct player *pp)
{
    struct atree *familiar = &pp->familiar;
    struct anode *root;
    int nextseq, interrupt;
    int ok = 0;

    if (pp->lv >= 80) {
        ok = ReplaceTree(familiar, FamiliarTree[pp->index][1], pp->objgrp.node, 0x800);
    } else if (pp->lv >= 30) {
        ok = ReplaceTree(familiar, FamiliarTree[pp->index][0], pp->objgrp.node, 0x800);
    } else if (familiar->root) {
        AtreeDelete(familiar);
    }
    if (ok && familiar->root) {
        SetFamiliarOffset(pp, familiar);
    }
    root = *(struct anode *volatile *)&familiar->root;
    if (root) {
        nextseq = 0;
        interrupt = 0;
        if (game_mode == 0x4010 && (pp->atts.special & 0x80)) {
            MBTreeSetFlags(root->node, 2, interrupt);
            return;
        }
        MBTreeClearFlags(root->node, 2, 0);
        if (pp->attack_flag & 0x10000000) {
            nextseq = 1;
            interrupt = 2;
        }
        AnimateATree(familiar, nextseq, interrupt);
    }
}
