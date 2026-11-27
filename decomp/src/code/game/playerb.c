/* code\game\player.c, second part: 0x61800-0x61890 (UpdatePlayerWorldMat,
 * init_got_it). */
#include "game/player.h"

void UpdatePlayerWorldMat(struct player *pp, int offsets)
{
    if (!(pp->anim_flag & 0x20)) {
        UpdateObjWorldMat(&pp->objgrp);
        if (offsets)
            UpdateObjOffsets(&pp->objgrp, pp->coll_offset, pp->attn_offset);
    }
}

void init_got_it(void)
{
    GOT_IT *g = got_it;
    int i;

    for (i = 0; i < 24; i++, g++) {
        g->mode = 0;
        if (g->pic) {
            MBRemoveBlit(g->pic);
            g->pic = 0;
        }
        if (g->bkpic) {
            MBRemoveBlit(g->bkpic);
            g->bkpic = 0;
        }
    }
}
