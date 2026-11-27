/* code\fakeps2\vucode.c: matrix and vector helpers for the PS2 renderer.
 * pbScaleMatrix and pbVec3Len are not in the retail image. */
#include "fakeps2/vu0.h"

void pbApplyMatrix(float *dst, float *v, float (*m)[4])
{
    sceVu0ApplyMatrix(dst, m, v);
}

void pbApplySRMatrix(float *dst, float *v, float (*m)[4])
{
    OptMathApplyMatrix3By4(dst, m, v);
}

float pbVec3LenSq(float *vec)
{
    return sceVu0InnerProduct(vec, vec);
}
