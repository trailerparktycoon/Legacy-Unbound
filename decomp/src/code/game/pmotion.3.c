/* code\game\pmotion.c (PMOTION.OBJ), 0x6C880-0x6D450. */
#include "shared/player.h"

float fqdist(float x, float y);
int LineCylinderCollide(float *ppos, float *startp, float *endp, float *resp,
                        float rad, float hheight, int towards);

int PlayerCollidePlayers(struct player *p, float *startp, float *endp, float *resp,
                          float rad, float hheight, int first)
{
    int best = -1;
    float bestdist = 0;
    int i;
    struct player *pp;
    float tmp[3];
    float d[3];
    float dist;
    float t;
    float r;
    float a[3], b[3];

    for (i = 0; i < 4; i++) {
        pp = &players[i];
        if (i == p->index)
            continue;
        if (pp->state != 1 && pp->state != 4)
            continue;
        if (pp->anim_flag & 0x20)
            continue;
        a[0] = pp->objgrp.coll_pos[0] - startp[0];
        a[2] = pp->objgrp.coll_pos[2] - startp[2];
        b[0] = endp[0] - startp[0];
        b[2] = endp[2] - startp[2];
        if (b[2] * a[2] + b[0] * a[0] < 0)
            continue;
        r = rad + pp->rad;
        if (!LineCylinderCollide(pp->objgrp.coll_pos, startp, endp, tmp, r, hheight, 1))
            continue;
        d[0] = tmp[0] - endp[0];
        d[2] = tmp[2] - endp[2];
        dist = fqdist(d[0], d[2]);
        if (best < 0 || dist < bestdist) {
            best = i;
            bestdist = dist;
        }
        if (first)
            break;
    }
    if (best >= 0) {
        pp = &players[best];
        d[0] = endp[0] - pp->objgrp.coll_pos[0];
        d[2] = endp[2] - pp->objgrp.coll_pos[2];
        dist = fqdist(d[0], d[2]);
        if (dist > 0.001) {
            t = (rad + pp->rad - dist) / dist;
            resp[0] = d[0] * t + endp[0];
            resp[1] = 0.0f * t + endp[1];
            resp[2] = d[2] * t + endp[2];
        } else {
            resp[0] = startp[0];
            resp[1] = startp[1];
            resp[2] = startp[2];
        }
    }
    return best;
}
