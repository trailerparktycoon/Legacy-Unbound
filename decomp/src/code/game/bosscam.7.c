/* code\game\bosscam.c, seventh part: 0x1D4E0-0x1D687 (LimitCamVal2), the
 * static that takes isang in eax and vel in ecx. cl only gives it that
 * convention with a caller in the translation unit; its callers
 * BossCamLimitAttn and BossCamLimit follow it. statics.txt exports
 * LimitCamVal2 for bosscam.12.c, which includes this file. */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "game/newcam.h"
#include "shared/gdl_static.h"

#define RAD2DEG(a) ((a) * 180.0 / 3.141592654)

extern float SPF;
extern float FPS;
extern struct newcam *BossCam;
extern float lbl_00118D90[2];                /* yaw velocity, acceleration */
extern float lbl_00118D98[2];                /* pitch velocity, acceleration */
extern float lbl_00118DA0[2];                /* dist velocity, acceleration */
extern float lbl_00118DB0[2];                /* attn direction velocity, acceleration */
extern unsigned __int64 AuxLevels;
extern char lbl_00118E24[];
extern char lbl_00118E3C[];
extern char lbl_00118E50[];

float NormalVector(float *v);
void xyprintfc(int color, int x, int y, const char *fmt, ...);

GDL_STATIC float LimitCamVal2(float curval, float destval, float *vel, float maxveln, float maxvelp,
                          float accel, int isang, float slowstart)
{
    float dvel, v_abs, dval_abs, slowvel, v, dval;

    dvel = SPF * accel;
    dval = destval - curval;
    if (isang) {
        if (dval > 3.141592654)
            dval -= 6.283185308;
        else if (dval <= -3.141592654)
            dval += 6.283185308;
    }
    v = *vel;
    dval_abs = (float)fabs(dval);
    v_abs = (float)fabs(v);
    slowvel = SPF * maxvelp * slowstart;
    if (slowstart > 0.0 && v_abs < slowvel && dval_abs < slowvel) {
        v = 0.0f;
    } else if ((v_abs + dvel) * SPF > dval_abs) {
        v = dval * FPS;
    } else {
        if (v_abs / accel >= dval_abs / v_abs) {
            if (v > 0.0) {
                v -= dvel;
                if (v < 0.0)
                    v = 0.0f;
            } else {
                v += dvel;
                if (v > 0.0)
                    v = 0.0f;
            }
        } else if (dval > 0.0) {
            v += dvel;
        } else {
            v -= dvel;
        }
        if (v < maxveln)
            v = maxveln;
        else if (v > maxvelp)
            v = maxvelp;
    }
    *vel = v;
    return v * SPF + curval;
}

/* BossCamLimitAttn and BossCamLimit (0x1DE80-0x1E41F) follow, so cl gives
 * LimitCamVal2 its register convention. cc.py drops them here (they lie
 * outside this unit's range); bosscam.12.c includes this file for them.
 * They are file statics in the original, global here so cl emits them
 * with no caller in the translation unit and bosscam.10.c and bosscam.11.c
 * link to them. */
void BossCamLimitAttn(float *attn)
{
    float dv[3];
    char buf[32];
    float d, maxvel;
    int i, x;

    dv[0] = attn[0] - BossCam->attn_ref[0];
    dv[1] = attn[1] - BossCam->attn_ref[1];
    dv[2] = attn[2] - BossCam->attn_ref[2];
    d = NormalVector(dv);
    if (d <= 0.001) {
        BossCam->attn_dist = 0.0f;
        BossCam->attn_dist_vel = 0.0f;
        BossCam->attn_vel_dir[0] = 0.0f;
        BossCam->attn_vel_dir[1] = 0.0f;
        BossCam->attn_vel_dir[2] = 0.0f;
        BossCam->attn_vel_dir_vel[0] = 0.0f;
        BossCam->attn_vel_dir_vel[1] = 0.0f;
        BossCam->attn_vel_dir_vel[2] = 0.0f;
        BossCam->attn[0] = attn[0];
        BossCam->attn[1] = attn[1];
        BossCam->attn[2] = attn[2];
        BossCam->attn_ref[0] = attn[0];
        BossCam->attn_ref[1] = attn[1];
        BossCam->attn_ref[2] = attn[2];
    } else {
        if (BossCam->attn_dist <= 0.0) {
            BossCam->attn_dist = LimitCamVal2(BossCam->attn_dist, d, &BossCam->attn_dist_vel,
                                              -lbl_00118DA0[0], lbl_00118DA0[0], lbl_00118DA0[1],
                                              0, 0.0f);
            BossCam->attn_vel_dir[0] = dv[0];
            BossCam->attn_vel_dir[1] = dv[1];
            BossCam->attn_vel_dir[2] = dv[2];
            BossCam->attn_vel_dir_vel[0] = 0.0f;
            BossCam->attn_vel_dir_vel[1] = 0.0f;
            BossCam->attn_vel_dir_vel[2] = 0.0f;
        } else {
            if (dv[2] * BossCam->attn_vel_dir[2] + dv[1] * BossCam->attn_vel_dir[1]
                    + dv[0] * BossCam->attn_vel_dir[0] < 0.965) {
                BossCam->attn_dist = 0.0f;
                BossCam->attn_ref[0] = BossCam->attn[0];
                BossCam->attn_ref[1] = BossCam->attn[1];
                BossCam->attn_ref[2] = BossCam->attn[2];
            } else {
                BossCam->attn_dist = LimitCamVal2(BossCam->attn_dist, d, &BossCam->attn_dist_vel,
                                                  -lbl_00118DA0[0], lbl_00118DA0[0],
                                                  lbl_00118DA0[1], 0, 0.0f);
            }
            maxvel = -lbl_00118DB0[0];
            for (i = 0; i < 3; i++)
                BossCam->attn_vel_dir[i] = LimitCamVal2(BossCam->attn_vel_dir[i], dv[i],
                                                        &BossCam->attn_vel_dir_vel[i], maxvel,
                                                        lbl_00118DB0[0], lbl_00118DB0[1], 0, 0.0f);
        }
        BossCam->attn[0] = BossCam->attn_dist * BossCam->attn_vel_dir[0] + BossCam->attn_ref[0];
        BossCam->attn[1] = BossCam->attn_dist * BossCam->attn_vel_dir[1] + BossCam->attn_ref[1];
        BossCam->attn[2] = BossCam->attn_dist * BossCam->attn_vel_dir[2] + BossCam->attn_ref[2];
    }
    if (AuxLevels & 0x10) {
        sprintf(buf, lbl_00118E24, attn[0], attn[1], attn[2]);
        x = strlen(buf) + 2;
        if (AuxLevels & 1) {
            x = 0x3f - x;
            xyprintfc(0xffff00, x, 0x22, lbl_00118E3C, BossCam->attn_ref[0], BossCam->attn_ref[1],
                      BossCam->attn_ref[2]);
            xyprintfc(0xffff00, x, 0x23, buf);
        }
    }
}

void BossCamLimit(float yaw, float dist, float pitch)
{
    BossCam->yaw = LimitCamVal2(BossCam->yaw, yaw, &BossCam->yaw_vel, -lbl_00118D90[0],
                                lbl_00118D90[0], lbl_00118D90[1], 1, 0.1f);
    BossCam->dist = LimitCamVal2(BossCam->dist, dist, &BossCam->dist_vel,
                                 -lbl_00118DA0[0] * 0.25, lbl_00118DA0[0], lbl_00118DA0[1], 0,
                                 0.1f);
    BossCam->pitch = LimitCamVal2(BossCam->pitch, pitch, &BossCam->pitch_vel, -lbl_00118D98[0],
                                  lbl_00118D98[0], lbl_00118D98[1], 1, 0.1f);
    if ((AuxLevels & 1) && (AuxLevels & 0x10))
        xyprintfc(0xffff00, 1, 0x21, lbl_00118E50, RAD2DEG(yaw), dist, RAD2DEG(pitch));
}
