/* code\game\sfx.c: 0x7C130-0x7C210 (_StartBlockFX), on game/effect.h's
 * struct effect and shared/player.h. Not matching (nonmatching.txt), 224 of
 * 219 bytes: the original pushes esi before ebx (ours pushes ebx first) and
 * loads the node for MBTreeSetColor after the type store; ours loads it
 * first. The rest is the same. */
#include "sfx_24_whole.h"
#include "shared/player.h"

extern unsigned int streak_color[4];

void MBTreeSetColor(struct mbnode *node, unsigned int color, int subtree);

int StartBlockFX(int plyr, float f)
{
    int fx = -1;

    if (EffectHeaders[66].hdr) {
        fx = StartFXTree(EffectHeaders[66].hdr, 0, f, 0, 0x80980);
        if (fx >= 0) {
            MBTreeSetZMod(Effects[fx].node, EffectHeaders[66].zmod, 1);
            MBTreeSetAlpha(Effects[fx].node, EffectHeaders[66].alpha, 1);
            Effects[fx].type = 0x42;
            MBTreeSetColor(Effects[fx].node, streak_color[players[plyr].plyr_color], 1);
            MBTreeSetAlpha(Effects[fx].node, 0x40, 1);
            MBNodeSetParent(Effects[fx].node, players[plyr].objgrp.node);
            if (Effects[fx].atree.root)
                MBTreeSetFlags(Effects[fx].atree.root->node, 0x10, 0);
        }
    }
    return fx;
}
