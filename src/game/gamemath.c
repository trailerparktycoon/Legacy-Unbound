/* The game's maths, the same bits on every platform (include/gdl_gamemath.h,
 * docs/determinism.md "One maths library").
 *
 * sin, cos and acos are the Xbox's own x87 results (src/functional/
 * x87math), worked out in portable integer C. tan, atan, atan2 and log are
 * written here in plain double arithmetic: only +, -, *, / and exact
 * operations (frexp, ldexp, fabs, copysign), each rounded the IEEE way on
 * every compiler the port uses (no x87, and no FMA: game code is built
 * with -ffp-contract=off). So the same inputs give the same bits on the
 * PC, the Switch, Linux and the Mac. They are within a few ulps of the
 * true value (within 1e-15 relative: atan2 near its pi/6 step is the
 * worst); matching the x87's fpatan and fyl2x bit for bit is not the
 * point, matching each other is. */
#define GDL_GAMEMATH_IMPL
#include "../../include/gdl_gamemath.h"

#include <math.h>

#include <stdint.h>
#include <string.h>

#include "../functional/x87math/x87math.h"

#define PI 3.14159265358979311600
#define PI_2 1.57079632679489655800
#define PI_4 0.78539816339744827900
#define PI_6 0.52359877559829881566
#define SQRT3 1.73205080756887719318
#define TAN_PI_12 0.26794919243112269580
#define LN2 0.69314718055994528623
#define SQRT_HALF 0.70710678118654757274

static int sign_bit(double x)
{
    uint64_t u;
    memcpy(&u, &x, sizeof u);
    return (int)(u >> 63);
}

static int is_nan(double x)
{
    return x != x;
}

static int is_inf(double x)
{
    return x == x && x - x != x - x;
}

static double with_sign(double mag, int negative)
{
    uint64_t u;
    memcpy(&u, &mag, sizeof u);
    u = (u & ~((uint64_t)1 << 63)) | ((uint64_t)(negative != 0) << 63);
    memcpy(&mag, &u, sizeof mag);
    return mag;
}

double gdl_sin(double x)
{
    return xcrt_sin_d(x);
}

double gdl_cos(double x)
{
    return xcrt_cos_d(x);
}

double gdl_acos(double x)
{
    return xcrt_acos_d(x);
}

double gdl_tan(double x)
{
    return xcrt_sin_d(x) / xcrt_cos_d(x);
}

/* atan(t) for |t| <= tan(pi/12) (0.268): its series, t^2 <= 0.072, so 16
 * terms leave under 1e-18. */
static double atan_series(double t)
{
    static const double k[16] = {
        1.0 / 31.0, -1.0 / 29.0, 1.0 / 27.0, -1.0 / 25.0, 1.0 / 23.0, -1.0 / 21.0, 1.0 / 19.0, -1.0 / 17.0,
        1.0 / 15.0, -1.0 / 13.0, 1.0 / 11.0, -1.0 / 9.0,  1.0 / 7.0,  -1.0 / 5.0,  1.0 / 3.0,  -1.0,
    };
    double t2 = t * t, s = 0.0;
    int i;

    /* -(t^2) (... ) : Horner from the highest term down. */
    for (i = 0; i < 16; i++)
        s = s * t2 + k[i];
    /* s = 1/31 t^30 - ... + 1/3 t^2 - 1 with alternating signs flipped;
     * atan(t) = t - t^3/3 + ... = -t * s(t^2) with the signs above. */
    return -t * s;
}

/* atan for 0 <= a <= 1. */
static double atan_unit(double a)
{
    if (a <= TAN_PI_12)
        return atan_series(a);
    /* atan(a) = pi/6 + atan((a sqrt3 - 1) / (sqrt3 + a)), the second
     * argument in (0, tan(pi/12)] for a in (tan(pi/12), 1]. */
    return PI_6 + atan_series((a * SQRT3 - 1.0) / (SQRT3 + a));
}

double gdl_atan(double x)
{
    double a, r;

    if (is_nan(x))
        return x;
    if (x == 0.0)
        return x; /* +0 or -0 */
    a = x < 0.0 ? -x : x;
    if (is_inf(a))
        r = PI_2;
    else if (a > 1.0)
        r = PI_2 - atan_unit(1.0 / a);
    else
        r = atan_unit(a);
    return x < 0.0 ? -r : r;
}

double gdl_atan2(double y, double x)
{
    int ny = sign_bit(y), nx = sign_bit(x);
    double a;

    if (is_nan(x) || is_nan(y))
        return x + y;
    if (y == 0.0) /* +-0 for x >= +0, +-pi for x <= -0 */
        return nx ? with_sign(PI, ny) : y;
    if (x == 0.0)
        return with_sign(PI_2, ny);
    if (is_inf(x)) {
        if (is_inf(y))
            return with_sign(nx ? 3.0 * PI_4 : PI_4, ny);
        return with_sign(nx ? PI : 0.0, ny);
    }
    if (is_inf(y))
        return with_sign(PI_2, ny);
    a = gdl_atan((y < 0.0 ? -y : y) / (x < 0.0 ? -x : x));
    return with_sign(nx ? PI - a : a, ny);
}

double gdl_log(double x)
{
    static const double k[14] = {
        1.0 / 27.0, 1.0 / 25.0, 1.0 / 23.0, 1.0 / 21.0, 1.0 / 19.0, 1.0 / 17.0, 1.0 / 15.0,
        1.0 / 13.0, 1.0 / 11.0, 1.0 / 9.0,  1.0 / 7.0,  1.0 / 5.0,  1.0 / 3.0,  1.0,
    };
    double m, s, s2, sum = 0.0;
    int e, i;

    if (is_nan(x))
        return x;
    if (x < 0.0)
        return (x - x) / (x - x); /* NaN */
    if (x == 0.0)
        return -1.0 / (x * x); /* -inf */
    if (is_inf(x))
        return x;
    m = frexp(x, &e); /* x = m 2^e, m in [0.5, 1), exact */
    if (m < SQRT_HALF) {
        m *= 2.0; /* exact */
        e--;
    }
    /* log(m) = 2 atanh(s), s = (m - 1) / (m + 1), |s| <= 0.172: s^2 <=
     * 0.0295, so 14 terms leave under 1e-20. */
    s = (m - 1.0) / (m + 1.0);
    s2 = s * s;
    for (i = 0; i < 14; i++)
        sum = sum * s2 + k[i];
    return (double)e * LN2 + 2.0 * s * sum;
}
