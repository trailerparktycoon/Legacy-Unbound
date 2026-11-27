/* code\mb\ml_fmath.c (ml_fmath.9.c): PitchMat3.
   Non-matching (docs/matching.md, Parked). */

#include "mb/ml_fmath.h"

/* Rotate the rows or columns ui and uj of uv by the angle with cosine c and sine s. */
#define ROT(ui, uj, c, s)                       \
    {                                           \
        float t = c * ui - s * uj;              \
        uj = c * uj + s * ui;                   \
        ui = t;                                 \
    }

void PitchMat3(float angle, float (*uv)[4])
{
    float s, c;

    if (fabs(angle) < 0.0001)
        return;
    {
        s = sin(angle);
        c = cos(angle);
        ROT(uv[1][0], uv[2][0], c, s);
        ROT(uv[1][1], uv[2][1], c, s);
        ROT(uv[1][2], uv[2][2], c, s);
    }
}
