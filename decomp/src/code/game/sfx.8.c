/* code\game\sfx.c, fourteenth part: 0x7C730-0x7C77F (_StartHealFx). */
struct fxnode {
    float mat[4][4];
};

#include "shared/objgrp.h"

/* Effects[] entry, 0xF0 bytes. */
struct effect {
    char pad00[0x14];
    struct fxnode *node;        /* 0x14 */
    struct atree atree;         /* 0x18 */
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

extern struct effect Effects[];

int StartFXSub(int type, float *pos, float maxlen, int flags, int mbflags);
void CopyMat3(float (*a)[4], float (*b)[4]);

/* Inlined copy of SfxSetMat (sfx.2b.c). */
static void SfxSetMat(int idx, float (*mat)[4], float *pos)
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

int StartHealFx(float (*mat)[4], int type)
{
    int fx = -1;

    if (type >= 0) {
        fx = StartFXSub(type, mat[3], 0, 0, 0x800);
        SfxSetMat(fx, mat, 0);
    }
    return fx;
}
