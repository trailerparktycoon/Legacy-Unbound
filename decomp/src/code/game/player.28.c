/* code\game\player.c, twenty-eighth part: 0x66F90-0x67070 (_do_heal_players). */
#include "game/player.h"
#include "mb/ml_fmath.h"

int heal_player(struct player *pp, float amt);
int NewHelp(int num, int pnum, float *pos);
int StartHealFx(float (*mat)[4], int type);

void do_heal_players(float mult, struct player *pp, float (*mat)[4])
{
    int i;
    float amt;
    float v[3];

    if (pp->lv < 75)
        return;
    amt = ((pp->lv - 75) * 0.016 + 0.1) * mult;
    heal_player(pp, amt);
    for (i = 0; i < 4; i++) {
        if (i != pp->index && players[i].state == 1) {
            v[0] = pp->objgrp.worldmat[3][0] - players[i].objgrp.worldmat[3][0];
            v[2] = pp->objgrp.worldmat[3][2] - players[i].objgrp.worldmat[3][2];
            if (fqdist(v[0], v[2]) < pp->atts.magic)
                heal_player(&players[i], amt * 0.5);
        }
    }
    NewHelp(0x93, pp->index, pp->objgrp.worldmat[3]);
    StartHealFx(mat, 0x32);
}
