/* code/game/camera.c, twenty-fourth part: _DoShake. */
#include <math.h>

/* camera.c file statics */
extern int lbl_0013429C;     /* shake active */
extern int lbl_001342E4;     /* shake mode */
extern int lbl_00134344;     /* shake priority */
extern int lbl_00134348;     /* shake time left */
extern int lbl_00134370;     /* shake delay */
extern float lbl_0013427C;   /* shake amplitude */

extern int vb_elapsed;
extern int help;
extern int paused;

float FixAngle(float a);

void DoShake(float *a, float *b)
{
    float ang;
    double dx, dz;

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
        b[0] = b[0] + dx;
        dz = sin(ang) * lbl_0013427C;
        b[2] = b[2] + dz;
        a[0] = a[0] + dx;
        a[2] = a[2] + dz;
        break;
    }
}
