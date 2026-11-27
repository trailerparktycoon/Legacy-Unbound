/* code\game\sfx.c, part 23: 0x7C280-0x7C3B0 (_StartBagFX). */
struct atreeheader;
struct mbnode;

struct fxhdr {
    struct atreeheader *hdr;
    int zmod;
    int alpha;
};

/* Effects[] entry. */
#include "game/effect.h"
#include "shared/gdl_int.h"

extern struct fxhdr EffectHeaders[0xda];
extern struct effect Effects[];
extern float uvector[4];

float Random(float max);
int StartFXTree(struct atreeheader *hdr, float *pos, float maxlen, int flags,
                int mbflags);
void MBTreeSetZMod(struct mbnode *node, int zmod, int subtree);
void MBTreeSetAlpha(struct mbnode *node, int alpha, int subtree);
void SfxSetPhysics(int idx, float *vel, float *pyrvel, float weight, float colrad);

int StartBagFX(float *pos, float speed, int owner)
{
    float vel[3];
    float pyr[3];
    int fx;
    struct fxhdr *h = &EffectHeaders[68];

    if (speed <= 0.0)
        speed = 20.0f;
    vel[0] = uvector[0] * speed;
    vel[1] = uvector[1] * speed;
    vel[2] = uvector[2] * speed;
    pyr[0] = Random(1.0471976f) + 0.26179938783333334;
    pyr[1] = 0;
    pyr[2] = 0;
    fx = -1;
    if (h->hdr) {
        fx = StartFXTree(h->hdr, pos, 3.0f, 0x200004, 0);
        if (fx >= 0) {
            MBTreeSetZMod(Effects[fx].node, h->zmod, 1);
            MBTreeSetAlpha(Effects[fx].node, h->alpha, 1);
            Effects[fx].type = 0x44;
            Effects[fx].fxhit = 0x45;
            Effects[fx].hit_audio = 0;
            Effects[fx].wall_sound = 0;
        }
    }
    SfxSetPhysics(fx, vel, pyr, 50.0f, 1.0f);
    /* As in StartDeathFX (sfx.24.c): no Effects[-1] write off the Xbox. */
#if !defined(_M_IX86) && !defined(__i386__)
    if (fx >= 0)
#endif
        Effects[fx].additem = (struct item *)(intptr_t)owner; /* the owner, in the PDB's additem slot */
    return fx;
}
