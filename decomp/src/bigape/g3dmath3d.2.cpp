// bigape\g3dmath3d.cpp, second unit: Math3D_B::CreateFrustum (0xAC190-0xAC28E).
#include "bigape/g3dmath3d.h"

mat44 Math3D_B::CreateFrustum(const float kLeft, const float kRight, const float kBottom, const float kTop,
                              const float kZNear, const float kZFar)
{
    mat44 ret;
    float d = kZFar - kZNear;
    float w = kRight - kLeft;
    float h = kTop - kBottom;
    float n2 = 2.0f * kZNear;

    ret.r[0][0] = n2 / w;
    ret.r[1][0] = 0.0f;
    ret.r[2][0] = (kLeft + kRight) / w;
    ret.r[3][0] = 0.0f;
    ret.r[0][1] = 0.0f;
    ret.r[1][1] = n2 / h;
    ret.r[2][1] = (kBottom + kTop) / h;
    ret.r[3][1] = 0.0f;
    ret.r[0][2] = 0.0f;
    ret.r[1][2] = 0.0f;
    ret.r[2][2] = -((kZNear + kZFar) / d);
    ret.r[3][2] = -((kZNear * kZFar + kZNear * kZFar) / d);
    ret.r[0][3] = 0.0f;
    ret.r[1][3] = 0.0f;
    ret.r[2][3] = -1.0f;
    ret.r[3][3] = 0.0f;
    return ret;
}
