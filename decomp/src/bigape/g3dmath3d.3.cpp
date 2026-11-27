// bigape\g3dmath3d.cpp, third unit: Math3D_B::CreateOrtho (0xAC290-0xAC3A7),
// non-matching (config/xbox/nonmatching.txt; docs/matching.md, Parked). The
// target divides 2.0f by w and h directly; ours folds 1/w and 1/h into
// reciprocals, so the x87 stack and spill order differ. The matching build
// keeps the original bytes; ports compile it for code\g3dmain.cpp's
// projection matrices.
#include "bigape/g3dmath3d.h"

mat44 Math3D_B::CreateOrtho(const float kLeft, const float kRight, const float kBottom, const float kTop,
                            const float kZNear, const float kZFar)
{
    mat44 ret;
    float w = kRight - kLeft;
    float h = kTop - kBottom;
    vec4 s(2.0f / w, 2.0f / h, -2.0f / (kZFar - kZNear));
    vec4 t(-((kLeft + kRight) / w), -((kBottom + kTop) / h), -((kZNear + kZFar) / (kZFar - kZNear)));

    ret.r[0][0] = s.s.x;
    ret.r[0][1] = 0.0f;
    ret.r[0][2] = 0.0f;
    ret.r[0][3] = 0.0f;
    ret.r[1][0] = 0.0f;
    ret.r[1][1] = s.s.y;
    ret.r[1][2] = 0.0f;
    ret.r[1][3] = 0.0f;
    ret.r[2][0] = 0.0f;
    ret.r[2][1] = 0.0f;
    ret.r[2][2] = s.s.z;
    ret.r[2][3] = 0.0f;
    ret.r[3][0] = t.s.x;
    ret.r[3][1] = t.s.y;
    ret.r[3][2] = t.s.z;
    ret.r[3][3] = 1.0f;
    return ret;
}
