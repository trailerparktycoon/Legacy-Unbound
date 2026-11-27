/* code\mb\ml_fmath.c (ml_fmath.10.c): CreateDirMatrix.
   Non-matching (docs/matching.md, Parked). */

#include "mb/ml_fmath.h"

void CreateDirMatrix(float (*mat)[4], const float *dir, const float *camz)
{
    float pyr[3];
    float z = dir[2], y = dir[1], x = dir[0];

    if (x * x + y * y + z * z < 0.001) {
        OptMathCopyMatrix3By4(mat, unitmat);
        mat[3][3] = 1.0f;
        return;
    }
    if (camz == 0) {
        pyr[0] = atan2(dir[1], fqdist(dir[0], dir[2])) * 0.5;
        pyr[1] = atan2(dir[0], dir[2]);
        pyr[2] = 0;
        CreateYPRMatrix(mat, pyr);
        return;
    }
    mat[2][0] = dir[0];
    mat[2][1] = dir[1];
    mat[2][2] = dir[2];
    SlowNormalVector(mat[2]);
    mat[1][0] = mat[2][1] * camz[2] - camz[1] * mat[2][2];
    mat[1][1] = camz[0] * mat[2][2] - camz[2] * mat[2][0];
    mat[1][2] = camz[1] * mat[2][0] - mat[2][1] * camz[0];
    SlowNormalVector(mat[1]);
    mat[0][3] = 0;
    mat[1][3] = 0;
    mat[2][3] = 0;
    mat[3][3] = 1.0f;
    mat[0][0] = mat[1][1] * mat[2][2] - mat[2][1] * mat[1][2];
    mat[0][1] = mat[1][2] * mat[2][0] - mat[1][0] * mat[2][2];
    mat[0][2] = mat[2][1] * mat[1][0] - mat[1][1] * mat[2][0];
}
