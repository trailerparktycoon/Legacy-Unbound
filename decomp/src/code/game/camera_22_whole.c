/* code\game\camera.c, 0x24F00-0x250D7: adjust_position, avoid_vibration
 * and NextPlayer, register-argument statics (the position in edx, the
 * camera number in eax). camera.22d.c (adjust_position) and camera.22.c
 * (avoid_vibration, NextPlayer) both include this file, so cl sees the
 * whole run with its conventions; objfix drops the copies outside each
 * unit and statics.txt exports what the other units call. A stand-in
 * caller at the end gives cl the convention; objfix drops it too. */

#include "shared/gdl_static.h"
#include "shared/player.h"
#include "game/camera.h"

#define posbuf lbl_00BEBF40
#define posbuf_idx lbl_00BEC00C

extern float posbuf[7][3];                   /* recent camera positions */
extern int posbuf_idx;
extern struct CAMERA lbl_00BEB5E0[NUM_CAMERAS];  /* Cam */

/* the average of the buffered positions, written to pos */
GDL_STATIC void adjust_position(float *pos)
{
    float sum[3];
    float scale;
    float *p;
    int i;

    if (posbuf_idx > 0) {
        sum[0] = 0.0f;
        sum[1] = 0.0f;
        sum[2] = 0.0f;
        p = posbuf[0];
        for (i = posbuf_idx; i > 0; i--) {
            sum[0] += p[0];
            sum[1] += p[1];
            sum[2] += p[2];
            p += 3;
        }
        scale = 1.0 / posbuf_idx;
        sum[0] *= scale;
        sum[1] *= scale;
        sum[2] *= scale;
        pos[0] = sum[0];
        pos[1] = sum[1];
        pos[2] = sum[2];
    }
}

GDL_STATIC void avoid_vibration(float *pos)
{
    int i;

    if (posbuf_idx == 6) {
        for (i = 0; i < 6; i++) {
            posbuf[i][0] = posbuf[i + 1][0];
            posbuf[i][1] = posbuf[i + 1][1];
            posbuf[i][2] = posbuf[i + 1][2];
        }
    }
    posbuf[posbuf_idx][0] = pos[0];
    posbuf[posbuf_idx][1] = pos[1];
    posbuf[posbuf_idx][2] = pos[2];
    if (posbuf_idx < 6)
        posbuf_idx++;
    adjust_position(pos);
}

/* the next living player after Cam[num].pn, who becomes pn */
GDL_STATIC struct OBJGRP *NextPlayer(int num)
{
    int p = lbl_00BEB5E0[num].pn;
    struct player *pl;
    int i = 4;

    do {
        pl = &players[p];
        if (pl->state == 1 || pl->state == 4) {
            lbl_00BEB5E0[num].pn = p;
            return &pl->objgrp;
        }
        if (++p >= 4)
            p = 0;
    } while (--i > 0);
    return 0;
}

#ifdef _MSC_VER
int do_camera(int num)
{
    float pos[3];

    avoid_vibration(pos);
    return (int)NextPlayer(num);
}
#endif
