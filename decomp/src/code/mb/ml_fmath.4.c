/* code\mb\ml_fmath.c (ml_fmath.4.c): GetYawPitch. */

#include "mb/ml_fmath.h"

void GetYawPitch(float *dvec, float *yawp, float *pitp)
{
    *yawp = atan2(dvec[0], dvec[2]);
    *pitp = atan2(dvec[1], fqdist(dvec[0], dvec[2]));
}
