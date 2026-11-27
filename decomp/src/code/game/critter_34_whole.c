/* code\game\critter.c, 0x350A0-0x35500 (CritterLineRootColSub to
 * _CritterInitPlayerData), whole. Not a unit itself: critter.34.c and
 * critter.34b.c include it, and cc.py drops the functions outside each
 * unit's range. The statics take register arguments in the original:
 * CritterLineRootColSub critter and endp in ecx and edx,
 * CritterLineNodeColSub critter and endp in ebx and edi (both called only
 * from CritterLineCollide), CritterMoveNodeCol dpos and tgtpos in edi and
 * ebx. statics.txt exports them for the asm callers, and symbols_manual.txt
 * names them by their COFF names. */
#include "shared/gdl_static.h"
#include "shared/player.h"
#include "game/critter.h"

extern int lbl_00134A84;             /* CritterLineCollide's next instance */
extern struct crit_inst *lbl_00134A88; /* the instance CritterLineCollide skips */
extern int lbl_00BEAB60;             /* critters in use */
extern int lbl_00BEACB8;             /* players in game */
extern float CritterPlayerNTargets[4];
extern struct crit_inst CritterInsts[16];

extern int LineCylinderCollide(float *ppos, float *startp, float *endp, float *resp,
                               float rad, float hheight, int towards);
extern int CritterNoHit(struct crit_inst *critter, int fxid);
float fqdist(float x, float y);

GDL_STATIC int CritterLineRootColSub(struct crit_inst *critter, float *startp, float *endp,
                                     float *resp, float weaprad, float sqspeedxz,
                                     float sqspeedy, int towards)
{
    float hht = weaprad + critter->type->hht;
    float rad = weaprad + critter->type->rad;
    float dx = critter->objgrp.coll_pos[0] - endp[0];
    float dz = critter->objgrp.coll_pos[2] - endp[2];

    if (dx * dx + dz * dz > rad * rad + sqspeedxz)
        return 0;
    else if (critter->objgrp.coll_pos[1] - endp[1] > hht + sqspeedy)
        return 0;
    if (LineCylinderCollide(critter->objgrp.coll_pos, startp, endp, resp, rad, hht, towards))
        return 1;
    return 0;
}

GDL_STATIC int CritterLineNodeColSub(struct crit_inst *critter, float *startp, float *endp,
                                     float *resp, float tgtrad, float sqspeedxz,
                                     float sqspeedy, int towards)
{
    struct crit_colnode_inst *cn;
    float rad;
    float dx;
    float dz;
    int i;

    for (i = 0; i < critter->type->ncolnodes; i++) {
        cn = &critter->colnodes[i];
        if (!cn->mbnode)
            continue;
        if (cn->damage >= cn->maxdamage)
            continue;
        if (towards == 2 && !(cn->colnode->flags & 8))
            continue;
        rad = tgtrad + cn->colnode->rad;
        dx = cn->worldmat[3][0] - endp[0];
        dz = cn->worldmat[3][2] - endp[2];
        if (dx * dx + dz * dz > rad * rad + sqspeedxz)
            continue;
        if (cn->worldmat[3][1] - endp[1] > rad + sqspeedy)
            continue;
        if (LineCylinderCollide(cn->worldmat[3], startp, endp, resp, rad, rad, towards)) {
            critter->hitnodeidx = i;
            return 1;
        }
    }
    critter->hitnodeidx = -1;
    return 0;
}

#include "critter_movenodecol.c"

struct crit_inst *CritterLineCollide(float *startp, float *endp, float *resp, float tgtrad,
                                     int fxid, float dtime, int towards)
{
    struct crit_inst *critter;
    float dx = endp[0] - startp[0];
    float dy = endp[1] - startp[1];
    float dz = endp[2] - startp[2];
    float sqspeedxz = dx * dx + dz * dz;
    float sqspeedy = dy * dy;
    int hit = 0;

    while (lbl_00134A84 < lbl_00BEAB60) {
        critter = &CritterInsts[lbl_00134A84++];
        if (critter->type == 0)
            continue;
        if (critter == lbl_00134A88)
            continue;
        if (fxid >= 0 && CritterNoHit(critter, fxid))
            continue;
        if (critter->type->flags & 2)
            hit = CritterLineNodeColSub(critter, startp, endp, resp, tgtrad, sqspeedxz,
                                        sqspeedy, towards);
        if (!hit)
            hit = CritterLineRootColSub(critter, startp, endp, resp, tgtrad, sqspeedxz,
                                        sqspeedy, towards);
        if (hit)
            return critter;
    }
    return 0;
}

void CritterInitPlayerData(void)
{
    struct player *pp;
    int n;
    int i;

    n = 0;
    i = 0;
    for (; i < 4; i++)
        CritterPlayerNTargets[i] = 0.0f;
    pp = players;
    for (i = 4; i; i--, pp++) {
        if (pp->state == 1)
            n++;
    }
    lbl_00BEACB8 = n;
}

/* Not the original: a stand-in caller, so cl keeps CritterMoveNodeCol and
 * gives it its register arguments; cc.py drops it (its name is another
 * unit's function). 64-bit builds keep only the real one. */
#ifdef _MSC_VER
int CritterCollideEnemies(struct crit_inst *critter, float *dpos, float *colp, float rad,
                          float hht, int any)
{
    float tgtpos[4];

    tgtpos[0] = dpos[1];
    return CritterMoveNodeCol(critter, dpos, tgtpos, colp, rad, hht, any);
}
#endif