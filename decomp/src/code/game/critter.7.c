/* code\game\critter.c, 0x34BC0-0x350A0 (CritterGetTarget to
 * CritterExpCollide). CritterLineRootColSub (0x350A0) and
 * CritterLineNodeColSub (0x35140) are not here: both are statics with
 * register arguments (ecx/edx and ebx/edi) whose caller, CritterLineCollide
 * past 0x35240, is not in this unit. */
#include "game/critter.h"

extern float Time;
extern int lbl_00BEAB60;             /* critters in use */
extern int lbl_00134A84;
extern struct crit_inst *lbl_00134A88;
extern float NormalVector2D(float *v);

extern float CritterGetTargetSub(struct crit_inst *critter, float *pos, float *facedir,
                                  float maxdp, float maxdist, float *resdir);

struct crit_inst *CritterGetTarget(float *pos, float *facedir, float maxdp,
                                   float maxdist, float *resdir, float *resdist)
{
    float tdir[4];
    float bestdir[4];
    struct crit_inst *best = 0;
    struct crit_inst *crit = 0;
    float mindist = 2e21f;
    float dist;
    int i = -1;

    while (lbl_00BEAB60 >= 0) {
        if (crit)
            crit = crit->child;
        if (!crit) {
            for (i++; i < lbl_00BEAB60; i++) {
                crit = &CritterInsts[i];
                if (crit->state >= 2 && !crit->parent)
                    break;
            }
            if (i >= lbl_00BEAB60)
                break;
        }
        dist = CritterGetTargetSub(crit, pos, facedir, maxdp, maxdist, tdir);
        if (dist < mindist) {
            mindist = dist;
            bestdir[0] = tdir[0];
            bestdir[1] = tdir[1];
            bestdir[2] = tdir[2];
            best = crit;
        }
    }
    if (resdir) {
        if (mindist >= 2e21) {
            resdir[0] = facedir[0];
            resdir[1] = facedir[1];
            resdir[2] = facedir[2];
        } else {
            resdir[0] = bestdir[0];
            resdir[1] = bestdir[1];
            resdir[2] = bestdir[2];
        }
    }
    if (resdist)
        *resdist = mindist;
    return best;
}

void CritterSetFxHitTime(struct crit_inst *crit, int fx, float t)
{
    float oldest = -1.0f;
    int slot = -1;
    int i;
    float *p;

    if (!(t <= 0.0)) {
        for (i = 0, p = crit->fxhittime; i < 4; i++, p++) {
            if (Time > *p) {
                crit->fxhitidx[i] = fx;
                crit->fxhittime[i] = Time + t;
                return;
            }
            if (oldest < 0.0 || *p < oldest) {
                oldest = *p;
                slot = i;
            }
        }
        if (slot >= 0) {
            crit->fxhitidx[slot] = fx;
            crit->fxhittime[slot] = Time + t;
        }
    }
}

static int CritterNoHitSub(struct crit_inst *crit, int fx)
{
    int i;

    for (i = 0; i < 4; i++) {
        if (crit->fxhitidx[i] == fx && Time < crit->fxhittime[i])
            return 1;
    }
    return 0;
}

int CritterNoHit(struct crit_inst *crit, int fx)
{
    struct crit_inst *c;

    if (CritterNoHitSub(crit, fx))
        return 1;
    c = crit->parent;
    if (c) {
        if (CritterNoHitSub(c, fx))
            return 1;
    } else {
        for (c = crit->child; c; c = c->child) {
            if (CritterNoHitSub(c, fx))
                return 1;
        }
    }
    return 0;
}

void CritterCollideStart(float *pos, float rad, struct crit_inst *self)
{
    lbl_00134A84 = 0;
    lbl_00134A88 = self;
}

static int CritterExpRootColSub(struct crit_inst *crit, float *pos, float *facedir, float *tdir,
                                float rad, float maxdp)
{
    float dist;

    tdir[0] = crit->objgrp.coll_pos[0] - pos[0];
    tdir[1] = crit->objgrp.coll_pos[1] - pos[1];
    tdir[2] = crit->objgrp.coll_pos[2] - pos[2];
    dist = NormalVector2D(tdir);
    if (dist > rad + crit->type->rad)
        return 0;
    if (maxdp > -1.0 && tdir[0] * facedir[0] + tdir[2] * facedir[2] < maxdp)
        return 0;
    return 1;
}

static int CritterExpNodeColSub(struct crit_inst *crit, float *pos, float rad, float *facedir,
                                float maxdp, float *tdir)
{
    int i;
    struct crit_colnode_inst *tgt;
    float dist;

    for (i = 0; i < crit->type->ncolnodes; i++) {
        tgt = &crit->colnodes[i];
        if (!tgt->mbnode || tgt->damage >= tgt->maxdamage)
            continue;
        tdir[0] = tgt->worldmat[3][0] - pos[0];
        tdir[1] = tgt->worldmat[3][1] - pos[1];
        tdir[2] = tgt->worldmat[3][2] - pos[2];
        dist = NormalVector2D(tdir);
        if (dist > rad + tgt->colnode->rad)
            continue;
        if (maxdp > -1.0 && tdir[0] * facedir[0] + tdir[2] * facedir[2] < maxdp)
            continue;
        crit->hitnodeidx = i;
        return 1;
    }
    crit->hitnodeidx = -1;
    return 0;
}

struct crit_inst *CritterExpCollide(float *pos, float rad, float *facedir,
                                    float maxdp, float *tdir, int fx)
{
    float tmp[4];
    int hit = 0;
    struct crit_inst *c;
    struct crit_type *type;

    if (!tdir)
        tdir = tmp;
    while (lbl_00134A84 < lbl_00BEAB60) {
        c = &CritterInsts[lbl_00134A84];
        type = c->type;
        lbl_00134A84++;
        if (type && c != lbl_00134A88 && !CritterNoHit(c, fx)) {
            if (type->flags & 2)
                hit = CritterExpNodeColSub(c, pos, rad, facedir, maxdp, tdir);
            if (!hit) {
                hit = CritterExpRootColSub(c, pos, facedir, tdir, rad, maxdp);
                if (!hit)
                    continue;
            }
            return c;
        }
    }
    return 0;
}
