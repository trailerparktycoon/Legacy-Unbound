/* code\game\sfx.c, twelfth part: 0x7BD40-0x7BE90 (_StartMagicPlayerFX and
 * _StartMagicHealFX). _StartMagicFX and _StartThrowMagicFX before it are
 * parked (the scale local takes the dead type argument slot). */
struct atreeheader;

/* Effect node as far as these functions use it. */
struct fxnode {
    char pad00[0x40];
    float scale[3];             /* 0x40 */
};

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
    struct atree atree;         /* 0x18 */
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

int StartFXTree(struct atreeheader *hdr, float *pos, float maxlen, int flags,
                int mbflags);
void MBTreeSetFlags(struct fxnode *node, int flags, int subtree);
void MBTreeSetZMod(struct fxnode *node, int zmod, int subtree);
void MBTreeSetAlpha(struct fxnode *node, int alpha, int subtree);

int StartMagicPlayerFX(float *pos)
{
    int fx = -1;
    struct fxhdr *h = &EffectHeaders[34];

    if (h->hdr) {
        fx = StartFXTree(h->hdr, pos, 0, 0, 0x880);
        if (fx >= 0) {
            MBTreeSetZMod(Effects[fx].node, h->zmod, 1);
            MBTreeSetAlpha(Effects[fx].node, h->alpha, 1);
            Effects[fx].type = 0x22;
        }
    }
    return fx;
}

int StartMagicHealFX(float *pos, float size)
{
    float scale = size * 0.03125;
    int fx = -1;
    struct fxhdr *h = &EffectHeaders[51];
    struct effect *e;

    if (h->hdr) {
        fx = StartFXTree(h->hdr, pos, 0, 0, 0x880);
        if (fx >= 0) {
            MBTreeSetZMod(Effects[fx].node, h->zmod, 1);
            MBTreeSetAlpha(Effects[fx].node, h->alpha, 1);
            Effects[fx].type = 0x33;
        }
    }
    if (scale > 1.0)
        scale = 1.0f;
    e = &Effects[fx];
    if (e->node) {
        MBTreeSetFlags(e->node, 8, 0);
        e->node->scale[0] = scale;
        e->node->scale[1] = scale;
        e->node->scale[2] = scale;
    }
    return fx;
}
