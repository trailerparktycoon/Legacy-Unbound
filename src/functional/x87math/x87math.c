/* x87 sin, cos, acos and fmod in portable C (x87math.h).
 *
 * Arithmetic beyond double is double-double (an unevaluated sum hi + lo,
 * about 106 bits) built from plain double operations, so it needs
 * IEEE double rounding and no fused multiply-add: /fp:strict on Win32,
 * -ffp-contract=off elsewhere (gdl_target_defaults sets both).
 */
#include <math.h>
#include <string.h>

#include "x87math.h"

#define BIAS 16383
#define SIGN 0x8000u

/* ---- x87 values ---- */

static const XcrtX87 indefinite = {0xC000000000000000ull, 0xFFFF};

static uint64_t bits_of(double d)
{
    uint64_t u;
    memcpy(&u, &d, sizeof u);
    return u;
}

static double double_of(uint64_t u)
{
    double d;
    memcpy(&d, &u, sizeof d);
    return d;
}

XcrtX87 xcrt_x87_from_double(double d)
{
    uint64_t u = bits_of(d), frac = u & 0xFFFFFFFFFFFFFull;
    uint16_t sign = (uint16_t)((u >> 63) ? SIGN : 0);
    int exp = (int)((u >> 52) & 0x7FF);
    XcrtX87 x;
    if (exp == 0x7FF) {
        x.mant = 0x8000000000000000ull | (frac << 11);
        x.se = (uint16_t)(sign | 0x7FFF);
    } else if (exp == 0) {
        int e = 1 - 1023;
        x.mant = frac << 11;
        if (x.mant == 0) {
            x.se = sign;
            return x;
        }
        while (!(x.mant >> 63)) {
            x.mant <<= 1;
            e--;
        }
        x.se = (uint16_t)(sign | (e + BIAS));
    } else {
        x.mant = 0x8000000000000000ull | (frac << 11);
        x.se = (uint16_t)(sign | (exp - 1023 + BIAS));
    }
    return x;
}

double xcrt_x87_to_double(XcrtX87 x)
{
    uint64_t sign = (uint64_t)(x.se & SIGN) << 48, keep, rem, half;
    int e = (x.se & 0x7FFF) - BIAS, s;
    if ((x.se & 0x7FFF) == 0x7FFF) {
        uint64_t frac = (x.mant >> 11) & 0xFFFFFFFFFFFFFull;
        if ((x.mant << 1) && !frac)
            frac = 0x8000000000000ull;          /* a NaN stays a NaN */
        return double_of(sign | 0x7FF0000000000000ull | frac);
    }
    if (x.mant == 0)
        return double_of(sign);
    /* The value is mant * 2^(e - 63); a double unit is 2^-1074 at the
     * bottom of the range, 2^(e - 52) above it. */
    s = e >= -1022 ? 11 : -1011 - e;
    if (s >= 64) {
        keep = (s == 64 && x.mant > 0x8000000000000000ull) ? 1 : 0;
        return double_of(sign | keep);
    }
    keep = x.mant >> s;
    rem = x.mant & ((1ull << s) - 1);
    half = 1ull << (s - 1);
    if (rem > half || (rem == half && (keep & 1)))
        keep++;
    if (e < -1022)
        return double_of(sign | keep);          /* may carry into the smallest normal */
    if (keep >> 53) {
        keep >>= 1;
        e++;
    }
    if (e > 1023)
        return double_of(sign | 0x7FF0000000000000ull);
    return double_of(sign | ((uint64_t)(e + 1023) << 52) | (keep & 0xFFFFFFFFFFFFFull));
}

/* ---- double-double ---- */

typedef struct { double hi, lo; } dd;

static dd two_sum(double a, double b)
{
    dd r;
    double bb;
    r.hi = a + b;
    bb = r.hi - a;
    r.lo = (a - (r.hi - bb)) + (b - bb);
    return r;
}

static dd quick_two_sum(double a, double b)
{
    dd r;
    r.hi = a + b;
    r.lo = b - (r.hi - a);
    return r;
}

static void split(double a, double *hi, double *lo)
{
    double t = 134217729.0 * a;                 /* 2^27 + 1 */
    *hi = t - (t - a);
    *lo = a - *hi;
}

static dd two_prod(double a, double b)
{
    dd r;
    double ah, al, bh, bl;
    r.hi = a * b;
    split(a, &ah, &al);
    split(b, &bh, &bl);
    r.lo = ((ah * bh - r.hi) + ah * bl + al * bh) + al * bl;
    return r;
}

static dd dd_add(dd a, dd b)
{
    dd s = two_sum(a.hi, b.hi), t = two_sum(a.lo, b.lo);
    s.lo += t.hi;
    s = quick_two_sum(s.hi, s.lo);
    s.lo += t.lo;
    return quick_two_sum(s.hi, s.lo);
}

static dd dd_neg(dd a)
{
    a.hi = -a.hi;
    a.lo = -a.lo;
    return a;
}

static dd dd_mul(dd a, dd b)
{
    dd p = two_prod(a.hi, b.hi);
    p.lo += a.hi * b.lo + a.lo * b.hi;
    return quick_two_sum(p.hi, p.lo);
}

static dd dd_mul_d(dd a, double b)
{
    dd p = two_prod(a.hi, b);
    p.lo += a.lo * b;
    return quick_two_sum(p.hi, p.lo);
}

static dd dd_div_d(dd a, double b)
{
    double q1 = a.hi / b, q2;
    dd p = two_prod(q1, b);
    q2 = (((a.hi - p.hi) - p.lo) + a.lo) / b;
    return quick_two_sum(q1, q2);
}

static dd dd_of(double a)
{
    dd r;
    r.hi = a;
    r.lo = 0.0;
    return r;
}

/* An exact dd from an unsigned 128-bit integer below 2^106, times 2^scale. */
static dd dd_of_u128(uint64_t h, uint64_t l, int scale)
{
    dd r = dd_of(ldexp((double)(h >> 32), 96 + scale));
    r = dd_add(r, dd_of(ldexp((double)(h & 0xFFFFFFFFu), 64 + scale)));
    r = dd_add(r, dd_of(ldexp((double)(l >> 32), 32 + scale)));
    return dd_add(r, dd_of(ldexp((double)(l & 0xFFFFFFFFu), scale)));
}

/* Round a dd to an x87 value: 64 bits, nearest even. */
static XcrtX87 dd_to_x87(dd v)
{
    XcrtX87 x;
    uint16_t sign = 0;
    uint64_t h, m;
    double l, lf, frac;
    int e, ex;
    int64_t li;
    v = quick_two_sum(v.hi, v.lo);
    if (v.hi == 0.0) {
        x.mant = 0;
        x.se = (uint16_t)(bits_of(v.hi) >> 63 ? SIGN : 0);
        return x;
    }
    if (v.hi < 0) {
        v = dd_neg(v);
        sign = SIGN;
    }
    frexp(v.hi, &ex);
    e = ex - 1;                                 /* hi in [2^e, 2^(e+1)) */
    /* hi's 53 bits, shifted up: from its bits, since a double at or above
     * 2^63 doesn't convert to uint64 reliably (MSVC x86 /arch:IA32 gave
     * the integer indefinite for values near 2^64). hi is normal here. */
    h = ((bits_of(v.hi) & 0xFFFFFFFFFFFFFull) | 0x10000000000000ull) << 11;
    l = ldexp(v.lo, 63 - e);                    /* |l| <= 2^10, exact */
    lf = floor(l);
    frac = l - lf;
    li = (int64_t)lf;
    m = h + (uint64_t)li;
    if (frac > 0.5 || (frac == 0.5 && (m & 1)))
        m++;
    if (!(m >> 63)) {
        /* hi was a power of two and lo negative: one bit lower. */
        e--;
        l = ldexp(v.lo, 63 - e);
        lf = floor(l);
        frac = l - lf;
        m = (uint64_t)0 - (uint64_t)(-(int64_t)lf);   /* 2^64 + lf */
        if (frac > 0.5 || (frac == 0.5 && (m & 1)))
            m++;
    }
    x.mant = m;
    x.se = (uint16_t)(sign | (e + BIAS));
    return x;
}

/* ---- argument reduction ---- */

/* Remainder of (mant << sh) by the 68-bit q = qh:ql, rounded to the nearest
 * multiple (ties to an even quotient): the magnitude in rh:rl, the sign in
 * *neg, the quotient's low bits in *quot. */
static void reduce(uint64_t mant, int sh, uint64_t qh, uint64_t ql,
                   uint64_t *rh_out, uint64_t *rl_out, int *neg, uint64_t *quot)
{
    uint64_t rh = 0, rl = 0, k = 0, th, tl;
    int i;
    for (i = sh + 63; i >= 0; i--) {
        uint64_t bit = i >= sh ? (mant >> (i - sh)) & 1 : 0;
        rh = (rh << 1) | (rl >> 63);
        rl = (rl << 1) | bit;
        k <<= 1;
        if (rh > qh || (rh == qh && rl >= ql)) {
            uint64_t borrow = rl < ql;
            rl -= ql;
            rh -= qh + borrow;
            k |= 1;
        }
    }
    /* Round: compare 2 * rem with q. */
    th = (rh << 1) | (rl >> 63);
    tl = rl << 1;
    *neg = 0;
    if (th > qh || (th == qh && (tl > ql || (tl == ql && (k & 1))))) {
        uint64_t borrow = ql < rl;
        uint64_t nl = ql - rl, nh = qh - rh - borrow;
        rh = nh;
        rl = nl;
        *neg = 1;
        k++;
    }
    *rh_out = rh;
    *rl_out = rl;
    *quot = k;
}

/* The x87's pi/2 for fsin and fcos: pi rounded to 66 bits, over two. As an
 * integer times 2^-67: 0xC90FDAA22168C234C. */
#define P66_HI 0xCull
#define P66_LO 0x90FDAA22168C234Cull

/* The true pi/2 as a dd, for fpatan's refinement. */
static const dd PIO2 = {1.5707963267948966, 6.123233995736766e-17};

static dd sin_series(dd r)
{
    dd s = r, term = r, r2 = dd_mul(r, r);
    int n;
    for (n = 1; n < 30; n++) {
        term = dd_div_d(dd_mul(term, r2), (double)((2 * n) * (2 * n + 1)));
        s = dd_add(s, (n & 1) ? dd_neg(term) : term);
        if (fabs(term.hi) < 1e-40)
            break;
    }
    return s;
}

static dd cos_series(dd r)
{
    dd c = dd_of(1.0), term = dd_of(1.0), r2 = dd_mul(r, r);
    int n;
    for (n = 1; n < 30; n++) {
        term = dd_div_d(dd_mul(term, r2), (double)((2 * n - 1) * (2 * n)));
        c = dd_add(c, (n & 1) ? dd_neg(term) : term);
        if (fabs(term.hi) < 1e-40)
            break;
    }
    return c;
}

/* sin (want_cos 0) or cos of r + quadrant * pi/2. */
static dd sincos_quadrant(dd r, uint64_t quadrant, int want_cos)
{
    unsigned q = (unsigned)((quadrant + (want_cos ? 1 : 0)) & 3);
    dd v = (q & 1) ? cos_series(r) : sin_series(r);
    return (q & 2) ? dd_neg(v) : v;
}

/* fsin / fcos of a finite x87 value below 2^63: reduce by the 66-bit pi/2
 * exactly, then evaluate. */
static XcrtX87 fsincos(XcrtX87 x, int want_cos)
{
    int e = (x.se & 0x7FFF) - BIAS, neg = 0;
    int negx = (x.se & SIGN) != 0;
    uint64_t rh, rl, k = 0;
    dd r, v;
    if (x.mant == 0 || e < -40) {
        /* Below 2^-40, x^2 is under the last bit: sin x is x and cos x is 1
         * in 64 bits. (A dd can't hold the denormal doubles down here.) */
        if (want_cos) {
            XcrtX87 one = {0x8000000000000000ull, BIAS};
            return one;
        }
        return x;
    }
    if (e + 4 < 0) {
        /* |x| < 2^-4: below pi/4, nothing to take off. */
        r = dd_of_u128(0, x.mant, e - 63);
    } else {
        reduce(x.mant, e + 4, P66_HI, P66_LO, &rh, &rl, &neg, &k);
        r = dd_of_u128(rh, rl, -67);
        if (neg)
            r = dd_neg(r);
    }
    /* Reduced |x|; sin is odd and cos even. */
    v = sincos_quadrant(r, k, want_cos);
    if (negx && !want_cos)
        v = dd_neg(v);
    return dd_to_x87(v);
}

/* The original's fprem1 for |x| >= 2^63: the remainder by its constant
 * 0xC90FDAA22168C235 (pi * 2^62 in 64 bits), an integer, then the
 * instruction again. */
static XcrtX87 big_fsincos(XcrtX87 x, int want_cos)
{
    int e = (x.se & 0x7FFF) - BIAS, neg, shift = 0;
    uint64_t rh, rl, k;
    XcrtX87 r;
    reduce(x.mant, e - 63, 0, 0xC90FDAA22168C235ull, &rh, &rl, &neg, &k);
    if (rl == 0) {
        r.mant = 0;
        r.se = (uint16_t)(x.se & SIGN);
        return fsincos(r, want_cos);
    }
    while (!(rl >> 63)) {
        rl <<= 1;
        shift++;
    }
    r.mant = rl;
    r.se = (uint16_t)(((x.se & SIGN) ^ (neg ? SIGN : 0)) | (63 - shift + BIAS));
    return fsincos(r, want_cos);
}

/* A NaN argument comes back as itself, made quiet. */
static int nan_x87(XcrtX87 x)
{
    return (x.se & 0x7FFF) == 0x7FFF && (x.mant << 1) != 0;
}

static XcrtX87 quiet(XcrtX87 x)
{
    x.mant |= 0xC000000000000000ull;
    return x;
}

static XcrtX87 sin_or_cos(XcrtX87 x, int want_cos)
{
    int e = (x.se & 0x7FFF) - BIAS;
    if (nan_x87(x))
        return quiet(x);
    if ((x.se & 0x7FFF) == 0x7FFF)
        return indefinite;                      /* infinity: domain error */
    if (x.mant && e >= 63)
        return big_fsincos(x, want_cos);
    return fsincos(x, want_cos);
}

XcrtX87 xcrt_sin_x87(XcrtX87 x) { return sin_or_cos(x, 0); }
XcrtX87 xcrt_cos_x87(XcrtX87 x) { return sin_or_cos(x, 1); }

/* fpatan(y, x) for y >= 0: atan2 to about 100 bits by one Newton step on
 * y cos z - x sin z = 0 from libm's double, then rounded to 64 bits. */
static dd sincos_true(double z, int want_cos)
{
    /* 0 <= z <= pi: take off a multiple of the true pi/2. */
    uint64_t k = (uint64_t)floor(z / PIO2.hi + 0.5);
    dd r = dd_add(dd_of(z), dd_neg(dd_mul_d(PIO2, (double)k)));
    return sincos_quadrant(r, k, want_cos);
}

static dd fpatan(double y, double x)
{
    double z0 = atan2(y, x), den;
    dd s = sincos_true(z0, 0), c = sincos_true(z0, 1), num;
    num = dd_add(dd_mul_d(c, y), dd_neg(dd_mul_d(s, x)));
    den = y * s.hi + x * c.hi;
    return dd_add(dd_of(z0), dd_of((num.hi + num.lo) / den));
}

XcrtX87 xcrt_acos_x87(double x)
{
    uint64_t u = bits_of(x);
    uint32_t hi = (uint32_t)(u >> 32);
    double a, b, t;
    if (nan_x87(xcrt_x87_from_double(x)))
        return quiet(xcrt_x87_from_double(x));
    if ((hi & 0x7FF00000u) >= 0x3FF00000u) {
        /* |x| >= 1: exactly 1 gives 0 or pi (fldz, fldpi); more is a
         * domain error, as are infinities and NaNs. */
        if ((hi & 0x7FFFFFFFu) == 0x3FF00000u && (uint32_t)u == 0) {
            XcrtX87 zero = {0, 0}, pi = {0xC90FDAA22168C235ull, BIAS + 1};
            return (hi & 0x80000000u) ? pi : zero;
        }
        return indefinite;
    }
    /* fld1, fadd, fld1, fsub, fmulp, fsqrt: each rounded to 53 bits by the
     * precision control, as these doubles are. */
    a = 1.0 + x;
    b = 1.0 - x;
    t = sqrt(b * a);
    return dd_to_x87(fpatan(t, x));
}

/* fprem's exact remainder, sign of x; the original's error cases give the
 * x87 indefinite. */
XcrtX87 xcrt_fmod_x87(double x, double y)
{
    uint64_t ux = bits_of(x), uy = bits_of(y), mx, my;
    int ex = (int)((ux >> 52) & 0x7FF), ey = (int)((uy >> 52) & 0x7FF);
    uint64_t sx = ux >> 63;
    if (nan_x87(xcrt_x87_from_double(x)))
        return quiet(xcrt_x87_from_double(x));
    if (nan_x87(xcrt_x87_from_double(y)))
        return quiet(xcrt_x87_from_double(y));
    if (ex == 0x7FF || (uy << 1) == 0)
        return indefinite;                      /* x infinite or y zero */
    if ((ux << 1) == 0)
        return xcrt_x87_from_double(0.0);       /* +0 for either zero */
    if (ey == 0x7FF || (ux << 1) < (uy << 1))
        return xcrt_x87_from_double(x);         /* y infinite or |x| < |y| */
    mx = ux & 0xFFFFFFFFFFFFFull;
    my = uy & 0xFFFFFFFFFFFFFull;
    if (ex) mx |= 1ull << 52; else ex = 1;
    if (ey) my |= 1ull << 52; else ey = 1;
    while (!(mx >> 52)) { mx <<= 1; ex--; }
    while (!(my >> 52)) { my <<= 1; ey--; }
    for (; ex > ey; ex--) {
        if (mx >= my)
            mx -= my;
        mx <<= 1;
    }
    if (mx >= my)
        mx -= my;
    if (mx == 0)
        return xcrt_x87_from_double(sx ? -0.0 : 0.0);
    /* mx * 2^(ey - 1075): exact in a double. */
    return xcrt_x87_from_double(ldexp(sx ? -(double)mx : (double)mx, ey - 1075));
}

double xcrt_sin_d(double x) { return xcrt_x87_to_double(xcrt_sin_x87(xcrt_x87_from_double(x))); }
double xcrt_cos_d(double x) { return xcrt_x87_to_double(xcrt_cos_x87(xcrt_x87_from_double(x))); }
double xcrt_acos_d(double x) { return xcrt_x87_to_double(xcrt_acos_x87(x)); }
double xcrt_fmod_d(double x, double y) { return xcrt_x87_to_double(xcrt_fmod_x87(x, y)); }
