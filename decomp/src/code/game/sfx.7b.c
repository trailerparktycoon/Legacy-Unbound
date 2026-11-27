/* code\game\sfx.c, fourteenth part: 0x7C3B0-0x7C4D1 (_StartGemFX, _StartGenFX
 * and _StartEnemyAtkFX). _StartBagFX before it is parked. */
struct atreeheader;
struct fxnode;

/* Effect headers: 12 bytes each. */
struct fxhdr {
    struct atreeheader *hdr;
    int zmod;
    int alpha;
};

#include "shared/objgrp.h"

/* Effects[] entry, 0xF0 bytes. */
struct effect {
    char pad00[0x14];
    struct fxnode *node;        /* 0x14 */
    union {
        struct fxnode **sub;    /* 0x18: atree.root */
        struct atree atree;
    };
    int type;                   /* 0x60 */
    char pad64[0x70];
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

extern struct fxhdr EffectHeaders[0xda];
extern struct effect Effects[];

extern int lbl_001275C8;
extern int lbl_001275B8[];
extern unsigned int streak_color[4];
extern float light_color[];
extern int pclr_idx[4];

void MBTreeSetColor(struct fxnode *node, unsigned int color, int subtree);
void MBTreeSetAmbientAdd(struct fxnode *node, int ambient, int subtree);
void MBNodeSetParent(struct fxnode *node, struct mbnode *parent);
void MBTreeSetFlags(struct fxnode *node, int flags, int subtree);
void SfxSetLight(int idx, float light, float *v);
int StartFXSub(int type, float *pos, float maxlen, int flags, int mbflags);
int StartFXTree(struct atreeheader *hdr, float *pos, float maxlen, int flags,
                int mbflags);
void MBTreeSetZMod(struct fxnode *node, int zmod, int subtree);
void MBTreeSetAlpha(struct fxnode *node, int alpha, int subtree);

int StartGemFX(float *pos, int kind)
{
    int fx;
    struct fxhdr *h;

    if (kind == 0x400) {
        fx = -1;
        h = &EffectHeaders[79];
        if (h->hdr) {
            fx = StartFXTree(h->hdr, pos, 0, 0, 0x80880);
            if (fx >= 0) {
                MBTreeSetZMod(Effects[fx].node, h->zmod, 1);
                MBTreeSetAlpha(Effects[fx].node, h->alpha, 1);
                Effects[fx].type = 0x4f;
            }
        }
        return fx;
    }
    if (kind == 0x100)
        return StartFXSub(0x4e, pos, 0, 0, 0x80880);
    return StartFXSub(kind + 0x45, pos, 0, 0, 0x80880);
}

int StartGenFX(float *pos, int type)
{
    if (type >= 1 && type <= 3) {
        type--;
        if (EffectHeaders[type + 81].hdr)
            return StartFXSub(type + 0x51, pos, 0, 0, 0x800);
    }
    return -1;
}

int StartEnemyAtkFX(float *pos, int type)
{
    if (!EffectHeaders[type + 86].hdr)
        return -1;
    return StartFXSub(type + 0x56, pos, 0, 0, 0x800);
}
