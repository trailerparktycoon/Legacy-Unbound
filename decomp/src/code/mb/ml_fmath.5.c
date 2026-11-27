/* code\mb\ml_fmath.c (ml_fmath.5.c): Round. */

#include "mb/ml_fmath.h"

int Round(float x)
{
    if (x >= 0.0)
        return x + 0.5;
    return x - 0.5;
}
