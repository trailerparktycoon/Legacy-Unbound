/* code\game\pmotion.c (PMOTION.OBJ), 0x6DD90-0x6DE00. */
#include "shared/player.h"

void PushPlayer(int pnum, float *dpos)
{
    struct player *p = &players[pnum];

    if (!(p->anim_flag & 4)) {
        p->push_next[0] = 0;
        p->push_next[1] = 0;
        p->push_next[2] = 0;
    }
    p->push_next[0] += dpos[0];
    p->push_next[1] = dpos[1] + p->push_next[1];
    p->push_next[2] = dpos[2] + p->push_next[2];
    p->anim_flag |= 4;
}
