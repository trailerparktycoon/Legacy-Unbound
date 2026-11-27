/* code\game\enemy.c, continued: 0x3F8A0-0x3F9B0 (EnemyCollidePlayer).
 * enemy.19.c comes first for the register-argument get_actual_closest_player
 * (e in esi); cc.py drops its functions. Its EnemyCollidePlayer stand-in is
 * renamed to EnemyCollideEnemy, a symbol outside this range, so objfix drops
 * it too. EnemyCollideEnemy and do_enemy_attack are enemy.7.c's and
 * enemy.7b.c's. Declaring mindist and res first gives the original frame
 * (cl otherwise homes mindist in idx's argument slot). */
#define EnemyCollidePlayer EnemyCollideEnemy
#include "enemy.19.c"
#undef EnemyCollidePlayer

int EnemyCollidePlayer(int idx, int checkall, float *ppos, float *npos,
                       float erad, float ehheight)
{
    float mindist = 100000.0f;
    int res = -1;
    struct enemy *e = &enemies[idx];
    float tpos[3];
    float colp[3];
    int i, start, end;
    struct player *p;
    float d;

    if (checkall) {
        start = 0;
        end = 3;
    } else {
        if (e->closest < 0)
            return res;
        end = get_actual_closest_player(e);
        start = end;
    }
    for (i = start, p = &players[start]; i <= end; i++, p++) {
        if (p->state != 1)
            continue;
        if (LineCylinderCollide(p->objgrp.coll_pos, ppos, npos, colp,
                                erad + p->rad, ehheight + p->hht, 1)) {
            tpos[0] = colp[0] - npos[0];
            tpos[2] = colp[2] - npos[2];
            d = fqdist(tpos[0], tpos[2]);
            if (d < mindist) {
                mindist = d;
                res = i;
            }
        }
    }
    return res;
}
