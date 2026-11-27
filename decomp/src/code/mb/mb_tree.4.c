/* code\mb\mb_tree.c, fourth run: MBRemoveNodeChild and MBRemoveNode.
   MBClearTexscroll before them is parked (docs/matching.md). */
#include "mb/ml_lane.h"
#include "shared/mb_node.h"

extern struct mbnode *MBNodeHead;
extern struct mbnode *MBEmptyNodes;
extern struct mbnode *MBPsysDeletedNodes;
extern struct mbnode *parent_of_remove_node;
extern float MB_tex_shift_node[64][4]; /* uscale, uadd, vscale, vadd; 1e37 marks a free slot */

extern char lbl_0012E1A4[]; /* "Too many UV Scale Add nodes active\n" */

struct mbnode *MBNodePrevNode(struct mbnode *node);
void MBNodeSetParent(struct mbnode *node, struct mbnode *newparent);
void MBRemovePsys(struct mbnode *node);
void MBTreeSetUVIndex(struct mbnode *node, int index, int subtree);
void MBTreeClearUVScaleAdd(struct mbnode *node, int subtree);

/* MBTreeClearUVScaleAdd and MBTreeSetUVIndex (mb_tree.3.c), inlined into
   MBRemoveNodeChild as in the original file; objfix.py drops these copies. */
static void SetUVIndex(struct mbnode *node, int index, int subtree)
{
    if (!node)
        return;
    do {
        if (index == -1) {
            node->flags &= ~0x10000000;
        } else {
            node->tex_shift_idx = index;
            node->flags |= 0x10000000;
        }
        if (subtree && node->child && !(node->child->flags & 0x10))
            MBTreeSetUVIndex(node->child, index, 2);
        if (subtree != 2)
            return;
        do {
            node = node->next;
            if (!node)
                return;
        } while (node->flags & 0x10);
    } while (1);
}

static void ClearUVScaleAdd(struct mbnode *node, int subtree)
{
    if (node->flags & 0x10000000) {
        MB_tex_shift_node[node->tex_shift_idx][0] = 1e37f;
        SetUVIndex(node, -1, subtree);
    }
}

static void MBRemoveNodeChild(struct mbnode *child)
{
    struct mbnode *node;

    while (child) {
        node = child;
        if (node->child)
            MBRemoveNodeChild(node->child);
        ClearUVScaleAdd(node, 1);
        child = child->next;
        if (node->type == 14 && node->data.p) {
            MBNodeSetParent(node, MBPsysDeletedNodes);
            MBRemovePsys(node);
        } else {
            node->type = 0;
            node->child = 0;
            node->parent = 0;
            node->next = MBEmptyNodes;
            MBEmptyNodes = node;
        }
    }
}

struct mbnode *MBRemoveNode(struct mbnode *node, int delchildren)
{
    struct mbnode *parent;
    struct mbnode *prev;
    struct mbnode *n;

    if (!node)
        return 0;
    if (!node->type)
        return 0;
    if (node->flags & 0x10000000)
        MBTreeClearUVScaleAdd(node, 0);
    parent = node->parent;
    parent_of_remove_node = parent;
    if (delchildren) {
        MBRemoveNodeChild(node->child);
        node->child = 0;
    }
    if (node->type == 14 && node->data.p) {
        MBNodeSetParent(node, MBPsysDeletedNodes);
        MBRemovePsys(node);
        return 0;
    }
    if (parent && parent->child == node) {
        if (!node->child) {
            parent->child = node->next;
        } else {
            parent->child = node->child;
            for (n = node->child; n->next; n = n->next)
                n->parent = parent;
            n->parent = parent;
            n->next = node->next;
        }
    } else if (node == MBNodeHead) {
        if (!node->child) {
            MBNodeHead = node->next;
        } else {
            MBNodeHead = node->child;
            for (n = node->child; n->next; n = n->next)
                n->parent = 0;
            n->parent = 0;
            n->next = node->next;
        }
    } else {
        prev = MBNodePrevNode(node);
        if (prev) {
            if (!node->child) {
                prev->next = node->next;
            } else {
                prev->next = node->child;
                parent = prev->parent;
                for (n = node->child; n->next; n = n->next)
                    n->parent = parent;
                n->parent = parent;
                n->next = node->next;
            }
        }
    }
    node->type = 0;
    node->child = 0;
    node->parent = 0;
    node->next = MBEmptyNodes;
    MBEmptyNodes = node;
    return 0;
}

/* MBTreeSetUVScaleAdd, the file's last function, is in mb_tree.11.c. */
