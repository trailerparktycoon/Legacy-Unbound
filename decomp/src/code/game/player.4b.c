/* code\game\player.c, seventh part: 0x63410-0x634D0 (_PlayerProcessScale).
 * _PlayerProcessFamiliar before it is parked: it calls ReplaceTree, which
 * takes register arguments. */
#include "game/player.h"

void MBTreeSetScale(struct mbnode *node, float x, float y, float z);
void MBTreeClearFlags(struct mbnode *node, int flags, int subtree);
void AudioUngrow(int player);

void PlayerProcessScale(struct player *pp, int powerupsok, int oldspecial)
{
    if (pp->alttype == 12) {
        MBTreeSetScale(pp->objgrp.node, 1.6f, 1.6f, 1.6f);
        return;
    }
    if (powerupsok && (pp->atts.special & 0x100)) {
        MBTreeSetScale(pp->objgrp.node, 1.3f, 1.3f, 1.3f);
        return;
    }
    if (pp->lv >= 99) {
        MBTreeSetScale(pp->objgrp.node, 1.2f, 1.2f, 1.2f);
        return;
    }
    MBTreeClearFlags(pp->objgrp.node, 8, 0);
    pp->objgrp.node->scale[0] = 1.0f;
    pp->objgrp.node->scale[1] = 1.0f;
    pp->objgrp.node->scale[2] = 1.0f;
    if (oldspecial & 0x100) {
        AudioUngrow(pp->index);
    }
}
