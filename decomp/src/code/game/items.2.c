/* code\game\items.c, second part: 0x4C250-0x4C5F0 (FindClosestWaypoint to
 * add_arrow). */
#include <math.h>
#include "shared/item.h"
#include "game/newcam.h"
#include "game/items.h"

#define printf ((void (*)())AudioEndGame)

extern struct LOOKOUT Lookouts[20];
extern char *arrow_coltab[4];

/* Communal globals, by address (the .bss past the file statics is
 * reordered against the PDB). */
extern int lbl_00BD13B0;                 /* number of lookouts */
extern char lbl_0011E494[];              /* lookout param not found */

void AudioEndGame(void);
float FixAngle(float a);
void CreateYPRMatrix(float (*mat)[4], const float *pyr);
float FloorPos(float *pos, float defy, float rad, int nocol);
struct mbnode *MBOX_NewObject(char *name, float (*mat)[4], struct mbnode *parent, unsigned int flags);
void MBTreeSetFlags(struct mbnode *node, int flags, int subtree);

struct LOOKOUT *FindClosestWaypoint(float *pos, float mindist, int any)
{
    struct LOOKOUT *best = 0;
    struct LOOKOUT *lp;
    float dx, dy, dz, dist;
    int i;

    for (i = 0; i < lbl_00BD13B0; i++) {
        lp = &Lookouts[i];
        if (!any && (lp->next < 0 || lp->next == i))
            continue;
        dx = lp->objgrp.worldmat[3][0] - pos[0];
        dy = lp->objgrp.worldmat[3][1] - pos[1];
        dz = lp->objgrp.worldmat[3][2] - pos[2];
        dist = (float)sqrt(dx * dx + dy * dy + dz * dz);
        if (dist < mindist) {
            mindist = dist;
            best = lp;
        }
    }
    return best;
}

struct LOOKOUT *NextWaypoint(struct LOOKOUT *lp)
{
    struct LOOKOUT *next;

    next = lp->next < 0 ? 0 : &Lookouts[lp->next];
    if (next == lp)
        next = 0;
    return next;
}

struct LOOKOUT *FindLookoutParam(int param)
{
    struct LOOKOUT *lp = Lookouts;
    int i;

    for (i = 0; i < lbl_00BD13B0; i++, lp++) {
        if (lp->param == param)
            return lp;
    }
    printf(lbl_0011E494, param);
    return 0;
}

struct mbnode *add_arrow(int color, int on, int flip, float *pyr, float *pos, float (*tmat)[4])
{
    float ttmat[4][4];
    float tpyr[3];
    struct mbnode *node = 0;

    if (!tmat)
        tmat = ttmat;
    if (pyr) {
        if (flip) {
            tpyr[0] = pyr[0];
            tpyr[1] = pyr[1] + 3.141592654;
            tpyr[2] = pyr[2];
            tpyr[1] = FixAngle(tpyr[1]);
            tpyr[0] = -tpyr[0];
            tpyr[0] = FixAngle(tpyr[0]);
            CreateYPRMatrix(tmat, tpyr);
            pyr = tpyr;
        }
        CreateYPRMatrix(tmat, pyr);
        tmat[3][0] = pos[0];
        tmat[3][1] = pos[1];
        tmat[3][2] = pos[2];
    }
    if (!color)
        tmat[3][1] = FloorPos(tmat[3], tmat[3][1], 0.2f, 0) + 0.5;
    if (on) {
        node = MBOX_NewObject(arrow_coltab[color], tmat, 0, 0);
        MBTreeSetAlpha(node, 100, 0);
        if (on == 2)
            MBTreeSetFlags(node, on, 0);
    }
    return node;
}
