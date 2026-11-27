/* code\mb\ml_fmath.c (ml_fmath.c) */

#include "mb/ml_fmath.h"

void CopyMat4(float (*a)[4], float (*b)[4])
{
    sceVu0CopyMatrix(b, a);
}

void CopyMat3(float (*a)[4], float (*b)[4])
{
    OptMathCopyMatrix3By4(b, a);
}

void InvertMat4(float (*mat)[4], float (*mat2)[4])
{
    OptMathTransposeMatrix3By3(mat2, mat);
    mat2[0][3] = 0;
    mat2[1][3] = 0;
    mat2[2][3] = 0;
    mat2[3][0] = (mat[0][0] * mat[3][0] + mat[0][1] * mat[3][1] + mat[0][2] * mat[3][2]) * -1.0;
    mat2[3][1] = (mat[1][0] * mat[3][0] + mat[1][1] * mat[3][1] + mat[1][2] * mat[3][2]) * -1.0;
    mat2[3][2] = (mat[2][0] * mat[3][0] + mat[2][1] * mat[3][1] + mat[2][2] * mat[3][2]) * -1.0;
    mat2[3][3] = 1.0f;
}
