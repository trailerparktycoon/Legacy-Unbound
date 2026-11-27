/* code\mb\optmath.c: vector and 3x4 matrix helpers on the x87. */
#include <string.h>

double sqrt(double x);
#pragma intrinsic(sqrt)

void sceVu0CopyVectorXYZ(float *vOut, float *vIn);

void OptMathOuterProductXYZ(float *vOut, float *vIn1, float *vIn2)
{
    float v[4];

    v[0] = vIn2[2] * vIn1[1] - vIn1[2] * vIn2[1];
    v[1] = vIn1[2] * vIn2[0] - vIn2[2] * vIn1[0];
    v[2] = vIn1[0] * vIn2[1] - vIn2[0] * vIn1[1];
    sceVu0CopyVectorXYZ(vOut, v);
}

void OptMathNormalizeXYZ(float *vOut, float *vIn)
{
    float len = vIn[0] * vIn[0] + vIn[1] * vIn[1] + vIn[2] * vIn[2];

    if (len >= 1e-14f) {
        len = 1.0f / (float)sqrt(len);
        vOut[0] = len * vIn[0];
        vOut[1] = len * vIn[1];
        vOut[2] = len * vIn[2];
    } else {
        vOut[2] = 0.0f;
        vOut[1] = 0.0f;
        vOut[0] = 0.0f;
    }
}

void OptMathCopyMatrix3By4(float (*mOut)[4], float (*mIn)[4])
{
    memcpy(mOut, mIn, sizeof(float) * 12);
}

void OptMathCopyMatrix3By3(float (*mOut)[4], float (*mIn)[4])
{
    memcpy(mOut, mIn, sizeof(float) * 15);
}

void OptMathTransposeMatrix4By3Out(float (*mOut)[4], float (*mIn)[4])
{
    int i, j;
    float t;

    for (i = 0; i < 3; i++) {
        mOut[i][i] = mIn[i][i];
        mOut[i][3] = mIn[3][i];
        for (j = i + 1; j < 3; j++) {
            t = mIn[i][j];
            mOut[i][j] = mIn[j][i];
            mOut[j][i] = t;
        }
    }
}

void OptMathTransposeMatrix3By3(float (*mOut)[4], float (*mIn)[4])
{
    int i, j;
    float t;

    for (i = 0; i < 3; i++) {
        mOut[i][i] = mIn[i][i];
        for (j = i + 1; j < 3; j++) {
            t = mIn[i][j];
            mOut[i][j] = mIn[j][i];
            mOut[j][i] = t;
        }
    }
}

void OptMathApplyTransMatrix3By4XYZ(float *vOut, float (*m)[4], float *vIn)
{
    float v[4];

    sceVu0CopyVectorXYZ(v, vIn);
    vOut[0] = m[0][0] * v[0] + m[0][1] * v[1] + m[0][2] * v[2] + m[0][3];
    vOut[1] = m[1][0] * v[0] + m[1][1] * v[1] + m[1][2] * v[2] + m[1][3];
    vOut[2] = m[2][0] * v[0] + m[2][1] * v[1] + m[2][2] * v[2] + m[2][3];
}

void OptMathApplyMatrix3By4(float *vOut, float (*m)[4], float *vIn)
{
    float v[4];

    sceVu0CopyVectorXYZ(v, vIn);
    vOut[0] = m[0][0] * v[0] + m[1][0] * v[1] + m[2][0] * v[2];
    vOut[1] = m[0][1] * v[0] + m[1][1] * v[1] + m[2][1] * v[2];
    vOut[2] = m[0][2] * v[0] + m[1][2] * v[1] + m[2][2] * v[2];
    vOut[3] = m[0][3] * v[0] + m[1][3] * v[1] + m[2][3] * v[2];
}

void OptMathTransformTransMatrix3By4Thru3By4(float (*mOut)[4], float (*mTransf)[4], float (*mIn)[4])
{
    float m[4][4];
    int i, j;

    OptMathCopyMatrix3By4(m, mIn);
    for (i = 0; i < 3; i++) {
        for (j = 0; j < 3; j++)
            mOut[i][j] = mTransf[i][0] * m[0][j] + mTransf[i][1] * m[1][j] + mTransf[i][2] * m[2][j];
        mOut[i][3] = mTransf[i][0] * m[0][3] + mTransf[i][1] * m[1][3] + mTransf[i][2] * m[2][3] + mTransf[i][3];
    }
}

void OptMathInversTransMatrix3By4(float (*mOut)[4], float (*mIn)[4])
{
    float m[4][4];

    OptMathCopyMatrix3By4(m, mIn);
    OptMathTransposeMatrix3By3(mOut, m);
    mOut[0][3] = -(m[0][3] * m[0][0] + m[1][3] * m[1][0] + m[2][3] * m[2][0]);
    mOut[1][3] = -(m[0][3] * m[0][1] + m[1][3] * m[1][1] + m[2][3] * m[2][1]);
    mOut[2][3] = -(m[0][3] * m[0][2] + m[1][3] * m[1][2] + m[2][3] * m[2][2]);
}

void OptMathCameraTransMatrix3By4(float (*m)[4], float *p, float *zd, float *yd)
{
    float m00[4];
    float m02[4];
    float m0[4][4];
    float m01[4];
    float xd[4];

    memset(m0, 0, sizeof(float) * 12);
    OptMathOuterProductXYZ(xd, yd, zd);
    OptMathNormalizeXYZ(m00, xd);
    m0[0][0] = m00[0];
    m0[1][0] = m00[1];
    m0[2][0] = m00[2];
    OptMathNormalizeXYZ(m02, zd);
    m0[0][2] = m02[0];
    m0[1][2] = m02[1];
    m0[2][2] = m02[2];
    OptMathOuterProductXYZ(m01, m02, m00);
    m0[0][1] = m01[0];
    m0[1][1] = m01[1];
    m0[2][1] = m01[2];
    m0[0][3] += p[0];
    m0[1][3] += p[1];
    m0[2][3] += p[2];
    OptMathInversTransMatrix3By4(m, m0);
}

