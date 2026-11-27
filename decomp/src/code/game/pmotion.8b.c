/* code\game\pmotion.c (PMOTION.OBJ), 0x6C500-0x6C880: _PlayerCollideEnemies. */
/* Non-matching unit (nonmatching.txt), from the matching pmotion-08 draft: 848 of 884 bytes. The enemy loop matches
 * the original; the tail differs in register choice: the original reloads ppos
 * into ebx after the grid loop and keeps the CritterLineCollide result in a stack
 * slot, ours keeps it in ebx. */
#include <math.h>
#include "shared/player.h"
#include "shared/enemy.h"
#include "game/critter.h"
#include "shared/playercontrol.h"

extern struct enemy enemies[];
extern int lbl_00BD4C40;

float fqdist(float x, float y);
int LineCylinderCollide(float *ppos, float *startp, float *endp, float *resp,
                        float rad, float hheight, int towards);
void StartEnemyGrid(float *pos, float rad);
int NextGridEnemy(void);
int FastWallCollide(float *startp, float *endp, float *collp, int nocol);
void CritterCollideStart(float *pos, float rad, struct crit_inst *skip);
struct crit_inst *CritterLineCollide(float *p1, float *p2, float *colp, float rad,
                                     int id, float hittime, int flag);

int PlayerCollideEnemies(struct player *pp, float *ppos, float *npos, float *colp,
                         float prad, float phheight)
{
    struct crit_inst *cr;
    int best = -1;
    int colnum = 0;
    float mindist = 0;
    float rad;
    float hheight;
    float tcol[3];
    float dpos[3];
    float dist;
    float t;
    int e;
    struct enemy *en;
    float tpos[3];
    float tvec[3];
    int erad;

    StartEnemyGrid(npos, prad);
    while ((e = NextGridEnemy()) >= 0) {
        en = &enemies[e];
        if (en->state != 1 && en->state != 6 && !(en->state == 8 && lbl_00BD4C40))
            continue;
        if (en->type == 0x1f)
            continue;
        t = en->rad;
        rad = t + prad;
        hheight = phheight + en->hht;
        dpos[0] = en->objgrp.coll_pos[0] - npos[0];
        dpos[1] = en->objgrp.coll_pos[1] - npos[1];
        dpos[2] = en->objgrp.coll_pos[2] - npos[2];
        if (!(dpos[0] * dpos[0] + dpos[2] * dpos[2] < rad * rad))
            continue;
        if (!(fabs(dpos[1]) < en->hht))
            continue;
        if (!LineCylinderCollide(en->objgrp.coll_pos, ppos, npos, tcol, rad, hheight, 1))
            continue;
        tpos[0] = tcol[0] - npos[0];
        tpos[2] = tcol[2] - npos[2];
        dist = fqdist(tpos[0], tpos[2]);
        if (best < 0 || dist < mindist) {
            mindist = dist;
            best = e;
            colp[0] = tcol[0];
            colp[1] = tcol[1];
            colp[2] = tcol[2];
        }
        colnum++;
    }
    if (best >= 0 && FastWallCollide(ppos, enemies[best].objgrp.coll_pos, 0, 0))
        best = -1;
    CritterCollideStart(npos, prad, 0);
    cr = CritterLineCollide(ppos, npos, tcol, prad, -1, 0, 2);
    if (cr && !(cr->type->desc->etype == 4
                && (pp->damagetype & 0x8000))) {
        tpos[0] = tcol[0] - npos[0];
        tpos[2] = tcol[2] - npos[2];
        dist = fqdist(tpos[0], tpos[2]);
        if (best < 0 || dist < mindist) {
            best = cr->index | 0x10000;
            colp[0] = tcol[0];
            colp[1] = tcol[1];
            colp[2] = tcol[2];
        }
        colnum++;
    }
    if (best < 0) {
        colp[0] = ppos[0];
        colp[1] = ppos[1];
        colp[2] = ppos[2];
        return best;
    }
    if (PlayerControl[pp->index].autoattack == 0) {
        if (colnum == 1) {
            if (best >= 0x10000) {
                cr = &CritterInsts[best & 0xffff];
                tvec[0] = npos[0] - cr->objgrp.coll_pos[0];
                tvec[2] = npos[2] - cr->objgrp.coll_pos[2];
                erad = (int)cr->type->rad;
            } else {
                en = &enemies[best];
                tvec[0] = npos[0] - en->objgrp.coll_pos[0];
                tvec[2] = npos[2] - en->objgrp.coll_pos[2];
                erad = (int)en->rad;
            }
            dist = fqdist(tvec[0], tvec[2]);
            if (dist > 0.001) {
                t = (erad + prad - dist) / dist;
                colp[0] = tvec[0] * t + npos[0];
                colp[1] = 0.0f * t + npos[1];
                colp[2] = tvec[2] * t + npos[2];
                return best;
            }
        }
        colp[0] = ppos[0];
        colp[1] = ppos[1];
        colp[2] = ppos[2];
    }
    return best;
}
