/* code\game\sfx.c, third part: 0x7A0F0-0x7A1D0 (ScaleFX, SfxSetParent and
 * SfxSetMat). */
struct fxnode;

#include "shared/objgrp.h"

/* Effects[] entry, 0xF0 bytes. */
struct effect {
    char pad00[0x14];
    struct fxnode *node;        /* 0x14 */
    union {
        struct fxnode *tree;    /* 0x18: atree.root */
        struct atree atree;
    };
    char pad60[0x74];
    void *streak;               /* 0xd4 */
    char padD8[8];
    void *dmgdebug;             /* 0xe0 */
    void *targetnode;           /* 0xe4 */
    char padE8[4];
    void *additem;              /* 0xec */
};
#if !defined(__LP64__) && !defined(_WIN64)
typedef char effect_size_check[sizeof(struct effect) == 0xF0 ? 1 : -1];
#endif

/* Effect node: matrix at 0, scale at 0x40. */
struct fxnode {
    float mat[4][4];
    float scale[3];             /* 0x40 */
};

extern struct effect Effects[];

void MBNodeSetParent(struct fxnode *node, struct fxnode *newparent);
void MBTreeSetFlags(struct fxnode *node, int flags, int subtree);
void CopyMat3(float (*a)[4], float (*b)[4]);

void ScaleFX(int idx, float x, float y, float z)
{
    struct effect *e = &Effects[idx];

    if (e->node) {
        MBTreeSetFlags(e->node, 8, 0);
        e->node->scale[0] = x;
        e->node->scale[1] = y;
        e->node->scale[2] = z;
    }
}

void SfxSetParent(int idx, struct fxnode *parent)
{
    struct effect *e;
    struct fxnode **tree;

    if (idx < 0)
        return;
    e = &Effects[idx];
    MBNodeSetParent(e->node, parent);
    tree = (struct fxnode **)e->tree;
    if (tree)
        MBTreeSetFlags(*tree, 0x10, 0);
}

void SfxSetMat(int idx, float (*mat)[4], float *pos)
{
    struct effect *e;

    if (idx < 0)
        return;
    e = &Effects[idx];
    if (mat)
        CopyMat3(mat, e->node->mat);
    if (pos) {
        e->node->mat[3][0] = pos[0];
        e->node->mat[3][1] = pos[1];
        e->node->mat[3][2] = pos[2];
    }
}
