/* code\mb\mb_util.c */
#include "shared/mb_node.h"

void CopyMat4(float (*src)[4], float (*dst)[4]);
void InvertMat4(float (*src)[4], float (*dst)[4]);
void MulMat4(float (*a)[4], float (*b)[4], float (*dst)[4]);
int MBWorldSphereVisible3(float *center_w3, float radius);

void UnparentMatrix(float (*mat)[4], struct mbnode *pnode)
{
    float tmat[4][4];

    if (pnode) {
        UnparentMatrix(mat, pnode->parent);
        if (!(pnode->flags & 4)) {
            InvertMat4(pnode->mat, tmat);
            MulMat4(tmat, mat, mat);
        } else {
            mat[3][0] -= pnode->mat[3][0];
            mat[3][1] -= pnode->mat[3][1];
            mat[3][2] -= pnode->mat[3][2];
        }
    }
}

int GetWorldMat(struct mbnode *node, float (*mat)[4], float *offset)
{
    int trans_only;

    CopyMat4(node->mat, mat);
    if (offset) {
        mat[3][0] += offset[0];
        mat[3][1] += offset[1];
        mat[3][2] += offset[2];
    }
    trans_only = (node->flags >> 2) & 1;
    for (node = node->parent; node; node = node->parent) {
        if (!(node->flags & 4)) {
            MulMat4(node->mat, mat, mat);
            trans_only = 0;
        } else {
            mat[3][0] += node->mat[3][0];
            mat[3][1] += node->mat[3][1];
            mat[3][2] += node->mat[3][2];
        }
    }
    return trans_only;
}

int PointVisible(float *pt, float rad)
{
    return MBWorldSphereVisible3(pt, rad);
}
