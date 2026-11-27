/* code\mb\mb_tree.c, first run: MBNodeInsert and MBCreateNode. The rest
 * of the file is in mb_tree.2.c to mb_tree.4.c; what sits between the runs
 * is parked (docs/matching.md), and its C is kept under #if 0 here:
 * MBNodePrevNode (one branch shape off; now mb_tree.7.c) and MBNodeSetParent
 * (mb_tree.8.c). MBNodeInit and MBNewNode are in mb_tree.5.c, from
 * mb_tree_all.h. */
#include "mb/mb_pbview.h"
#include "mb/ml_lane.h"
#include "shared/mb_node.h"

extern int MBNumNodes;
extern struct mbnode *MBNodeHead;
extern struct mbnode *MBEmptyNodes;
extern float unitvector[4];
extern float unitmat[4][4];

extern char lbl_0012E190[]; /* "Too many nodes" */

void *AllocMem(int amount);
void CopyMat4(float (*a)[4], float (*b)[4]);

/* MBNodeLastSibling is a function in the original, inlined into each
   caller; objfix.py drops the out-of-line copy as the retail link did. */
static struct mbnode *MBNodeLastSibling(struct mbnode *node)
{
    struct mbnode *last = node;
    struct mbnode *n = node->next;

    while (n && n != node) {
        last = n;
        n = n->next;
    }
    return last;
}

void MBNodeInsert(struct mbnode *node, struct mbnode *parent)
{
    struct mbnode *last;

    node->parent = parent;
    if (!parent) {
        if (!MBNodeHead) {
            MBNodeHead = node;
            return;
        }
        last = MBNodeLastSibling(MBNodeHead);
    } else {
        if (!parent->child) {
            parent->child = node;
            return;
        }
        last = MBNodeLastSibling(parent->child);
    }
    last->next = node;
}

struct mbnode *MBCreateNode(void) /* static in the original; global so the asm MBNewNode and MBTreeInit link to it */
{
    struct mbnode *node;

    if (MBEmptyNodes) {
        node = MBEmptyNodes;
        MBEmptyNodes = node->next;
        return node;
    }
    node = AllocMem(sizeof(struct mbnode));
    node->id = MBNumNodes;
    if (++MBNumNodes >= 0x3000)
        FatalErrorC(lbl_0012E190, 0x804000);
    return node;
}

#if 0
void MBNodeOrder(struct mbnode *first, struct mbnode *second)
{
    struct mbnode *prev;

    if (first->parent != second->parent)
        return;
    prev = MBNodePrevNode(second);
    if (prev)
        prev->next = second->next;
    else
        second->parent->child = second->next;
    second->next = first->next;
    first->next = second;
}
#endif
