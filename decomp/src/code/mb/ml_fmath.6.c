/* code\mb\ml_fmath.c (ml_fmath.6.c): YawMat3. */

#include "mb/ml_fmath.h"

#define ROT(ui, uj, c, s)                           {                                                   float t = c * ui - s * uj;                      uj = c * uj + s * ui;                           ui = t;                                     }

void YawMat3(float angle, float (*uv)[4])
{
    double a = angle;

    if (fabs(a) < 0.0001)
        return;
    {
        sint = sin(a);
        cost = cos(a);
        ROT(uv[0][0], uv[2][0], cost, sint);
        ROT(uv[0][1], uv[2][1], cost, sint);
        ROT(uv[0][2], uv[2][2], cost, sint);
    }
}
