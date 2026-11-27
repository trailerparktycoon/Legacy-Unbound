/* code/game/camera.c, ninth part: _ShakeCamera. receive_yaw, rotate_camera and
 * _DoShake are parked; the _DoShake draft is kept under #if 0 (case 2 differs:
 * the target keeps cos/sin(ang)*amp live on the x87 stack and reloads ang from
 * its slot, ours re-adds through fld st(0)). */

/* camera.c file statics */
extern int lbl_0013429C;     /* shake active */
extern int lbl_001342E4;     /* shake mode */
extern int lbl_00134344;     /* shake priority */
extern int lbl_00134348;     /* shake time left */
extern int lbl_00134370;     /* shake delay */
extern float lbl_0013427C;   /* shake amplitude */

void ShakeCamera(int mode, int delay, int time, float amp, int pri)
{
    if (lbl_0013429C == 0 || pri >= lbl_00134344) {
        lbl_001342E4 = mode;
        lbl_00134370 = delay;
        lbl_0013429C = 1;
        lbl_00134348 = time;
        lbl_0013427C = amp;
        lbl_00134344 = pri;
    }
}

#if 0
#include <math.h>

extern int vb_elapsed;
extern int help;
extern int paused;

float FixAngle(float a);

void DoShake(float *a, float *b)
{
    float ang, dx, dz;

    if (lbl_0013429C == 0)
        return;
    if (paused | help)
        return;

    lbl_00134348 -= vb_elapsed;
    if (lbl_00134348 < 0) {
        lbl_0013429C = 0;
        lbl_00134344 = 0;
    }
    lbl_00134370 -= vb_elapsed;
    if (lbl_00134370 < 0)
        lbl_00134370 = 0;

    switch (lbl_001342E4) {
    case 0:
        if (lbl_00134370 > 0)
            return;
        ang = lbl_00134348 * 0.6632251158444444;
        ang = FixAngle(ang);
        b[0] += cos(ang) * lbl_0013427C;
        b[2] += sin(ang) * lbl_0013427C;
        break;
    case 1:
        if (lbl_00134370 > 0)
            return;
        ang = lbl_00134348 * 0.6632251158444444;
        ang = FixAngle(ang);
        a[0] += cos(ang) * lbl_0013427C;
        a[2] += sin(ang) * lbl_0013427C;
        break;
    case 2:
        if (lbl_00134370 > 0)
            return;
        ang = lbl_00134348 * 0.6632251158444444;
        ang = FixAngle(ang);
        dx = cos(ang) * lbl_0013427C;
        b[0] += dx;
        dz = sin(ang) * lbl_0013427C;
        b[2] += dz;
        a[0] += dx;
        a[2] += dz;
        break;
    }
}
#endif
