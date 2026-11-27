/* code\mb\ml_fmath.c (ml_fmath.8.c): ScaleMat4Vec3, WYawMat3, WPitchMat3 and WRollMat3.
   Non-matching (docs/matching.md, Parked). */

#include "mb/ml_fmath.h"

void ScaleMat4Vec3(float (*a)[4], float (*b)[4], float *s)
{
    int i;

    for (i = 0; i < 3; i++) {
        b[i][0] = a[i][0] * s[0];
        b[i][1] = a[i][1] * s[1];
        b[i][2] = a[i][2] * s[2];
    }
}

/* Rotate the rows or columns ui and uj of uv by the angle with cosine c and sine s. */
#define ROT(ui, uj, c, s)                       \
    {                                           \
        float t = c * ui - s * uj;              \
        uj = c * uj + s * ui;                   \
        ui = t;                                 \
    }

void WYawMat3(float angle, float (*uv)[4])
{
    float sint, c;
    double a = angle;

    if (fabs(a) < 0.0001)
        return;
    {
        sint = sin(a);
        c = cos(a);
        ROT(uv[0][0], uv[0][2], c, sint);
        ROT(uv[1][0], uv[1][2], c, sint);
        ROT(uv[2][0], uv[2][2], c, sint);
    }
}

void WPitchMat3(float angle, float (*uv)[4])
{
    float s, c;

    if (fabs(angle) < 0.0001)
        return;
    {
        s = sin(angle);
        c = cos(angle);
        ROT(uv[0][1], uv[0][2], c, s);
        ROT(uv[1][1], uv[1][2], c, s);
        ROT(uv[2][1], uv[2][2], c, s);
    }
}

void WRollMat3(float angle, float (*uv)[4])
{
    float s, c;

    if (fabs(angle) < 0.0001)
        return;
    {
        s = sin(angle);
        c = cos(angle);
        ROT(uv[0][0], uv[0][1], c, s);
        ROT(uv[1][0], uv[1][1], c, s);
        ROT(uv[2][0], uv[2][1], c, s);
    }
}
