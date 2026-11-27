/* code\mb\mb_tree.c, third run: MBTreeSetZMod to MBTreeClearUVScaleAdd. */
#include "shared/mb_node.h"

extern float MB_tex_shift_node[64][4]; /* uscale, uadd, vscale, vadd; 1e37 marks a free slot */

/* The MBTreeSet* functions set one member on node and, with subtree, on
   its children (subtree 1), or on its children and later siblings (2),
   skipping nodes with flag 0x10. */
void MBTreeSetZMod(struct mbnode *node, int zmod, int subtree)
{
    if (!node)
        return;
    do {
        node->zmod = zmod;
        if (subtree && node->child && !(node->child->flags & 0x10))
            MBTreeSetZMod(node->child, zmod, 2);
        if (subtree != 2)
            return;
        do {
            node = node->next;
            if (!node)
                return;
        } while (node->flags & 0x10);
    } while (1);
}

void MBTreeSetAlpha(struct mbnode *node, int alpha, int subtree)
{
    if (!node)
        return;
    do {
        node->alpha = 255 - alpha;
        if (alpha > 0)
            node->flags |= 0x200;
        else
            node->flags &= ~0x200;
        if (subtree && node->child && !(node->child->flags & 0x10))
            MBTreeSetAlpha(node->child, alpha, 2);
        if (subtree != 2)
            return;
        do {
            node = node->next;
            if (!node)
                return;
        } while (node->flags & 0x10);
    } while (1);
}

int MBTreeGetAlpha(struct mbnode *node)
{
    return 255 - node->alpha;
}

void MBTreeSetZsortAdd(struct mbnode *node, float zsort_add, int subtree)
{
    if (!node)
        return;
    do {
        node->zsort_add = zsort_add;
        if (subtree && node->child && !(node->child->flags & 0x10))
            MBTreeSetZsortAdd(node->child, zsort_add, 2);
        if (subtree != 2)
            return;
        do {
            node = node->next;
            if (!node)
                return;
        } while (node->flags & 0x10);
    } while (1);
}

void MBTreeSetAltTex(struct mbnode *node, int texchangeidx, int texaltidx, int subtree)
{
    if (!node)
        return;
    do {
        node->texchangeidx = texchangeidx;
        node->texaltidx = texaltidx;
        if (subtree && node->child && !(node->child->flags & 0x10))
            MBTreeSetAltTex(node->child, texchangeidx, texaltidx, 2);
        if (subtree != 2)
            return;
        do {
            node = node->next;
            if (!node)
                return;
        } while (node->flags & 0x10);
    } while (1);
}

void MBTreeSetAmbientAdd(struct mbnode *node, int ambientadd, int subtree)
{
    if (!node)
        return;
    do {
        node->ambient_add = ambientadd;
        if (subtree && node->child && !(node->child->flags & 0x10))
            MBTreeSetAmbientAdd(node->child, ambientadd, 2);
        if (subtree != 2)
            return;
        do {
            node = node->next;
            if (!node)
                return;
        } while (node->flags & 0x10);
    } while (1);
}

void MBTreeSetColor(struct mbnode *node, unsigned int color, int subtree)
{
    if (!node)
        return;
    do {
        node->color = color;
        node->flags |= 0x100;
        if (subtree && node->child && !(node->child->flags & 0x10))
            MBTreeSetColor(node->child, color, 2);
        if (subtree != 2)
            return;
        do {
            node = node->next;
            if (!node)
                return;
        } while (node->flags & 0x10);
    } while (1);
}

void MBTreeSetScale(struct mbnode *node, float scalex, float scaley, float scalez)
{
    if (node) {
        node->flags |= 8;
        node->scale[0] = scalex;
        node->scale[1] = scaley;
        node->scale[2] = scalez;
    }
}

void MBTreeSetFlags(struct mbnode *node, int flags, int subtree)
{
    if (!node)
        return;
    do {
        node->flags |= flags;
        if (subtree && node->child && !(node->child->flags & 0x10))
            MBTreeSetFlags(node->child, flags, 2);
        if (subtree != 2)
            return;
        do {
            node = node->next;
            if (!node)
                return;
        } while (node->flags & 0x10);
    } while (1);
}

void MBTreeClearFlags(struct mbnode *node, int flags, int subtree)
{
    if (!node)
        return;
    do {
        node->flags &= ~flags;
        if (subtree && node->child && !(node->child->flags & 0x10))
            MBTreeClearFlags(node->child, flags, 2);
        if (subtree != 2)
            return;
        do {
            node = node->next;
            if (!node)
                return;
        } while (node->flags & 0x10);
    } while (1);
}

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

void MBTreeClearUVScaleAdd(struct mbnode *node, int subtree)
{
    if (node->flags & 0x10000000) {
        MB_tex_shift_node[node->tex_shift_idx][0] = 1e37f;
        MBTreeSetUVIndex(node, -1, subtree);
    }
}

/* MBClearTexscroll is parked (docs/matching.md): the original keeps pbg_p
   on the stack and 0xFFBF in ebx; ours allocates registers differently. The
   ROMTEX temp and the cast give the word-sized and with the hoisted mask (a
   plain &= ~0x40 becomes a byte and); the model local keeps model_p in a
   register across the store. Ours still keeps &info[i] in esi and aligns the
   inner loop. The draft is under MB_TREE_DRAFTS, which mb_tree.3b.c defines. */
#ifdef MB_TREE_DRAFTS
void MBClearTexscroll(void)
{
    PBGLOBAL *pbg_p = pbg;
    int i;
    unsigned int j;
    MBV_MODEL *model;
    ROMTEX *tex;

    for (i = 0; i < ((MBV_MODEL *)pbg_p->model_p)->count; i++) {
        model = (MBV_MODEL *)pbg_p->model_p;
        if (!model->info[i].unready) {
            for (j = 0; j < model->info[i].header->romtex_cnt; j++) {
                tex = &model->info[i].header->romtexs[j];
                tex->Flags = (unsigned short)(tex->Flags & ~0x40);
            }
        }
    }
}
#endif
