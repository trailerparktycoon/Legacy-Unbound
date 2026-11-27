/* code\game\sfx.c, part 24: 0x7C6A0-0x7C730 (_StartDeathFX). Like the
 * original, it sets the slot's minendtime even when StartFXSub found no
 * slot (fx -1). */
#include "sfx_24_whole.h"

int StartDeathFX(struct mbnode *parent, int lvl, int mbflags)
{
    int fx = StartFXSub(0x5f + (lvl == 2), 0, 10.0f, 0, mbflags | 0x800);

    if (fx >= 0) {
        struct effect *e = &Effects[fx];

        MBNodeSetParent(e->node, parent);
        if (e->atree.root)
            MBTreeSetFlags(e->atree.root->node, 0x10, 0);
    }
    /* With no slot (fx -1) the original writes Effects[-1], the Xbox's
     * neighbour; other builds have a different neighbour there, so skip it. */
#if !defined(_M_IX86) && !defined(__i386__)
    if (fx >= 0)
#endif
        Effects[fx].minendtime = ATime + 0.5;
    return fx;
}
