/* code\game\sfx.c, thirteenth part: 0x7C210-0x7C27F (_StartEnterFX).
 * _StartComboFX and _StartBlockFX before it are parked (register allocation
 * of the effect index / pointer differs). */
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

int StartEnterFX(float *pos)
{
    int fx = -1;
    struct fxhdr *h = &EffectHeaders[67];

    if (h->hdr) {
        fx = StartFXTree(h->hdr, pos, 0, 0, 0x80880);
        if (fx >= 0) {
            MBTreeSetZMod(Effects[fx].node, h->zmod, 1);
            MBTreeSetAlpha(Effects[fx].node, h->alpha, 1);
            Effects[fx].type = 0x43;
        }
    }
    return fx;
}
