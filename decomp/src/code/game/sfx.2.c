/* code\game\sfx.c, second part: 0x79BD0-0x79D50 (SfxDeleteParentedSub to
 * _SfxGetNode, 4 functions). ZeroEffect before it and UpdateFXStreak and
 * SfxSkipItem after it are register-argument statics whose callers are in
 * other parts of the file, so they stay asm. */
#include "game/worldcol.h"

struct mbnode;

/* Effect node as far as these functions use it. */
struct fxnode {
    char pad00[0x74];
    struct fxnode *owner;       /* 0x74 */
    struct fxnode *child;       /* 0x78 */
    struct fxnode *next;        /* 0x7C */
};

#include "shared/objgrp.h"

/* Effects[] entry, 0xF0 bytes. */
struct effect {
    char pad00[0x14];
    struct fxnode *node;        /* 0x14 */
    struct atree atree;         /* 0x18 */
    char pad60[0x38];
    float y;                    /* 0x98 */
    char pad9c[0x20];
    short count;                /* 0xBC */
    char padbe[0x16];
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
extern int lbl_00BAE838;
#define NumEffects lbl_00BAE838

void DeleteEffect(int idx, int flag);
void CopyMat3(float (*a)[4], float (*b)[4]);
void CopyMat4(float (*a)[4], float (*b)[4]);
extern float unitmat[4][4];

static int SfxDeleteParentedSub(int idx, struct fxnode *n, int a2, int a3)
{
    struct effect *e = &Effects[idx];

    while (n) {
        if (e->node->owner == n || (a2 >= 0 && a2 == e->count - 1)) {
            DeleteEffect(idx, 1);
            return 1;
        }
        if (a3 && n->child) {
            if (SfxDeleteParentedSub(idx, n->child, a2, 2))
                return 1;
        }
        if (a3 != 2)
            break;
        n = n->next;
    }
    return 0;
}

void SfxDeleteParented(struct fxnode *node, int a1, int a2)
{
    int i;

    for (i = 0; i < NumEffects; i++) {
        if (Effects[i].node)
            SfxDeleteParentedSub(i, node, a2, a1);
    }
}

void PlaceEffectOnFloor(int idx, float *mat)
{
    struct effect *e = &Effects[idx];

    if (!mat)
        mat = (float *)e->node;
    if (FloorCollide(mat + 12, 0, e->y + 1.0, e->y + 5.0, -10.0f, 1, 0))
    {
        CopyMat4(floor_col.mat, (float (*)[4])mat);
        mat[13] += 0.1;
    }
    else
        CopyMat3(unitmat, (float (*)[4])mat);
}

struct fxnode *SfxGetNode(int idx)
{
    return Effects[idx].node;
}
