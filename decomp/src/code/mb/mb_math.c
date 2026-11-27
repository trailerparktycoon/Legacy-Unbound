/* code\mb\mb_math.c */

double sqrt(double);
#pragma intrinsic(sqrt)

/* Five runs of 200 reciprocal square roots, of i * 0.05, i, i * 20,
   i * 500 and i * 10000 for i = 1..200, and one for 1e10. */
extern float INVSQRTAB[];

void init_sqrtinvtab(void)
{
    int i;
    float *p = INVSQRTAB;

    for (i = 1; i <= 200; i++)
        *p++ = 1.0 / sqrt(i * 0.05);
    for (i = 1; i <= 200; i++)
        *p++ = 1.0 / sqrt(i);
    for (i = 1; i <= 200; i++)
        *p++ = 1.0 / sqrt(i * 20.0);
    for (i = 1; i <= 200; i++)
        *p++ = 1.0 / sqrt(i * 500.0);
    for (i = 1; i <= 200; i++)
        *p++ = 1.0 / sqrt(i * 10000.0);
    *p = 1e-5f;
}

float inv_sqrtf(float x)
{
    int i;
    float r;

    if (x >= 2000000.0)
        i = 1000;
    else if (x >= 100000.0)
        i = 800 - (int)(x * -0.0001);
    else if (x >= 4000.0)
        i = 600 - (int)(x * -0.002);
    else if (x >= 200.0)
        i = 400 - (int)(x * -0.05);
    else if (x >= 10.0)
        i = (int)x + 200;
    else
        i = (int)(x * 20.0);
    r = INVSQRTAB[i];
    return r;
}
