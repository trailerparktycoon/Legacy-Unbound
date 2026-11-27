/* code\mb\ml_fmath.c (ml_fmath.2.c) */

#include "mb/ml_fmath.h"

void MulMat4(float (*a)[4], float (*b)[4], float (*c)[4])
{
    a[3][3] = 1.0f;
    b[3][3] = 1.0f;
    sceVu0MulMatrix(c, a, b);
}

void MulMat4Scale(float (*a)[4], float (*b)[4], float (*c)[4], float *sc)
{
    float a00, a01, a02, a10, a11, a12, a20, a21, a22;
    float b00, b01, b02, b10, b11, b12, b20, b21, b22;
    float bx, by, bz, s;

    a[3][3] = 1.0f;
    b[3][3] = 1.0f;
    sc[3] = 1.0f;
    a00 = a[0][0];
    a01 = a[0][1];
    a02 = a[0][2];
    a10 = a[1][0];
    a11 = a[1][1];
    a12 = a[1][2];
    a20 = a[2][0];
    a21 = a[2][1];
    a22 = a[2][2];
    s = sc[0];
    b00 = s * b[0][0];
    b01 = s * b[0][1];
    b02 = s * b[0][2];
    c[0][0] = b00 * a00 + b01 * a10 + b02 * a20;
    c[0][1] = b00 * a01 + b01 * a11 + b02 * a21;
    c[0][2] = b00 * a02 + b01 * a12 + b02 * a22;
    s = sc[1];
    b10 = s * b[1][0];
    b11 = s * b[1][1];
    b12 = s * b[1][2];
    c[1][0] = b10 * a00 + b11 * a10 + b12 * a20;
    c[1][1] = b10 * a01 + b11 * a11 + b12 * a21;
    c[1][2] = b10 * a02 + b11 * a12 + b12 * a22;
    s = sc[2];
    b20 = s * b[2][0];
    b21 = s * b[2][1];
    b22 = s * b[2][2];
    c[2][0] = b20 * a00 + b21 * a10 + b22 * a20;
    c[2][1] = b20 * a01 + b21 * a11 + b22 * a21;
    c[2][2] = b20 * a02 + b21 * a12 + b22 * a22;
    bx = b[3][0];
    by = b[3][1];
    bz = b[3][2];
    c[3][0] = bx * a00 + by * a10 + bz * a20 + a[3][0];
    c[3][1] = bx * a01 + by * a11 + bz * a21 + a[3][1];
    c[3][2] = bx * a02 + by * a12 + bz * a22 + a[3][2];
}

void ExtractScaleMat4(float (*m)[4], float *s)
{
    float x, y, z;

    z = m[2][0];
    y = m[1][0];
    x = m[0][0];
    s[0] = sqrt(x * x + y * y + z * z);
    z = m[2][1];
    y = m[1][1];
    x = m[0][1];
    s[1] = sqrt(x * x + y * y + z * z);
    z = m[2][2];
    y = m[1][2];
    x = m[0][2];
    s[2] = sqrt(x * x + y * y + z * z);
}

void MulMat3(float (*b)[4], float (*a)[4], float (*c)[4])
{
    float a00, a01, a02, a10, a11, a12, a20, a21, a22;
    float b00, b01, b02;

    a[3][3] = 1.0f;
    b[3][3] = 1.0f;
    a00 = a[0][0];
    a01 = a[0][1];
    a02 = a[0][2];
    a10 = a[1][0];
    a11 = a[1][1];
    a12 = a[1][2];
    a20 = a[2][0];
    a21 = a[2][1];
    a22 = a[2][2];
    b00 = b[0][0];
    b01 = b[0][1];
    b02 = b[0][2];
    c[0][0] = b00 * a00 + b01 * a10 + b02 * a20;
    c[0][1] = b00 * a01 + b01 * a11 + b02 * a21;
    c[0][2] = b00 * a02 + b01 * a12 + b02 * a22;
    b00 = b[1][0];
    b01 = b[1][1];
    b02 = b[1][2];
    c[1][0] = b00 * a00 + b01 * a10 + b02 * a20;
    c[1][1] = b00 * a01 + b01 * a11 + b02 * a21;
    c[1][2] = b00 * a02 + b01 * a12 + b02 * a22;
    b00 = b[2][0];
    b01 = b[2][1];
    b02 = b[2][2];
    c[2][0] = b00 * a00 + b01 * a10 + b02 * a20;
    c[2][1] = b00 * a01 + b01 * a11 + b02 * a21;
    c[2][2] = b00 * a02 + b01 * a12 + b02 * a22;
}

void BodyVector(float *uvec, float *bodvec, float (*uvs)[4])
{
    float x = uvec[0], y = uvec[1], z = uvec[2];

    bodvec[0] = x * uvs[0][0] + y * uvs[0][1] + z * uvs[0][2];
    bodvec[1] = x * uvs[1][0] + y * uvs[1][1] + z * uvs[1][2];
    bodvec[2] = x * uvs[2][0] + y * uvs[2][1] + z * uvs[2][2];
}

void WorldVector(float *bodvec, float *uvec, float (*uvs)[4])
{
    float x = bodvec[0], y = bodvec[1], z = bodvec[2];

    uvec[0] = x * uvs[0][0] + y * uvs[1][0] + z * uvs[2][0];
    uvec[1] = x * uvs[0][1] + y * uvs[1][1] + z * uvs[2][1];
    uvec[2] = x * uvs[0][2] + y * uvs[1][2] + z * uvs[2][2];
}

void YawVec3(float *src, float *dst, float yaw)
{
    float x = src[0], z = src[2];
    float c = cos(yaw), s = sin(yaw);

    dst[0] = x * c - z * s;
    dst[1] = src[1];
    dst[2] = z * c + x * s;
}

void PitchVec3(float *src, float *dst, float pitch)
{
    float x = src[0], y = src[1], z = src[2];
    float c = cos(pitch), s = sin(pitch);

    dst[0] = (s * y + c) * x;
    dst[1] = c * y - (z * z + x * x) * s;
    dst[2] = (s * y + c) * z;
}

void MulVecMat4(float *vin, float *vout, float (*M)[4])
{
    float x = vin[0], y = vin[1], z = vin[2];

    vout[0] = x * M[0][0] + y * M[1][0] + z * M[2][0] + M[3][0];
    vout[1] = x * M[0][1] + y * M[1][1] + z * M[2][1] + M[3][1];
    vout[2] = x * M[0][2] + y * M[1][2] + z * M[2][2] + M[3][2];
}

void MulVec4Mat4(float *vin, float *vout, float (*M)[4])
{
    float x = vin[0], y = vin[1], z = vin[2];

    vout[0] = x * M[0][0] + y * M[1][0] + z * M[2][0] + M[3][0];
    vout[1] = x * M[0][1] + y * M[1][1] + z * M[2][1] + M[3][1];
    vout[2] = x * M[0][2] + y * M[1][2] + z * M[2][2] + M[3][2];
    vout[3] = x * M[0][3] + y * M[1][3] + z * M[2][3] + M[3][3];
}

void MulBodyVecMat4(float *vin, float *vout, float (*M)[4])
{
    float x = vin[0] - M[3][0], y = vin[1] - M[3][1], z = vin[2] - M[3][2];

    vout[0] = x * M[0][0] + y * M[0][1] + z * M[0][2];
    vout[1] = x * M[1][0] + y * M[1][1] + z * M[1][2];
    vout[2] = x * M[2][0] + y * M[2][1] + z * M[2][2];
}

float SlowNormalVector(float *v)
{
    float z = v[2], y = v[1], x = v[0];
    float len, inv;

    len = sqrt(x * x + y * y + z * z);
    if (len <= 0.0)
        inv = 1.0f;
    else
        inv = 1.0 / len;
    v[0] *= inv;
    v[1] *= inv;
    v[2] *= inv;
    return len;
}

float SlowNormalVector2D(float *v)
{
    float z = v[2], x = v[0];
    float len, inv;

    len = sqrt(x * x + z * z);
    if (len <= 0.0)
        inv = 1.0f;
    else
        inv = 1.0 / len;
    v[1] = 0;
    v[0] *= inv;
    v[2] *= inv;
    return len;
}

void ReflectVector(float *v1, float *norm, float *v2)
{
    float d = -(v1[0] * norm[0] + v1[1] * norm[1] + v1[2] * norm[2]) * 2.0;

    v2[0] = d * norm[0] + v1[0];
    v2[1] = d * norm[1] + v1[1];
    v2[2] = d * norm[2] + v1[2];
}

void ReflectVector2D(float *v1, float *norm, float *v2)
{
    float d = -(v1[0] * norm[0] + v1[2] * norm[2]) * 2.0;

    v2[0] = d * norm[0] + v1[0];
    v2[2] = d * norm[2] + v1[2];
}

float FixAngle(float a)
{
    while (a > PI)
        a -= TWOPI;
    while (a <= -PI)
        a += TWOPI;
    return a;
}

float SubAngle(float a, float b)
{
    float r = FixAngle(a - b);

    return r;
}

float AddAngle(float a, float b)
{
    float r = FixAngle(a + b);

    return r;
}
