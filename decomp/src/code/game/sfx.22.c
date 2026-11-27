/* code\game\sfx.c, part 22: 0x7C050-0x7C130 (_StartComboFX). _StartBlockFX (0x7C130) is parked:
 * the original pushes esi before ebx and loads the node after the type store;
 * cl pushes ebx first and loads the node before the colour (draft under #if 0). */
struct atreeheader;
struct mbnode;

/* Effect headers: 12 bytes each. */
struct fxhdr {
    struct atreeheader *hdr;
    int zmod;
    int alpha;
};

/* Effects[] entry. */
#include "game/effect.h"

extern struct fxhdr EffectHeaders[0xda];
extern struct effect Effects[];

extern int lbl_001275C8;
extern int lbl_001275B8[];
extern unsigned int streak_color[4];
extern float light_color[];
extern int pclr_idx[4];

void MBTreeSetColor(struct mbnode *node, unsigned int color, int subtree);
void MBTreeSetAmbientAdd(struct mbnode *node, int ambient, int subtree);
void MBNodeSetParent(struct mbnode *node, struct mbnode *parent);
void MBTreeSetFlags(struct mbnode *node, int flags, int subtree);
void SfxSetLight(int idx, float light, float *v);
int StartFXSub(int type, float *pos, float maxlen, int flags, int mbflags);
int StartFXTree(struct atreeheader *hdr, float *pos, float maxlen, int flags,
                int mbflags);
void MBTreeSetZMod(struct mbnode *node, int zmod, int subtree);
void MBTreeSetAlpha(struct mbnode *node, int alpha, int subtree);

int StartComboFX(float *pos, int combo, int plyr)
{
    int fx = -1;

    if (plyr >= 0) {
        fx = StartFXSub(lbl_001275C8, pos, 0, 0, 0x80980);
        if (fx >= 0) {
            MBTreeSetColor(Effects[fx].node, streak_color[plyr], 1);
            MBTreeSetAmbientAdd(Effects[fx].node, 0x1ff, 1);
            SfxSetLight(fx, 10.0f, &light_color[pclr_idx[plyr] * 3]);
        }
    }
    if (combo >= 0) {
        fx = StartFXSub(lbl_001275B8[combo], pos, 0, 0, 0x400880);
        if (fx >= 0)
            MBTreeSetAmbientAdd(Effects[fx].node, 0x1ff, 1);
    }
    return fx;
}

#if 0
/* players[] entry, 0x6140 bytes; only the fields used here. */
struct fxplayer {
    int pad00;
    int color;                  /* 0x04 */
    char pad08[0x6c];
    struct mbnode *node;        /* 0x74 */
    char pad78[0x6140 - 0x78];
};
extern struct fxplayer players[4];

int StartBlockFX(int plyr, float f)
{
    int fx = -1;
    struct fxhdr *h = &EffectHeaders[66];
    unsigned int col;

    if (h->hdr) {
        fx = StartFXTree(h->hdr, 0, f, 0, 0x80980);
        if (fx >= 0) {
            MBTreeSetZMod(Effects[fx].node, h->zmod, 1);
            MBTreeSetAlpha(Effects[fx].node, h->alpha, 1);
            MBTreeSetColor(Effects[fx].node,
                           (col = streak_color[players[plyr].color],
                            Effects[fx].type = 0x42, col), 1);
            MBTreeSetAlpha(Effects[fx].node, 0x40, 1);
            MBNodeSetParent(Effects[fx].node, players[plyr].node);
            if (Effects[fx].atree.root)
                MBTreeSetFlags(Effects[fx].atree.root->node, 0x10, 0);
        }
    }
    return fx;
}
#endif
