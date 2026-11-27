/* code\game\bosscam.c, tenth part: 0x1ECB0-0x1F03F (GetPlayerViewDist,
 * BossCamPlayerCalc). GetPlayerViewDist is a static that takes cam in edi;
 * cl only gives it that convention with a caller in the translation unit,
 * which BossCamPlayerCalc is. This unit is GetPlayerViewDist (0x1ECB0-0x1ED50),
 * which matches. BossCamPlayerCalc is the non-matching unit bosscam.10b.c,
 * which includes this file: the logic is the original's, but the dist clamp keeps the
 * result on the x87 stack in the original and the attn copies are scheduled
 * around the lbl_0013420C test, which this source does not reproduce. */
#include <math.h>
#include "game/newcam.h"
#include "shared/player.h"
#include "shared/gdl_static.h"

/* PDB bosscam_data (the fields this uses). */
struct bosscam_data {
    unsigned int flags;                      /* 0x00 */
    float pad0[3];                           /* 0x04 */
    float mindist;                           /* 0x10 */
    float pad1;                              /* 0x14 */
    float maxdist;                           /* 0x18 */
};

extern struct newcam *BossCam;
extern struct bosscam_data *BossCamData;
extern int BossCamMode;
extern int lbl_00BD4CF0;                     /* start of stage */
extern struct TRANSMITTER *lbl_00BD12BC;
extern int lbl_0011ED30;
extern int lbl_0013420C;                     /* boss camera inited */
extern float lbl_00118D8C;
extern float piv_xpt[3];

float PointViewDist(float *pos, float rad);
void MulBodyVecMat4(float *vin, float *vout, float (*M)[4]);
float GetPlayerAvgPos(float *avgpos, float *minp, float *maxp, int mode);
struct TRANSMITTER *GetTransmitter(float *pos);
void BossCamGetCurrent(void);
void BossCamLimit(float yaw, float dist, float pitch);

static __inline float ViewDist(struct newcam *cam, float *pos, float rad)
{
    MulBodyVecMat4(pos, piv_xpt, cam->mat);
    return PointViewDist(piv_xpt, rad);
}

GDL_STATIC __declspec(noinline) float GetPlayerViewDist(struct newcam *cam)
{
    float best, d;
    float pos[3];
    int i;

    best = 1e20f;
    for (i = 0; i < 4; i++) {
        if (players[i].state != 1)
            continue;
        pos[0] = players[i].objgrp.attn_pos[0] + players[i].ddpos[0];
        pos[1] = players[i].objgrp.attn_pos[1] + players[i].ddpos[1];
        pos[2] = players[i].objgrp.attn_pos[2] + players[i].ddpos[2];
        d = ViewDist(cam, pos, players[i].hht);
        if (d < best)
            best = d;
    }
    return best;
}

void BossCamPlayerCalc(void)
{
    float avgpos[3];
    float yaw, pitch, dist, nd;
    unsigned int mask;
    struct TRANSMITTER *tp;

    BossCamMode = 0;
    dist = BossCamData->maxdist * 1.5;
    BossCam->cur_max_dist = dist;
    if (lbl_0011ED30)
        BossCam->cur_max_dist *= lbl_00118D8C;
    GetPlayerAvgPos(avgpos, 0, 0, 2);
    if (lbl_00BD4CF0)
        tp = lbl_00BD12BC;
    else
        tp = GetTransmitter(avgpos);
    if (tp) {
        yaw = tp->pyr[1] - 3.141592654;
        yaw = yaw > 3.141592654 ? yaw - 6.283185308 : yaw <= -3.141592654 ? yaw + 6.283185308 : yaw;
        pitch = -tp->pyr[0];
    } else {
        yaw = 0.0f;
        pitch = 0.0f;
    }
    mask = BossCamData->flags & 0xFFFFFCFF;
    BossCam->viewdist = GetPlayerViewDist(BossCam);
    nd = BossCam->dist;
    if (BossCam->viewdist < 0.0f) {
        nd += 10.0;
        mask |= 0x200;
    } else if (BossCam->viewdist < 2.0 && nd < dist) {
        nd += (2.5 - BossCam->viewdist) * 2.0;
        mask |= 0x200;
    } else if (BossCam->viewdist < 2.25 && nd < dist && (BossCamData->flags & 0x200)) {
        nd += (2.5 - BossCam->viewdist) * 2.0;
        mask |= 0x200;
    } else if (BossCam->viewdist > 2.5) {
        nd -= (BossCam->viewdist - 2.5) * 2.0;
        mask |= 0x100;
    } else if (BossCam->viewdist > 2.25 && (BossCamData->flags & 0x100)) {
        nd -= (BossCam->viewdist - 2.25) * 2.0;
        mask |= 0x100;
    }
    BossCamData->flags = mask;
    if (nd < BossCamData->mindist)
        dist = BossCamData->mindist;
    else if (nd > dist * 2.0)
        dist = dist * 2.0;
    else
        dist = nd;
    if (lbl_00BD4CF0 && fabs(dist - BossCam->dist) < 5.0)
        lbl_00BD4CF0 = 0;
    BossCam->attn[0] = avgpos[0];
    BossCam->attn[1] = avgpos[1];
    BossCam->attn[2] = avgpos[2];
    BossCam->attn_ref[0] = avgpos[0];
    BossCam->attn_ref[1] = avgpos[1];
    BossCam->attn_ref[2] = avgpos[2];
    if (!lbl_0013420C) {
        BossCamGetCurrent();
        return;
    }
    BossCamLimit(yaw, dist, pitch);
}
