/* code\game\bosscam.c, eleventh part: 0x1F040-0x1FA5F (BossCamBossCalc).
 * GetActualAvgVec, GetBossAvgPos (bosscam.8.c) and GetPlayerViewDist
 * (bosscam.10.c) are register-argument statics; cl only gives them that
 * convention with a caller in the translation unit, so copies of them come
 * first here. cc.py drops the copies, which lie outside the unit's range,
 * and the calls resolve to the exported ones. BossCamLimitAttn and
 * BossCamLimit are in bosscam.7.c (bosscam.12.c). Non-matching: the logic and blocks are the
 * original's. The chained zero store gives 0 in ebx and bossmat in edi from
 * the start, and the cam local keeps BossCam in a register across
 * GetPlayerViewDist, as 9254 does. What is left is 9466's: it pushes ebp
 * late and pops it early around na (shifting the esp offsets by 4), picks
 * other slots for yaw and bossmat/dp2, and reloads viewdist through the
 * dist steps where 9254 keeps it on the x87 stack (a float local for it is
 * spilled to memory instead). Effects[] comes from game/effect.h, so a
 * 64-bit build indexes it at the host size. */
#include <math.h>
#include "game/newcam.h"
#include "game/critter.h"
#include "shared/player.h"
#include "shared/mb_node.h"
#include "game/effect.h"

#define PI 3.141592654
#define RAD2DEG(a) ((float)((a) * 180.0) / PI)
#define DEG2RAD(a) ((float)((a) * PI) / 180.0)
#define WRAPANG(a) ((a) > PI ? (a) - 6.283185308 : (a) <= -PI ? (a) + 6.283185308 : (a))

/* PDB bosscam_data (the fields this uses). */
struct bosscam_data {
    unsigned int flags;                      /* 0x00 */
    float angle;                             /* 0x04 */
    float cosang;                            /* 0x08 */
    float mindist;                           /* 0x0C */
    float pad0;                              /* 0x10 */
    float dist;                              /* 0x14 */
    float maxdist;                           /* 0x18 */
    float minpitch;                          /* 0x1C */
    float maxpitch;                          /* 0x20 */
    float pos0[3];                           /* 0x24 */
    float pos1[3];                           /* 0x30 */
    float keyofs[3];                         /* 0x3C */
    float wizofs[3];                         /* 0x48 */
};

struct bosscam_win {
    char pad[0x94];
    float pos[3];                            /* 0x94 */
};


extern struct newcam *BossCam;
extern struct bosscam_data *BossCamData;
extern struct crit_inst *BossCritInst;
extern struct bosscam_win *lbl_00B891C4;
extern struct effect Effects[];
extern struct OBJGRP lbl_00BED2A0;           /* good_wiz_objgrp */
extern int lbl_00BED368;
extern int BossKeySfx;
extern int BossIsDying;
extern int lbl_00BD4CF0;                     /* start of stage */
extern int lbl_0011ED30;
extern int lbl_0013420C;                     /* boss camera inited */
extern float lbl_00118D8C;
extern float lbl_00118DA0;
extern float SPF;
extern unsigned __int64 AuxLevels;
extern float lbl_00118D88;                   /* BOSS_MIN_FLIP_ANGLE, degrees */
extern char lbl_00118DB8[];
extern char lbl_00118DDC[];
extern char lbl_00118E00[];
extern char lbl_00118E98[];
extern float piv_xpt[3];

float NormalVector2D(float *v);
float SlowNormalVector2D(float *v);
float PointViewDist(float *pos, float rad);
void MulBodyVecMat4(float *vin, float *vout, float (*M)[4]);
float GetPlayerAvgPos(float *avgpos, float *minp, float *maxp, int mode);
void GetYawPitch(float *dvec, float *yawp, float *pitp);
void BossCamGetCurrent(void);
void BossCamLimitAttn(float *attn);
void BossCamLimit(float yaw, float dist, float pitch);
void xyprintfc(int color, int x, int y, const char *fmt, ...);

/* Copy of bosscam.8.c's, dropped by cc.py. */
static float GetActualAvgVec(float *pavg, float *attn, int watchboss)
{
    float pn, yaw2, dist1, yaw, dist2;
    float vec1[3], dpos[3], vec2[3];
    float d, yaw1;
    struct player *pp;
    int i, n;

    n = 0;
    pn = 0.0f;
    dist1 = 0.0f;
    dist2 = 0.0f;
    for (i = -1; i < 4; i++) {
        pp = &players[i];
        if (i < 0) {
            if (!watchboss)
                continue;
            dpos[0] = attn[0] - BossCritInst->objgrp.attn_pos[0];
            dpos[1] = attn[1] - BossCritInst->objgrp.attn_pos[1];
            dpos[2] = attn[2] - BossCritInst->objgrp.attn_pos[2];
        } else {
            if (pp->state != 1)
                continue;
            if (pp->anim_flag & 0x20) {
                dpos[0] = attn[0] - pp->savepos[0];
                dpos[1] = attn[1] - pp->savepos[1];
                dpos[2] = attn[2] - pp->savepos[2];
            } else {
                dpos[0] = attn[0] - pp->objgrp.worldmat[3][0];
                dpos[1] = attn[1] - pp->objgrp.worldmat[3][1];
                dpos[2] = attn[2] - pp->objgrp.worldmat[3][2];
            }
        }
        d = NormalVector2D(dpos);
        if (d > dist1) {
            if (dist1 > 0.0) {
                vec2[0] = vec1[0];
                vec2[1] = vec1[1];
                vec2[2] = vec1[2];
                dist2 = dist1;
            }
            vec1[0] = dpos[0];
            vec1[1] = dpos[1];
            vec1[2] = dpos[2];
            dist1 = d;
            n++;
        } else if (d > dist2) {
            vec2[0] = dpos[0];
            vec2[1] = dpos[1];
            vec2[2] = dpos[2];
            dist2 = d;
            n++;
        }
        pn += 1.0;
    }
    if (!n)
        return 0.0f;
    yaw1 = (float)atan2(vec1[0], vec1[2]);
    if (n == 1) {
        yaw = yaw1;
        if (AuxLevels & n)
            xyprintfc(0xffff00, n, 0x22, lbl_00118DB8, RAD2DEG(yaw), vec1[0], vec1[1], vec1[2]);
    } else {
        yaw2 = (float)atan2(vec2[0], vec2[2]);
        yaw = WRAPANG((yaw2 + yaw1) * 0.5);
        if (fabs(WRAPANG(yaw - yaw1)) > PI / 2)
            yaw = WRAPANG(yaw + PI);
        if (fabs(WRAPANG(yaw1 - yaw2)) > DEG2RAD(lbl_00118D88)) {
            if (fabs(WRAPANG(BossCam->yaw - yaw)) > PI / 2)
                yaw = WRAPANG(yaw + PI);
        }
        if (AuxLevels & 1) {
            xyprintfc(0xffff00, 1, 0x22, lbl_00118DDC, RAD2DEG(yaw1), vec1[0], vec1[1], vec1[2]);
            xyprintfc(0xffff00, 1, 0x23, lbl_00118E00, RAD2DEG(yaw2), vec2[0], vec2[1], vec2[2]);
        }
    }
    pavg[0] = -(float)sin(yaw);
    pavg[1] = 0.0f;
    pavg[2] = -(float)cos(yaw);
    return pn;
}

/* Copy of bosscam.8.c's, dropped by cc.py. */
static __declspec(noinline) void GetBossAvgPos(float *avgpos, float *minp, float *maxp, float n, int mode)
{
    float max[3], min[3];
    float invn, scale;
    float *bp;

    bp = BossCritInst->objgrp.attn_pos;
    if (n <= 0.0) {
        avgpos[0] = bp[0];
        avgpos[1] = bp[1];
        avgpos[2] = bp[2];
        return;
    }
    if (!mode) {
        n += 1.0;
        invn = 1.0 / n;
        scale = (n - 1.0) * invn;
        avgpos[0] *= scale;
        avgpos[1] *= scale;
        avgpos[2] *= scale;
        avgpos[0] += invn * bp[0];
        avgpos[1] += invn * bp[1];
        avgpos[2] += invn * bp[2];
        return;
    }
    if (maxp) {
        max[0] = maxp[0];
        max[1] = maxp[1];
        max[2] = maxp[2];
    } else {
        max[0] = -1e20f;
        max[1] = -1e20f;
        max[2] = -1e20f;
    }
    if (minp) {
        min[0] = minp[0];
        min[1] = minp[1];
        min[2] = minp[2];
    } else {
        min[0] = 1e20f;
        min[1] = 1e20f;
        min[2] = 1e20f;
    }
    avgpos[0] = ((min[0] < bp[0] ? min[0] : bp[0]) + (max[0] > bp[0] ? max[0] : bp[0])) * 0.5;
    avgpos[1] = ((min[1] < bp[1] ? min[1] : bp[1]) + (max[1] > bp[1] ? max[1] : bp[1])) * 0.5;
    avgpos[2] = ((min[2] < bp[2] ? min[2] : bp[2]) + (max[2] > bp[2] ? max[2] : bp[2])) * 0.5;
}

static __inline float ViewDist(struct newcam *cam, float *pos, float rad)
{
    MulBodyVecMat4(pos, piv_xpt, cam->mat);
    return PointViewDist(piv_xpt, rad);
}

/* Copy of bosscam.10.c's, dropped by cc.py. */
static __declspec(noinline) float GetPlayerViewDist(struct newcam *cam)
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

void BossCamBossCalc(void)
{
    float pn, dp2;
    float pavg[3];
    float (*bossmat)[4];
    int newattn;
    float dist, bossrad, yaw, pitch, maxdist;
    float dvec[3], attn[3];
    float *bp, *p;
    float dp, d, nd;
    int na;
    unsigned int mask;
    struct newcam *cam;

    lbl_00BD4CF0 = newattn = 0;
    bossmat = BossCritInst->initmat;
    BossCam->cur_max_dist = BossCamData->dist;
    if (lbl_0011ED30)
        BossCam->cur_max_dist *= lbl_00118D8C;
    {
        float dattn[3];
        dattn[0] = (BossCamData->pos1[0] - BossCamData->pos0[0]) * BossCam->dist_frac + BossCamData->pos0[0];
        dattn[1] = (BossCamData->pos1[1] - BossCamData->pos0[1]) * BossCam->dist_frac + BossCamData->pos0[1];
        dattn[2] = (BossCamData->pos1[2] - BossCamData->pos0[2]) * BossCam->dist_frac + BossCamData->pos0[2];
        if (lbl_0013420C) {
            na = 1;
            if (lbl_00BED368 && lbl_00BED2A0.node) {
                bp = lbl_00BED2A0.attn_pos;
                attn[0] = bp[0] + BossCamData->wizofs[0];
                attn[1] = bp[1] + BossCamData->wizofs[1];
                attn[2] = bp[2] + BossCamData->wizofs[2];
                bossrad = 4.0f;
                na = 2;
            } else if (BossKeySfx >= 0 && Effects[BossKeySfx].node) {
                bp = Effects[BossKeySfx].node->mat[3];
                attn[0] = BossCamData->keyofs[0] + bp[0];
                attn[1] = BossCamData->keyofs[1] + bp[1];
                attn[2] = BossCamData->keyofs[2] + bp[2];
                na = 2;
                bossrad = 5.0f;
            } else if (lbl_00BED368 || BossIsDying) {
                attn[0] = BossCam->attn[0];
                attn[1] = BossCam->attn[1];
                attn[2] = BossCam->attn[2];
                bp = attn;
                bossrad = 5.0f;
            } else if (BossCritInst && BossCritInst->type) {
                float tmax[3], tmin[3];

                if (BossCamData->flags & 0x10) {
                    pn = GetPlayerAvgPos(pavg, tmin, tmax, 1);
                    GetBossAvgPos(pavg, tmin, tmax, pn, 1);
                    p = pavg;
                } else if (BossCamData->flags & 1) {
                    p = BossCritInst->objgrp.attn_pos;
                } else {
                    p = BossCritInst->initpos;
                }
                attn[0] = dattn[0] + p[0];
                attn[1] = dattn[1] + p[1];
                attn[2] = dattn[2] + p[2];
                bp = BossCritInst->objgrp.attn_pos;
                bossrad = BossCritInst->type->hht;
            } else {
                attn[0] = dattn[0] + BossCritInst->initpos[0];
                attn[1] = dattn[1] + BossCritInst->initpos[1];
                attn[2] = dattn[2] + BossCritInst->initpos[2];
                bp = attn;
                bossrad = 5.0f;
            }
            dvec[0] = BossCam->attn[0] - attn[0];
            dvec[1] = BossCam->attn[1] - attn[1];
            dvec[2] = BossCam->attn[2] - attn[2];
            if (SPF > 0.0 && sqrt(dvec[2] * dvec[2] + dvec[1] * dvec[1] + dvec[0] * dvec[0]) > lbl_00118DA0 * SPF)
                newattn = na;
        } else {
            attn[0] = dattn[0] + BossCritInst->initpos[0];
            attn[1] = dattn[1] + BossCritInst->initpos[1];
            attn[2] = dattn[2] + BossCritInst->initpos[2];
            bp = attn;
            bossrad = BossCritInst->type->hht;
        }
    }
    if (BossCamData->flags & 0x20) {
        float tmin[3], tmax[3];

        pn = GetPlayerAvgPos(pavg, tmin, tmax, 1);
        if (BossCamData->flags & 8)
            GetBossAvgPos(pavg, tmin, tmax, pn, 1);
        pavg[0] = BossCam->attn[0] - pavg[0];
        pavg[1] = BossCam->attn[1] - pavg[1];
        pavg[2] = BossCam->attn[2] - pavg[2];
        if (NormalVector2D(pavg) < 1.0)
            pn = 0.0f;
    } else {
        pn = GetActualAvgVec(pavg, BossCam->attn, BossCamData->flags & 8);
    }
    if (pn == 0.0) {
        yaw = BossCam->yaw;
    } else {
        if (lbl_0013420C) {
            dvec[0] = BossCam->pos[0] - BossCam->attn[0];
            dvec[1] = 0.0f;
            dvec[2] = BossCam->pos[2] - BossCam->attn[2];
            SlowNormalVector2D(dvec);
            if (!(BossCamData->flags & 4)) {
                dp = pavg[2] * bossmat[2][2] + pavg[0] * bossmat[2][0];
                d = dp >= BossCamData->cosang ? pavg[2] * dvec[2] + pavg[0] * dvec[0] : -1.0f;
            } else {
                dp = -1.0f;
                d = -1.0f;
            }
            if (!(BossCamData->flags & 2)) {
                float npavg[3];

                npavg[0] = pavg[0] * -1.0;
                npavg[1] = pavg[1] * -1.0;
                npavg[2] = pavg[2] * -1.0;
                dp2 = npavg[2] * bossmat[2][2] + npavg[0] * bossmat[2][0];
                if ((dp2 >= BossCamData->cosang ? npavg[2] * dvec[2] + npavg[0] * dvec[0] : -1.0f) > d) {
                    dp = dp2;
                    pavg[0] = npavg[0];
                    pavg[1] = npavg[1];
                    pavg[2] = npavg[2];
                }
            }
        } else {
            dp = pavg[2] * bossmat[2][2] + pavg[0] * bossmat[2][0];
        }
        if (dp < BossCamData->cosang) {
            d = atan2(bossmat[2][0], bossmat[2][2]);
            if (pavg[2] * bossmat[2][0] - pavg[0] * bossmat[2][2] >= 0.0)
                d = d - BossCamData->angle + PI;
            else
                d = d + BossCamData->angle + PI;
        } else {
            d = atan2(pavg[0], pavg[2]) + PI;
        }
        yaw = WRAPANG(d);
    }
    if (!lbl_0013420C) {
        dvec[0] = BossCam->attn[0] - lbl_00B891C4->pos[0];
        dvec[1] = BossCam->attn[1] - lbl_00B891C4->pos[1];
        dvec[2] = BossCam->attn[2] - lbl_00B891C4->pos[2];
        BossCam->viewdist = 0.0f;
        dist = (float)sqrt(dvec[2] * dvec[2] + dvec[1] * dvec[1] + dvec[0] * dvec[0]);
    } else {
        maxdist = BossCamData->dist;
        mask = BossCamData->flags & 0xFFFFFCFF;
        cam = BossCam;
        dp2 = GetPlayerViewDist(cam);
        d = ViewDist(cam, bp, bossrad);
        if (d < dp2)
            dp2 = d;
        BossCam->viewdist = dp2;
        if (lbl_00BED368)
            maxdist *= 2.0f;
        nd = BossCam->dist;
        if (BossCam->viewdist < 0.0f) {
            nd += 10.0;
            mask |= 0x200;
        } else if (BossCam->viewdist < 2.0 && nd < maxdist) {
            nd += (2.5 - BossCam->viewdist) * 2.0;
            mask |= 0x200;
        } else if (BossCam->viewdist < 2.25 && nd < maxdist && (BossCamData->flags & 0x200)) {
            nd += (2.5 - BossCam->viewdist) * 2.0;
            mask |= 0x200;
        } else if (BossCam->viewdist > 4.0) {
            nd -= BossCam->viewdist - 2.5;
            mask |= 0x100;
        } else if (BossCam->viewdist > 2.5 && (BossCamData->flags & 0x100)) {
            nd -= BossCam->viewdist - 2.5;
            mask |= 0x100;
        }
        BossCamData->flags = mask;
        dist = nd < BossCamData->mindist ? BossCamData->mindist : maxdist * 2.0 < nd ? maxdist * 2.0 : nd;
    }
    d = BossCam->dist - dist;
    if (BossCamData->dist - BossCamData->mindist > 0.01)
        BossCam->dist_frac = (BossCam->dist - BossCamData->mindist) / (BossCamData->dist - BossCamData->mindist);
    else
        BossCam->dist_frac = 1.0f;
    nd = BossCam->dist_frac;
    BossCam->dist_frac = nd < 0.0 ? 0.0 : nd > 1.0 ? 1.0 : nd;
    if (fabs(d) < 10.0)
        pitch = -((BossCamData->maxpitch - BossCamData->minpitch) * BossCam->dist_frac + BossCamData->minpitch);
    else
        pitch = BossCam->pitch;
    if (!lbl_0013420C) {
        BossCam->attn[0] = attn[0];
        BossCam->attn[1] = attn[1];
        BossCam->attn[2] = attn[2];
        BossCam->attn_ref[0] = attn[0];
        BossCam->attn_ref[1] = attn[1];
        BossCam->attn_ref[2] = attn[2];
        BossCamGetCurrent();
        return;
    }
    if (newattn) {
        BossCamLimitAttn(attn);
        dvec[0] = BossCam->attn[0] - BossCam->pos[0];
        dvec[1] = BossCam->attn[1] - BossCam->pos[1];
        dvec[2] = BossCam->attn[2] - BossCam->pos[2];
        dist = (float)sqrt(dvec[2] * dvec[2] + dvec[1] * dvec[1] + dvec[0] * dvec[0]);
        GetYawPitch(dvec, &yaw, &pitch);
        BossCam->yaw = yaw;
        BossCam->pitch = pitch;
        if (dist > BossCam->dist || newattn >= 2)
            BossCam->dist = dist;
        if ((AuxLevels & 1) && (AuxLevels & 0x10))
            xyprintfc(0xffff00, 1, 0x21, lbl_00118E98, RAD2DEG(yaw), dist, RAD2DEG(pitch));
        return;
    }
    BossCamLimitAttn(attn);
    BossCamLimit(yaw, dist, pitch);
}
