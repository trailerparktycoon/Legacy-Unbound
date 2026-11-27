/* code\mb\mb_tree.c, second run: MBNodeOrder. MBNodeSetParent before it
   and MBTreeInit after it are parked (docs/matching.md). */
#include "shared/mb_node.h"

extern struct mbnode *MBNodeHead;

/* MBNodePrevNode (mb_tree.c), inlined here as in the original file;
   objfix.py drops the out-of-line copy. */
static struct mbnode *PrevNode(struct mbnode *node)
{
    struct mbnode *n;

    if (!node->parent)
        n = MBNodeHead;
    else
        n = node->parent->child;
    if (n && n != node) {
        do {
            if (n->next == node)
                return n;
            n = n->next;
        } while (n);
    }
    return 0;
}

void MBNodeOrder(struct mbnode *first, struct mbnode *second)
{
    struct mbnode *prev;

    if (first->parent != second->parent)
        return;
    prev = PrevNode(second);
    if (prev)
        prev->next = second->next;
    else
        second->parent->child = second->next;
    second->next = first->next;
    first->next = second;
}

/* MBTreeInit is in mb_tree.6.c (non-matching), from mb_tree_all.h. */
