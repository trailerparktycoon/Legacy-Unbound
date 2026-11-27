/* code\game\sfx.c, tenth part: 0x7A6D0-0x7A7F0 (_DmgFxNodeUpdate). */
struct mbnode;

struct fxnode {
    float mat[4][4];
    float scale[3];             /* 0x40 */
    char pad4c[0x14];
    unsigned int flags;         /* 0x60 */
    char pad64[0x10];
    struct fxnode *owner;       /* 0x74 */
};

extern float unitmat[4][4];

void CopyMat3(float (*src)[4], float (*dst)[4]);
void WYawMat3(float a, float (*m)[4]);
void WPitchMat3(float a, float (*m)[4]);
void MBTreeSetFlags(struct mbnode *node, int flags, int subtree);
void MBTreeClearFlags(struct mbnode *node, int flags, int subtree);

void DmgFxNodeUpdate(struct fxnode *node, float x, float y, float pitch,
                     float yaw, int cone)
{
    float sx, v[3];
    struct fxnode *p;

    if (!node)
        return;
    sx = x * 0.01;
    node->scale[0] = sx;
    node->scale[1] = sx;
    node->scale[2] = y * 0.01;
    if (cone) {
        CopyMat3(unitmat, node->mat);
        WYawMat3(yaw, node->mat);
        WPitchMat3(pitch, node->mat);
        sx = 1.0f;
        v[1] = 1.0f;
        v[2] = 1.0f;
        for (p = node->owner; p; p = p->owner) {
            if (p->flags & 8) {
                sx *= p->scale[0];
                v[1] *= p->scale[1];
                v[2] *= p->scale[2];
            }
        }
        if (sx != 0.0)
            node->scale[0] /= sx;
        if (v[1] != 0.0)
            node->scale[1] /= v[1];
        if (v[2] != 0.0)
            node->scale[2] /= v[2];
        MBTreeClearFlags((struct mbnode *)node, 1, 0);
    } else {
        MBTreeSetFlags((struct mbnode *)node, 1, 0);
    }
}
