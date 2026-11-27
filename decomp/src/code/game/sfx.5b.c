/* code\game\sfx.c, ninth part: 0x7B0B0-0x7B150 (_StartFXSub). */
struct mbnode;
struct atreeheader;

/* Effect headers: 12 bytes each. */
struct fxhdr {
    struct atreeheader *hdr;
    int zmod;
    int alpha;
};

#include "game/effect.h"

extern struct fxhdr EffectHeaders[0xda];
extern struct effect Effects[];
extern char lbl_001277E8[];

int StartFXTree(struct atreeheader *hdr, float *pos, float maxlen, int flags,
                int mbflags);
void MBTreeSetZMod(struct mbnode *node, int zmod, int subtree);
void MBTreeSetAlpha(struct mbnode *node, int alpha, int subtree);
void AudioEndGame(char *msg, int arg);

int StartFXSub(int type, float *pos, float maxlen, int flags, int mbflags)
{
    int fx = -1;
    struct fxhdr *h;

    if (type < 0 || type >= 0xda) {
        AudioEndGame(lbl_001277E8, type);
        return -1;
    }
    h = &EffectHeaders[type];
    if (h->hdr) {
        fx = StartFXTree(h->hdr, pos, maxlen, flags, mbflags);
        if (fx >= 0) {
            MBTreeSetZMod(Effects[fx].node, h->zmod, 1);
            MBTreeSetAlpha(Effects[fx].node, h->alpha, 1);
            Effects[fx].type = type;
        }
    }
    return fx;
}
