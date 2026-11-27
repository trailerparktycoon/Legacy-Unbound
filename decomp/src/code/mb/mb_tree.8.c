/* code\mb\mb_tree.c, MBNodeSetParent (MBNodePrevNode inlined). Non-matching:
   same instructions, but node sits in ecx and the saved next in edx where the
   original has them swapped (cl 9466 vs 9254 register choice). Also tried,
   none closer: the loop hand-inlined here, a for loop or a temp for n->next
   in MBNodePrevNode, a temp for node->next in the first branch, and
   assigning prev inside the if; a local for node->parent or a ?: for the
   start node changes the code shape. */
#include "shared/mb_node.h"

extern struct mbnode *MBNodeHead;

void MBNodeInsert(struct mbnode *node, struct mbnode *parent);

static struct mbnode *MBNodePrevNode(struct mbnode *node)
{
    struct mbnode *n;

    if (!node->parent)
        n = MBNodeHead;
    else
        n = node->parent->child;
    if (n && n != node) {
        while (n) {
            if (n->next == node)
                return n;
            n = n->next;
        }
    }
    return 0;
}

void MBNodeSetParent(struct mbnode *node, struct mbnode *newparent)
{
    struct mbnode *prev;

    if (node->parent) {
        if (node->parent == newparent)
            return;
        if (node->parent->child == node) {
            node->parent->child = node->next;
            node->next = 0;
            MBNodeInsert(node, newparent);
            return;
        }
    }
    prev = MBNodePrevNode(node);
    if (prev)
        prev->next = node->next;
    node->next = 0;
    MBNodeInsert(node, newparent);
}
