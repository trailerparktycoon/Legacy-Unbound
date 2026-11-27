/* code\game\atree.c, AtreeDelete (0x16480-0x16550), between atree.c and
 * atree_5.c. Non-matching: from the atree chain's atree_whole.c, where the
 * inlined AtreeRemoveNode is one `mov ecx, ebx` off (docs/matching.md,
 * Parked). AtreeRemoveNodeSub takes a register argument in the original;
 * this unit calls it as a plain function, which is fine off the Xbox. */
#include "game/atree.h"

void AtreeRemoveNodeChild(struct anode *child);
void AtreeRemoveNodeSub(struct anode *anode);

static __inline struct anode *AtreeRemoveNode(struct anode *anode, struct anode *root)
{
    struct anode *prev;
    struct anode *n;

    AtreeRemoveNodeChild(anode->child);
    if (anode->parent && anode->parent->child == anode) {
        anode->parent->child = anode->next;
    } else if (anode == root) {
        root = anode->next;
    } else {
        prev = 0;
        if (anode->parent == 0) {
            for (n = root; n && n->next; n = n->next)
                if (n->next == anode) {
                    prev = n;
                    break;
                }
        } else {
            n = anode->parent->child;
            if (n != anode) {
                while (n->next != anode)
                    n = n->next;
                prev = n;
            }
        }
        if (prev)
            prev->next = anode->next;
    }
    AtreeRemoveNodeSub(anode);
    return root;
}

void AtreeDelete(struct atree *atree)
{
    struct anode *anode = atree->root;
    struct anode *root = anode;
    struct anode *next;

    while (anode) {
        next = anode->next;
        root = AtreeRemoveNode(anode, root);
        anode = next;
    }
    atree->root = 0;
}
