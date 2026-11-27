/* code\mb\mb_tree.c, MBNodePrevNode. Non-matching: same instructions, but
   the entry n != node test is a je to the return where the original jumps
   into the loop's closing jne (cl 9466 vs 9254 branch layout). */
#include "shared/mb_node.h"

extern struct mbnode *MBNodeHead;

struct mbnode *MBNodePrevNode(struct mbnode *node)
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
