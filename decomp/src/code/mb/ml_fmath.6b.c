/* code\mb\ml_fmath.c (ml_fmath.6b.c): RollMat3. */

#include "mb/ml_fmath.h"

#define ROT(ui, uj, c, s)                           {                                                   float t = c * ui - s * uj;                      uj = c * uj + s * ui;                           ui = t;                                     }

void RollMat3(float angle, float (*uv)[4])
{
    float s, c;
    double a = angle;

    if (fabs(a) < 0.0001)
        return;
    {
        s = sin(a);
        c = cos(a);
        ROT(uv[0][0], uv[1][0], c, s);
        ROT(uv[0][1], uv[1][1], c, s);
        ROT(uv[0][2], uv[1][2], c, s);
    }
}
