/* code\game\bosscam.c, eighth part: 0x1D6D0-0x1DCB9 (GetActualAvgVec,
 * GetBossAvgPos), the statics that take attn in edi (GetActualAvgVec) and
 * avgpos, minp, maxp in edx, edi, esi (GetBossAvgPos). cl only gives them
 * that convention with a caller in the translation unit, so a draft of
 * BossCamBossCalc (0x1F040, asm) follows them; cc.py drops the draft, which
 * lies outside the unit's range, and statics.txt exports both statics for
 * the asm BossCamBossCalc. Non-matching: the logic and instructions are the
 * original's. yaw1 is a double, which gives GetActualAvgVec the original's
 * frame and slots; what is left is cl 13.00.9466 reloading yaw from its stack
 * slot in the WRAPANG steps (9254 kept it on the x87 stack), and in
 * GetBossAvgPos keeping invn in a register and n in memory where 9254 did the
 * opposite. */
#include <math.h>
#include "game/newcam.h"
#include "game/critter.h"
#include "shared/player.h"
#include "shared/gdl_static.h"

#define PI 3.141592654
#define RAD2DEG(a) ((float)((a) * 180.0) / PI)
#define DEG2RAD(a) ((float)((a) * PI) / 180.0)
#define WRAPANG(a) ((a) > PI ? (a) - 6.283185308 : (a) <= -PI ? (a) + 6.283185308 : (a))

extern struct newcam *BossCam;
extern struct crit_inst *BossCritInst;
extern unsigned __int64 AuxLevels;
extern float lbl_00118D88;                   /* BOSS_MIN_FLIP_ANGLE, degrees */
extern char lbl_00118DB8[];
extern char lbl_00118DDC[];
extern char lbl_00118E00[];

float NormalVector2D(float *v);
void xyprintfc(int color, int x, int y, const char *fmt, ...);

GDL_STATIC float GetActualAvgVec(float *pavg, float *attn, int watchboss)
{
    float pn, yaw2, dist1, yaw, dist2;
    float vec1[3], dpos[3], vec2[3];
    float d;
    double yaw1;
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

GDL_STATIC __declspec(noinline) void GetBossAvgPos(float *avgpos, float *minp, float *maxp, float n, int mode)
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

/* Draft, dropped by cc.py: only here to call the two statics. Off cl 13,
 * as bosscam.11.c has the real BossCamBossCalc. */
#ifdef _MSC_VER
void BossCamBossCalc(void)
{
    float minp[3], maxp[3], dir[3];
    float n;

    n = GetActualAvgVec(dir, BossCam->attn, 1);
    GetBossAvgPos(BossCam->attn, minp, maxp, n, 1);
    GetBossAvgPos(BossCam->attn_ref, maxp, minp, n, 0);
}
#endif
