/* code\mb\mb_tree.c, eleventh run: MBTreeSetUVScaleAdd. It matches only
   with MBTreeSetUVIndex defined ahead of it, as in the original (else the
   slot index is computed before subtree is pushed). Under cl this unit keeps
   a copy, which cc.py drops (mb_tree.3.c owns it); other compilers only see
   the declaration. */
#include "mb/ml_lane.h"
#include "shared/mb_node.h"

extern float MB_tex_shift_node[64][4]; /* uscale, uadd, vscale, vadd; 1e37 marks a free slot */

extern char lbl_0012E1A4[]; /* "Too many UV Scale Add nodes active\n" */

#ifdef _MSC_VER
void MBTreeSetUVIndex(struct mbnode *node, int index, int subtree)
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
#else
void MBTreeSetUVIndex(struct mbnode *node, int index, int subtree);
#endif
void MBTreeClearUVScaleAdd(struct mbnode *node, int subtree);

void MBTreeSetUVScaleAdd(struct mbnode *node, float uscale, float uadd, float vscale, float vadd, int subtree)
{
    float (*slot)[4];

    if (uscale == 1.0 && uadd == 0.0 && vscale == 1.0 && vadd == 0.0) {
        if (node->flags & 0x10000000)
            MBTreeClearUVScaleAdd(node, subtree);
        return;
    }
    if (node->flags & 0x10000000)
        MB_tex_shift_node[node->tex_shift_idx][0] = 1e37f;
    slot = &MB_tex_shift_node[63];
    while (slot != MB_tex_shift_node) {
        slot--;
        if ((*slot)[0] > 1e36) {
            (*slot)[0] = uscale;
            (*slot)[1] = uadd;
            (*slot)[2] = vscale;
            (*slot)[3] = vadd;
            if (uscale > 1e36)
                (*slot)[0] = 1e36f;
            MBTreeSetUVIndex(node, slot - MB_tex_shift_node, subtree);
            return;
        }
    }
    Errorf(lbl_0012E1A4);
}
