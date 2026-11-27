/* code\game\items.c, tenth part: 0x4EFA0-0x4F480 (ActivateSpecialTrigger,
 * ItemObjectCol and ItemLineCollide). */
#include "game/items.h"
#include "shared/world.h"
#include "shared/mb_node.h"

#define printf ((void (*)())AudioEndGame)

/* The info row fields the collision tests read. */
struct iteminfo_col {
    int type;                                /* 0x00 */
    int subtype;                             /* 0x04 */
    short coltype;                           /* 0x08; 4: collide by triangles */
    short pad0A;
    float colrad;                            /* 0x0C */
    float colheight;                         /* 0x10 */
};

/* Fields of a special trigger's data (struct item 0xDC). */
#define TRIGGER_WOBJ(ip) ((ip)->data.trigger.target)   /* 0xDC */
#define TRIGGER_ID(ip) (((unsigned char *)&(ip)->data)[6])          /* 0xE2 */
#define TRIGGER_NEXT(ip) ((ip)->data.trigger.next)      /* 0xE4 */

/* Communal globals, by address (the .bss past the file statics is
 * reordered against the PDB). */
extern int lbl_00BD4924;                 /* num_item_wobjs */
extern struct worldobj *item_wobjs[];
extern float item_wobj_endy[];
extern float item_wobj_y[];
extern char lbl_0011E904[];              /* trigger without an object */
extern char lbl_0011E924[];              /* item without triangles */

/* Collision state (colide.c), by address. */
#define lbl_00BAC298 (WorldInfo.checknum)  /* WorldInfo.checknum (0xBAC298): check counter */
extern unsigned char lbl_00BAC14C;       /* CheckNum */
extern int CheckFlags;
extern float lbl_00BAC150;               /* ColMinNormY */
extern float lbl_00BAC0C8;               /* ColMaxNormY */
extern float lbl_00BEC080[4];            /* body-space start */
extern float lbl_00BEC070[4];            /* body-space end */

void AudioEndGame(void);
struct worldanim *FindWobjWanim(struct worldobj *wobj);
void FatalErrorC(const char *str, unsigned int color);
void MulBodyVecMat4(float *vec, float *res, struct mbnode *mat);
void MulVecMat4(float *vec, float *res, struct mbnode *mat);
void WorldVector(float *vec, float *res, struct mbnode *mat);
float CTriListCollide(int ctriidx, int ntris, float rad, struct coltri **coltri,
                      short *trilist, float *colpos, int tcolminy, int tcolmaxy,
                      int ignorenorm);
int LineCylinderCollide(float *ppos, float *startp, float *endp, float *resp,
                        float rad, float hheight, int towards);
float fqdist(float dx, float dz);

void ActivateSpecialTrigger(int id, int now)
{
    struct item *item;
    struct item *ip;
    struct worldobj *wobj;
    struct worldanim *wanim;
    int i;
    int j;

    for (i = 0, item = Items; i < NumItems; i++, item++) {
        if (item->active == -1 || (item->active & 0x8100) || item->info->type != 5
            || TRIGGER_ID(item) != id)
            continue;
        ip = item;
        do {
            wobj = TRIGGER_WOBJ(ip);
            ip->active |= 0x400;
            ip->action = 2;
            ip->daction = 2;
            if (wobj) {
                wobj->triggerstate = 0x2F;
                if (wobj->flags & 0x2000000) {
                    wanim = FindWobjWanim(wobj);
                    wobj->ptriggerstate = 0x2F;
                    wobj->triggerstate = 0x2F;
                    wobj->flags |= 0x200000;
                    if (now) {
                        wobj->flags |= 0x800000;
                        if (wanim)
                            wanim->frame = wanim->nframes - 1;
                    }
                } else if (now) {
                    for (j = 0; j < lbl_00BD4924; j++) {
                        if (item_wobjs[j] == wobj)
                            break;
                    }
                    if (j < lbl_00BD4924) {
                        item_wobj_y[j] = item_wobj_endy[j];
                        wobj->nodeptr->mat[3][1] = item_wobj_endy[j];
                    }
                }
            } else {
                printf(lbl_0011E904);
            }
            ip = TRIGGER_NEXT(ip);
        } while (ip);
    }
}

float ItemObjectCol(struct item *item, float *startp, float *endp, float rad,
                    float *colpos, float *coldir)
{
    float tpos[4];
    float miny;
    float maxy;
    short lo, hi;
    float res;
    struct coltri *coltri;
    struct mbnode *node = item->objgrp.node;

    if (item->ctriidx < 0)
        FatalErrorC(lbl_0011E924, 0x800000);
    if (startp[1] < endp[1]) {
        miny = startp[1] - rad;
        maxy = rad + endp[1];
    } else {
        miny = endp[1] - rad;
        maxy = rad + startp[1];
    }
    if (++lbl_00BAC298 > 0xFF)
        lbl_00BAC298 = 1;
    lbl_00BAC14C = lbl_00BAC298;
    CheckFlags = 0;
    MulBodyVecMat4(startp, lbl_00BEC080, node);
    MulBodyVecMat4(endp, lbl_00BEC070, node);
    lo = (short)((miny - node->mat[3][1]) * node->mat[1][1] * 64.0);
    hi = (short)((maxy - node->mat[3][1]) * node->mat[1][1] * 64.0);
    lbl_00BAC150 = -0.5f;
    lbl_00BAC0C8 = 2.0f;
    res = CTriListCollide(item->ctriidx, item->nctris, rad, &coltri, 0, tpos, lo, hi, 0);
    if (res >= 0.0) {
        if (coldir)
            WorldVector((float *)((char *)coltri + 8), coldir, node);
        if (colpos)
            MulVecMat4(tpos, colpos, node);
    }
    return res;
}

int ItemLineCollide(float *startpos, float *endpos, float *tgtpos, float rad, int any)
{
    float tpos[3];
    float dist2;
    float d;
    struct item *ip;
    struct iteminfo_col *info;
    int best = -1;
    int subtype;
    int i;

    if (tgtpos) {
        tpos[0] = tgtpos[0] - startpos[0];
        tpos[1] = 0.0f;
        tpos[2] = tgtpos[2] - startpos[2];
        dist2 = fqdist(tpos[0], tpos[2]);
    } else {
        dist2 = 1e21f;
    }
    for (i = 0; i < NumItems; i++) {
        ip = &Items[i];
        if (ip->active == -1)
            continue;
        info = (struct iteminfo_col *)ip->info;
        subtype = info->subtype;
        switch (info->type) {
        case 2:
            if (subtype != 0x2B || ip->action == 2)
                continue;
            break;
        case 10:
            switch (subtype) {
            case 0x28:
            case 0x31:
            case 0x33:
            case 0x34:
            case 0x35:
                continue;
            case 0x29:
                if (ip->health <= 0)
                    continue;
                if (SAFEROCK_HITS(ip) <= 0)
                    continue;
                break;
            }
            break;
        default:
            continue;
        }
        if (info->coltype == 4) {
            if ((int)ItemObjectCol(ip, startpos, endpos, rad, 0, 0) >= 0.0)
                goto hit;
            goto miss;
        } else if (!LineCylinderCollide(ip->objgrp.coll_pos, startpos, endpos, tpos,
                                        rad + info->colrad, rad + info->colheight, 0)) {
            goto miss;
        }
    hit:
        tpos[0] = ip->objgrp.coll_pos[0] - startpos[0];
        tpos[1] = 0.0f;
        tpos[2] = ip->objgrp.coll_pos[2] - startpos[2];
        d = fqdist(tpos[0], tpos[2]);
        if (best >= 0 && d >= 0.0f)
            continue;
        if (dist2 < d)
            continue;
        best = i;
    miss:
        if (best >= 0 && any)
            break;
    }
    return best;
}
