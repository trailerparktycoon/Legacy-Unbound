/* code\game\bosscam.c, ninth part: 0x1E6D0-0x1E926 (CamLimitPlayerDpos). */
#include "game/newcam.h"
#include "shared/player.h"

extern int lbl_0011ED30;
extern int pvd_mask;
extern float piv_xpt[3];

float PointViewDist(float *pos, float rad);
void CalcFrustrumNormals(float *lookdir, float *attn, float yaw, float (*normal)[4]);
void MulVecMat4(float *vin, float *vout, float (*M)[4]);
void MulBodyVecMat4(float *vin, float *vout, float (*M)[4]);

static __inline float ViewDist(struct newcam *cam, float *pos, float rad)
{
    MulBodyVecMat4(pos, piv_xpt, cam->mat);
    return PointViewDist(piv_xpt, rad);
}

void CamLimitPlayerDpos(struct newcam *cam, struct player *pp, float *dpos, int slideok)
{
    float xdpos[3], xpt[3], npos[3];
    float dist0, d;
    int mask, xmask;

    if (lbl_0011ED30) {
        CalcFrustrumNormals(cam->lookdir, cam->attn, cam->yaw, cam->normal);
        NewCamLimitPlayerDpos(cam, pp, dpos, slideok);
        return;
    }
    if (cam->dist > cam->cur_max_dist)
        slideok = 0;
    dist0 = ViewDist(cam, pp->objgrp.attn_pos, pp->hht * 1.5);
    npos[0] = dpos[0] + pp->objgrp.attn_pos[0];
    npos[1] = dpos[1] + pp->objgrp.attn_pos[1];
    npos[2] = dpos[2] + pp->objgrp.attn_pos[2];
    d = ViewDist(cam, npos, pp->hht * 1.5);
    if (!(d < 0.0 && d < dist0))
        return;
    mask = pvd_mask;
    if (!slideok || ((xmask = mask & 0x30) && (mask & 0x300)) || (mask & 1)) {
        dpos[0] = 0.0f;
        dpos[1] = 0.0f;
        dpos[2] = 0.0f;
        return;
    }
    if (!mask)
        return;
    MulBodyVecMat4(pp->objgrp.attn_pos, xpt, cam->mat);
    xdpos[0] = piv_xpt[0] - xpt[0];
    xdpos[1] = piv_xpt[1] - xpt[1];
    xdpos[2] = piv_xpt[2] - xpt[2];
    if (xmask)
        xdpos[0] = 0.0f;
    else if (mask & 0x300)
        xdpos[1] = 0.0f;
    if (xdpos[2] < 0.0f && (mask & 0x230))
        xdpos[2] = 0.0f;
    else if (xdpos[2] > 0.0f && (mask & 0x130))
        xdpos[2] = 0.0f;
    piv_xpt[0] = xdpos[0] + xpt[0];
    piv_xpt[1] = xdpos[1] + xpt[1];
    piv_xpt[2] = xdpos[2] + xpt[2];
    MulVecMat4(piv_xpt, npos, cam->mat);
    dpos[0] = npos[0] - pp->objgrp.attn_pos[0];
    dpos[1] = npos[1] - pp->objgrp.attn_pos[1];
    dpos[2] = npos[2] - pp->objgrp.attn_pos[2];
}
