/* code\mb\ml_ffsincos.c */
#include "mb/ml_lane.h"
#include "shared/rdata.h"

extern char lbl_0012E2AC[];

/* Taylor series for sin on [0, pi/2]. */
static float SIN_POLY(float x)
{
    float x2 = x * x;

    return ((((_real_3638ef1d * x2 - _real_39500d01) * x2 + _real_3c088889) * x2
             - _real_3e2aaaab) * x2 + _real_3f800000) * x;
}

float ffsin(float x)
{
    if (!(x <= _real_00000000) && !(x >= _real_00000000)) {
        Errorf(lbl_0012E2AC, x); /* "sin bad input: %f" */
        return _real_00000000;
    }
    while (x < _real_0000000000000000)
        x += _real_401921fb54524550;
    while (x >= _real_401921fb54524550)
        x -= _real_401921fb54524550;
    if (x < _real_3ff921fb54524550)
        return SIN_POLY(x);
    if (x < _real_400921fb54524550)
        return SIN_POLY(_real_400921fb54524550 - x);
    if (x < _real_4012d97c7f3db3fc) {
        x -= _real_400921fb54524550;
        return -SIN_POLY(x);
    }
    x = _real_401921fb54524550 - x;
    return -SIN_POLY(x);
}

float ffcos(float x)
{
    return ffsin(x + _real_3ff921fb54524550);
}
