/* code\mb\ml_fmath.c (ml_fmath.7.c) */

#include "mb/ml_fmath.h"

void CreatePYRMatrix(float (*mat)[4], const float *pyr)
{
    float t;
    float cosP = ffcos(pyr[0]);
    float sinP = -ffsin(pyr[0]);
    float cosY = ffcos(pyr[1]);
    float sinY = -ffsin(pyr[1]);
    float cosR = ffcos(pyr[2]);
    float sinR = -ffsin(pyr[2]);

    mat[0][0] = cosR * cosY;
    mat[0][3] = 0;
    mat[1][3] = 0;
    mat[2][3] = 0;
    mat[3][3] = 1.0f;
    mat[1][0] = -(cosY * sinR);
    mat[2][0] = -sinY;
    t = sinY * sinP;
    mat[0][1] = sinR * cosP - t * cosR;
    mat[1][1] = t * sinR + cosR * cosP;
    mat[2][1] = -(cosY * sinP);
    t = sinY * cosP;
    mat[0][2] = cosR * t + sinR * sinP;
    mat[1][2] = cosR * sinP - t * sinR;
    mat[2][2] = cosY * cosP;
}

void CreateRYPMatrix(float (*mat)[4], const float *pyr)
{
    float t;
    float cosP = ffcos(pyr[0]);
    float sinP = -ffsin(pyr[0]);
    float cosY = ffcos(pyr[1]);
    float sinY = -ffsin(pyr[1]);
    float cosR = ffcos(pyr[2]);
    float sinR = -ffsin(pyr[2]);

    mat[0][0] = cosR * cosY;
    mat[0][3] = 0;
    mat[1][3] = 0;
    mat[2][3] = 0;
    mat[3][3] = 1.0f;
    t = -(cosR * sinY);
    mat[1][0] = sinP * t - sinR * cosP;
    mat[2][0] = t * cosP + sinR * sinP;
    mat[0][1] = sinR * cosY;
    t = -(sinY * sinR);
    mat[1][1] = sinP * t + cosR * cosP;
    mat[2][1] = t * cosP - cosR * sinP;
    mat[0][2] = sinY;
    mat[1][2] = cosY * sinP;
    mat[2][2] = cosY * cosP;
}

void CreateYPRMatrix(float (*mat)[4], const float *pyr)
{
    float t;
    float cosP = ffcos(pyr[0]);
    float sinP = -ffsin(pyr[0]);
    float cosY = ffcos(pyr[1]);
    float sinY = -ffsin(pyr[1]);
    float cosR = ffcos(pyr[2]);
    float sinR = -ffsin(pyr[2]);

    t = sinY * sinP;
    mat[0][0] = cosR * cosY - t * sinR;
    mat[0][3] = 0;
    mat[1][3] = 0;
    mat[2][3] = 0;
    mat[3][3] = 1.0f;
    mat[1][0] = -(sinR * cosY) - t * cosR;
    mat[2][0] = -(sinY * cosP);
    mat[0][1] = cosP * sinR;
    mat[1][1] = cosR * cosP;
    mat[2][1] = -sinP;
    t = cosY * sinP;
    mat[0][2] = t * sinR + cosR * sinY;
    mat[1][2] = t * cosR - sinR * sinY;
    mat[2][2] = cosY * cosP;
}
