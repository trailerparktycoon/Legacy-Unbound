/* code\mb\ml_fmath.c (ml_fmath.3.c) */

#include "mb/ml_fmath.h"

void ExtractPYR(float (*mat)[4], float *pyr)
{
    float P, R, cosY;
    double Y;

    if (fabs(1.0 - fabs(mat[0][2])) < 0.0001) {
        P = atan2(mat[2][1], mat[1][1]);
        if (mat[0][2] > 0.0f)
            Y = -HALFPI;
        else
            Y = HALFPI;
        R = 0.0f;
    } else {
        cosY = -mat[1][2];
        P = atan2(cosY, mat[2][2]);
        if (cos(P) == 0.0) {
            if (P > 0.0) {
                Y = atan2(-mat[0][2], cosY);
                R = atan2(-mat[2][0], -mat[2][1]);
            } else {
                Y = atan2(-mat[0][2], mat[1][2]);
                R = atan2(mat[2][0], mat[2][1]);
            }
        } else {
            cosY = mat[2][2] / cos(P);
            Y = atan2(-mat[0][2], cosY);
            cosY = 1.0f / cosY;
            R = atan2(-(cosY * mat[0][1]), cosY * mat[0][0]);
        }
    }
    pyr[0] = P;
    pyr[1] = Y;
    pyr[2] = R;
}

void ExtractYPR(float (*mat)[4], float *pyr)
{
    float R, P, c, Y;

    if (fabs(1.0 - fabs(mat[2][1])) < 0.0001) {
        Y = atan2(-mat[0][2], mat[0][0]);
        P = mat[2][1] > 0.0f ? HALFPI : -HALFPI;
        R = 0;
    } else {
        P = -mat[0][1];
        R = atan2(P, mat[1][1]);
        if (cos(R) == 0.0) {
            if (R > 0.0) {
                P = atan2(mat[2][1], P);
                Y = atan2(mat[1][2], -mat[1][0]);
            } else {
                P = atan2(mat[2][1], mat[0][1]);
                Y = atan2(-mat[1][2], mat[1][0]);
            }
        } else {
            c = mat[1][1] / cos(R);
            P = atan2(mat[2][1], c);
            c = 1.0f / c;
            Y = atan2(c * mat[2][0], c * mat[2][2]);
        }
    }
    pyr[0] = P;
    pyr[1] = Y;
    pyr[2] = R;
}

void Randomize(unsigned int seed)
{
    srand(seed);
}

float Random(float max)
{
    latest_seed = rand();
    return (float)(latest_seed & 0x7FFF) * max / 32767.0;
}

int RandInt(int max)
{
    latest_seed = rand();
    return latest_seed % max;
}

float fqdist(float x, float y)
{
    float big, small;

    if (x < 0.0)
        x = -x;
    if (y < 0.0)
        y = -y;
    if (x < 0.0001)
        return y;
    if (y < 0.0001)
        return x;
    if (x >= y) {
        big = x;
        small = y;
    } else {
        big = y;
        small = x;
    }
    if (small <= big * 0.5) {
        if (small <= big * 0.25) {
            if (small <= big * 0.125)
                return big + small * 0.064;
            return big + small * 0.124;
        }
        if (small <= big * 0.375)
            return big + small * 0.181;
        return big + small * 0.236;
    }
    if (small <= big * 0.75) {
        if (small <= big * 0.625)
            return big + small * 0.287;
        return big + small * 0.333;
    }
    if (small <= big * 0.875)
        return big + small * 0.376;
    return big + small * 0.414;
}

float smallsqrt(float x)
{
    if (x <= 0.0001)
        return 0.0f;
    if (x <= 0.5) {
        if (x <= 0.25) {
            if (x <= 0.125)
                return x * 2.8284;
            return x * 1.1716 + 0.2071;
        }
        return x * 0.8284 + 0.2929;
    }
    return (x - 0.5) * 0.5858 + 0.7071;
}

float NormalVector(float *v)
{
    float len, inv;

    len = fqdist(v[0], v[2]);
    len = fqdist(len, v[1]);
    if (len <= 0.0)
        inv = 1.0f;
    else
        inv = 1.0 / len;
    v[0] *= inv;
    v[1] *= inv;
    v[2] *= inv;
    return len;
}

float NormalVector2D(float *v)
{
    float len, inv;

    len = fqdist(v[0], v[2]);
    if (len <= 0.0)
        inv = 1.0f;
    else
        inv = 1.0 / len;
    v[1] = 0;
    v[0] *= inv;
    v[2] *= inv;
    return len;
}

/* Parked (docs/matching.md); CreateDirMatrix is in ml_fmath.10.c. */
#if 0
void GetYawPitch(float *dvec, float *yawp, float *pitp)
{
    *yawp = atan2(dvec[0], dvec[2]);
    *pitp = atan2(dvec[1], fqdist(dvec[0], dvec[2]));
}
#endif
