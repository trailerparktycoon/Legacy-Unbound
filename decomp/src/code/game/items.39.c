/* code\game\items.c, 0x4F480-0x4FD90 (ItemCollSub). */
#include "game/items.h"
#include "shared/gamedefs.h"

float fqdist(float dx, float dz);
float NormalVector2D(float *v);
int AnyPlayerHasAllCrystals(int idx);
float ItemObjectCol(struct item *item, float *startp, float *endp, float rad,
                    float *colpos, float *coldir);
double fabs(double x);
#pragma intrinsic(fabs)

#define ITEM_F(ip) (*(float *)&(ip)->data.raw[3])
#define CMAT(ip) ((ip)->objgrp.worldmat)
#define INFO info

float ItemCollSub(struct item *item, float *startp, float *endp, float *colp,
                  float rad, float hht)
{
    float dpz;
    float colpos[3];
    float dist;
    float ipos[3];
    float radius;
    float dpx;
    int startin;
    float itemrad;
    int coltype;
    float dpos[3];
    float dpos2[3];
    float coldir[3];
    float dz;
    float dx, dd, tmp;
    struct iteminfo_row *info;

    if (item->active == -1 || (item->active & 0x8100))
        return -1.0f;
    info = ITEMINFO(item);
    if (INFO->type == -1 || item->minoff)
        return -1.0f;
    coltype = INFO->visible;
    itemrad = INFO->rad;
    if (coltype == 0)
        return -1.0f;
    if (!(item->active & 0x40) && !(item->active & 0x4000))
        return -1.0f;
    switch (INFO->type) {
    case 2:
        if (INFO->subtype == 0x2B && item->action == 2)
            return -1.0f;
        break;
    case 3:
        if (item->armor < 0 && INFO->height <= 3.0)
            return -1.0f;
        break;
    case 4:
        coltype = 1;
        if (ITEM_F(item) < 0.0)
            itemrad = 3.0;
        else
            itemrad = ITEM_F(item);
        break;
    case 5:
        if (item->active & 0x400)
            return -1.0f;
        if (ITEM_F(item) > 0.0) {
            itemrad = ITEM_F(item);
            coltype = 1;
        } else if (INFO->subtype == 0x1B) {
            itemrad *= 2;
            coltype = 1;
        }
        if (ITEM_DATA_FLAGS(item) & 0x200)
            return -1.0f;
        if (ITEM_DATA_FLAGS(item) & 0x40) {
            if (GEN_LEVEL(item) < 100 && AnyPlayerHasAllCrystals(GEN_LEVEL(item)))
                itemrad *= 2;
        }
        break;
    case 7:
        if (item->action >= 2 || (item->action == 1 && item->activetime > 30))
            return -1.0f;
        break;
    case 9:
        if (INFO->subtype != 0x32)
            itemrad = (NumInGamePlayers - 1.0) + itemrad;
        break;
    case 10:
        if (INFO->subtype >= 0x2B && INFO->subtype <= 0x2D && item->action > 0)
            return -1.0f;
        break;
    case 13:
        return -1.0f;
    }

    radius = itemrad + rad;
    dx = item->objgrp.coll_pos[0] - endp[0];
    dz = item->objgrp.coll_pos[2] - endp[2];
    if (dz * dz + dx * dx > radius * radius)
        return -1.0f;
    ipos[0] = item->objgrp.coll_pos[0];
    ipos[2] = item->objgrp.coll_pos[2];
    dpos[0] = endp[0] - ipos[0];
    dpos[1] = endp[1] - item->objgrp.coll_pos[1];
    dpos[2] = endp[2] - ipos[2];
    if (coltype != 2) {
        if (hht + INFO->height < fabs(dpos[1]))
            return -1.0f;
    }
    dist = fqdist(dpos[0], dpos[2]);
    if (dist > radius)
        return -1.0f;
    switch (coltype) {
    case 1:
        break;
    case 2:
        if (fqdist(dist, dpos[1]) > radius)
            return -1.0f;
        break;
    case 3:
        if (rad + INFO->xdim < fabs(dpos[2] * CMAT(item)[0][2] + dpos[0] * CMAT(item)[0][0]))
            return -1.0f;
        if (rad + INFO->zdim < fabs(dpos[2] * CMAT(item)[2][2] + dpos[0] * CMAT(item)[2][0]))
            return -1.0f;
        break;
    case 4:
        if (ItemObjectCol(item, startp, endp, rad, colpos, coldir) < 0.0)
            return -1.0f;
        break;
    default:
        return -1.0f;
    }
    dist -= itemrad;
    if (dist < 0.0)
        dist = 0;
    switch (item->info->type) {
    case 5:
    case 8:
    case 9:
    case 11:
        if (colp) {
            colp[0] = endp[0];
            colp[1] = endp[1];
            colp[2] = endp[2];
        }
        return dist;
    }
    startin = 0;
    dpos[0] = startp[0] - ipos[0];
    dpos[1] = 0;
    dpos[2] = startp[2] - ipos[2];
    if (coltype == 1) {
        goto inside;
    } else if (coltype == 3) {
        dpx = dpos[2] * CMAT(item)[0][2] + dpos[0] * CMAT(item)[0][0];
        if (rad + INFO->xdim < fabs(dpx))
            goto outside;
        dpz = dpos[2] * CMAT(item)[2][2] + dpos[0] * CMAT(item)[2][0];
        if (rad + INFO->zdim < fabs(dpz))
            goto outside;
        dpos[0] = endp[0] - ipos[0];
        dpos[1] = 0;
        dpos[2] = endp[2] - ipos[2];
        dd = dpos[2] * CMAT(item)[0][2] + dpos[0] * CMAT(item)[0][0];
        if (dpx < 0.0f && dd > dpx)
            goto outside;
        if (dpx > 0.0f && dd < dpx)
            goto outside;
        dd = dpos[2] * CMAT(item)[2][2] + dpos[0] * CMAT(item)[2][0];
        if (dpz < 0.0f && dd > dpz)
            goto outside;
        if (dpz > 0.0f && dd < dpz)
            goto outside;
        goto inside;
    } else if (coltype == 4) {
        goto outside;
    } else if (fqdist(dpos[0], dpos[2]) > radius) {
        goto outside;
    }
inside:
    startin = 1;
    dpos[0] = endp[0] - startp[0];
    dpos[1] = 0;
    dpos[2] = endp[2] - startp[2];
    dpos2[0] = ipos[0] - startp[0];
    dpos2[1] = 0;
    dpos2[2] = ipos[2] - startp[2];
    NormalVector2D(dpos);
    NormalVector2D(dpos2);
    if (dpos2[2] * dpos[2] + dpos2[0] * dpos[0] < 0.0f)
        return -1.0f;
outside:
    if (!colp)
        return dist;
    if (coltype == 3) {
        dpos[0] = endp[0] - ipos[0];
        dpos[1] = 0;
        dpos[2] = endp[2] - ipos[2];
        dpx = dpos[2] * CMAT(item)[0][2] + dpos[0] * CMAT(item)[0][0];
        dpz = dpos[2] * CMAT(item)[2][2] + dpos[0] * CMAT(item)[2][0];
        dx = (rad + INFO->xdim) - fabs(dpx);
        dz = (rad + INFO->zdim) - fabs(dpz);
        if (dx <= 0.0f && dz <= 0.0f) {
            colp[0] = startp[0];
            colp[1] = startp[1];
            colp[2] = startp[2];
        } else if (dx < dz && dx > 0.0f) {
            if (dpx <= 0.0f)
                dx = -dx;
            colp[0] = dx * CMAT(item)[0][0] + endp[0];
            colp[1] = dx * CMAT(item)[0][1] + endp[1];
            colp[2] = dx * CMAT(item)[0][2] + endp[2];
        } else if (dz < dx && dz > 0.0f) {
            if (dpz <= 0.0f)
                dz = -dz;
            colp[0] = dz * CMAT(item)[2][0] + endp[0];
            colp[1] = dz * CMAT(item)[2][1] + endp[1];
            colp[2] = dz * CMAT(item)[2][2] + endp[2];
        } else {
            colp[0] = startp[0];
            colp[1] = startp[1];
            colp[2] = startp[2];
        }
        return dist;
    }
    if (coltype == 4) {
        colp[0] = endp[0];
        colp[1] = endp[1];
        colp[2] = endp[2];
        dd = (coldir[2] * (colpos[2] - endp[2]) + coldir[0] * (colpos[0] - endp[0])) + rad;
        if (dd > 0.0f) {
            colp[0] += coldir[0] * dd;
            colp[2] += coldir[2] * dd;
        }
        return dist;
    }
    if (!startin) {
        dpos[0] = endp[0] - startp[0];
        dpos[1] = 0;
        dpos[2] = endp[2] - startp[2];
        dpos2[0] = ipos[0] - startp[0];
        dpos2[1] = 0;
        dpos2[2] = ipos[2] - startp[2];
    }
    tmp = dpos2[0];
    if (dpos2[0] * dpos[2] - dpos2[2] * dpos[0] > 0.0f) {
        dpos2[0] = -dpos2[2];
        dpos2[2] = tmp;
    } else {
        dpos2[0] = dpos2[2];
        dpos2[2] = -tmp;
    }
    NormalVector2D(dpos2);
    dd = dpos2[2] * dpos[2] + dpos2[0] * dpos[0];
    colp[0] = dpos2[0] * dd + startp[0];
    colp[1] = dpos2[1] * dd + startp[1];
    colp[2] = dpos2[2] * dd + startp[2];
    return dist;
}
