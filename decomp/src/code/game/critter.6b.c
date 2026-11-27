/* code\game\critter.c, 0x348E0-0x34BC0 (_CritterGetTargetSub), on struct
 * crit_inst's fields. Not matching: all but the prologue is the original's.
 * The original pushes only ebx and esi before the state test and has its own
 * early `return 2e21f` epilogue, then pushes ebp and edi; cl here pushes ebp
 * at entry and shares one epilogue with the tail's 2e21f returns (pop order
 * follows). Tried an enclosing if, returning mindist early. */
#include "game/critter.h"

extern float NormalVector(float *v);
extern float fqdist(float x, float z);

float CritterGetTargetSub(struct crit_inst *critter, float *pos, float *facedir, float maxdp,
                          float maxdist, float *resdir)
{
    struct crit_type *type = critter->type;
    struct crit_colnode_inst *tgt;
    float mintdist = 2e21f;
    float tdir[4];
    float dist;
    float mindist = 2e21f;
    float dp;
    float dpscale;
    float q;
    float thr;
    float t;
    int i;

    if (maxdist > 0.0)
        dpscale = (1.0 - maxdp) / maxdist;
    else
        dpscale = 0.0f;
    if (critter->health <= 0.0f || critter->state < 2)
        return 2e21f;
    if (type->flags & 2) {
        for (i = 0; i < type->ncolnodes; i++) {
            tgt = &critter->colnodes[i];
            if (!tgt->mbnode || tgt->damage >= tgt->maxdamage)
                continue;
            tdir[0] = tgt->worldmat[3][0] - pos[0];
            tdir[1] = tgt->worldmat[3][1] - pos[1];
            tdir[2] = tgt->worldmat[3][2] - pos[2];
            dist = NormalVector(tdir);
            if (maxdist > 0.0 && dist > maxdist)
                continue;
            if (tgt->colnode->maxdist > 0.0 && dist > tgt->colnode->maxdist)
                continue;
            dist -= tgt->colnode->rad;
            q = fqdist(tdir[0], tdir[2]);
            dp = tdir[0] * facedir[0] + tdir[2] * facedir[2];
            if (dpscale > 0.0)
                thr = (dist * dpscale + maxdp) * q;
            else
                thr = maxdp;
            if (dp > thr) {
                t = dist / ((dp - thr) * tgt->colnode->priority);
                if (t < mintdist) {
                    mintdist = t;
                    resdir[0] = tdir[0];
                    resdir[1] = tdir[1];
                    resdir[2] = tdir[2];
                    mindist = dist;
                }
            }
        }
        if (mindist < 2e21)
            return mindist;
    }
    tdir[0] = critter->objgrp.coll_pos[0] - pos[0];
    tdir[1] = critter->objgrp.coll_pos[1] - pos[1];
    tdir[2] = critter->objgrp.coll_pos[2] - pos[2];
    dist = NormalVector(tdir);
    if (maxdist > 0.0 && dist > maxdist)
        return 2e21f;
    dist -= critter->type->rad;
    q = fqdist(tdir[0], tdir[2]);
    if (tdir[0] * facedir[0] + tdir[2] * facedir[2] <= (dist * dpscale + maxdp) * q)
        return 2e21f;
    resdir[0] = tdir[0];
    resdir[1] = tdir[1];
    resdir[2] = tdir[2];
    return dist;
}
