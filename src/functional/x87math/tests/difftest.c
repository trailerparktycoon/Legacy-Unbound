/* Differential test: the original x87 math routines in gdlboot.exe against
 * x87math.c (boot path, 32-bit Windows; run by GDL_FCTEST=1 with
 * src/functional/crtstr's test).
 *
 * Each case compares the original's 80-bit ST(0) result with the C's,
 * and the same results rounded to double and to float, as a caller's
 * fstp would round them. The thunks in bind_win32.c are called too, and
 * the x87 stack depth is checked after every group. report() has the
 * pass rule.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "../x87math.h"

typedef void *(*Lookup)(const char *name);

void gdl_sin(void);
void gdl_cos(void);
void gdl_acos(void);
void gdl_fmod(void);
void gdl__CIsin(void);
void gdl__CIcos(void);
void gdl__CIacos(void);
void gdl__CIfmod(void);

/* fn(double) cdecl, result in ST(0) stored to *out. */
static __declspec(naked) void __cdecl call_d(void (*fn)(void), const double *x, XcrtX87 *out)
{
    __asm {
        mov eax, [esp + 8]
        push dword ptr [eax + 4]
        push dword ptr [eax]
        call dword ptr [esp + 12]
        add esp, 8
        mov eax, [esp + 12]
        fstp tbyte ptr [eax]
        ret
    }
}

/* fn(double, double) cdecl. */
static __declspec(naked) void __cdecl call_dd(void (*fn)(void), const double *xy, XcrtX87 *out)
{
    __asm {
        mov eax, [esp + 8]
        push dword ptr [eax + 12]
        push dword ptr [eax + 8]
        push dword ptr [eax + 4]
        push dword ptr [eax]
        call dword ptr [esp + 20]
        add esp, 16
        mov eax, [esp + 12]
        fstp tbyte ptr [eax]
        ret
    }
}

/* fn with its argument in ST(0) (an 80-bit value). */
static __declspec(naked) void __cdecl call_st(void (*fn)(void), const XcrtX87 *x, XcrtX87 *out)
{
    __asm {
        mov eax, [esp + 8]
        fld tbyte ptr [eax]
        call dword ptr [esp + 4]
        mov eax, [esp + 12]
        fstp tbyte ptr [eax]
        ret
    }
}

/* __CIfmod: x in ST(1), y in ST(0). */
static __declspec(naked) void __cdecl call_st2(void (*fn)(void), const double *xy, XcrtX87 *out)
{
    __asm {
        mov eax, [esp + 8]
        fld qword ptr [eax]
        fld qword ptr [eax + 8]
        call dword ptr [esp + 4]
        mov eax, [esp + 12]
        fstp tbyte ptr [eax]
        ret
    }
}

static unsigned fpu_top(void)
{
    unsigned short sw;
    __asm fnstsw sw
    return (sw >> 11) & 7;
}

static uint32_t rng = 0x9E3779B9u;
static uint32_t rnd(void)
{
    rng ^= rng << 13;
    rng ^= rng >> 17;
    rng ^= rng << 5;
    return rng;
}
static double unit(void) { return (double)rnd() / 4294967296.0; }

static int same_x87(XcrtX87 a, XcrtX87 b)
{
    return a.mant == b.mant && a.se == b.se;
}

static float to_float(XcrtX87 x)
{
    /* As fstp dword would: one rounding from 64 bits to 24. */
    XcrtX87 y = x;
    int e = (x.se & 0x7FFF) - 16383;
    if ((x.se & 0x7FFF) != 0x7FFF && x.mant && e >= -126 && e <= 127) {
        uint64_t keep = x.mant >> 40, rem = x.mant & ((1ull << 40) - 1), half = 1ull << 39;
        if (rem > half || (rem == half && (keep & 1)))
            keep++;
        if (keep >> 24) {
            keep >>= 1;
            e++;
        }
        y.mant = keep << 40;
        y.se = (uint16_t)((x.se & 0x8000) | (e + 16383));
    }
    return (float)xcrt_x87_to_double(y);
}

typedef struct {
    const char *name;
    uint32_t cases, ext, dbl, flt, thunk, payload;
    long worst;         /* largest 80-bit difference in ulps */
} Stats;

static double cur_x, cur_y;            /* the case's arguments, for the log */

static int is_nan(XcrtX87 x)
{
    return (x.se & 0x7FFF) == 0x7FFF && (x.mant << 1) != 0;
}

/* Distance in 64-bit ulps for neighbours: same sign and exponent, or the
 * two values either side of a power of two. Anything else counts as far. */
static long ulps(XcrtX87 a, XcrtX87 b)
{
    if (a.se == b.se) {
        uint64_t d = a.mant > b.mant ? a.mant - b.mant : b.mant - a.mant;
        return d > (1ull << 30) ? 1L << 30 : (long)d;
    }
    if ((a.se & 0x8000) == (b.se & 0x8000)) {
        XcrtX87 lo = (a.se & 0x7FFF) < (b.se & 0x7FFF) ? a : b, hi = lo.se == a.se ? b : a;
        if ((hi.se & 0x7FFF) == (lo.se & 0x7FFF) + 1 && hi.mant == 0x8000000000000000ull
            && lo.mant == 0xFFFFFFFFFFFFFFFFull)
            return 1;
    }
    return 1L << 30;
}

static void tally(Stats *s, XcrtX87 orig, XcrtX87 fc, XcrtX87 th)
{
    double od = xcrt_x87_to_double(orig), fd = xcrt_x87_to_double(fc);
    float of = to_float(orig), ff = to_float(fc);
    int dbl = memcmp(&od, &fd, sizeof od) != 0;
    s->cases++;
    if (is_nan(orig) && is_nan(fc)) {
        /* Both NaN: the payload is all that can differ. */
        if (!same_x87(orig, fc))
            s->payload++;
        dbl = 0;
        of = ff;
    } else if (!same_x87(orig, fc)) {
        long d = ulps(orig, fc);
        s->ext++;
        if (d > s->worst)
            s->worst = d;
        if (s->ext <= 2 || (dbl && s->dbl < 4))
            fprintf(stderr, "fctest:   %s case %u (%.17g, %.17g): original %04X:%016llX, C %04X:%016llX\n",
                    s->name, s->cases, cur_x, cur_y, orig.se, (unsigned long long)orig.mant, fc.se,
                    (unsigned long long)fc.mant);
    }
    if (dbl)
        s->dbl++;
    if (memcmp(&of, &ff, sizeof of) != 0)
        s->flt++;
    if (!same_x87(fc, th))
        s->thunk++;
}

static int report(const Stats *s, unsigned top0)
{
    /* fsin, fcos and fpatan aren't correctly rounded, and their rounding
     * isn't documented, so the C can't match their last bit everywhere.
     * Passing allows that 1-ulp difference in the 80-bit result and NaN
     * payloads, and nothing that survives a store to float. */
    int ok = s->worst <= 1 && s->flt == 0 && s->thunk == 0 && fpu_top() == top0;
    fprintf(stderr, "fctest: %-10s %s (%u cases; 80-bit differ %u, worst %ld ulp; double %u; float %u; "
            "NaN payload %u; thunk %u)\n", s->name, !ok ? "FAIL" : s->ext ? "pass" : "exact", s->cases,
            s->ext, s->worst, s->dbl, s->flt, s->payload, s->thunk);
    return ok;
}

/* Angles as the game makes them, then everything else. */
static double angle(void)
{
    static const double special[] = {
        0.0, -0.0, 1e-300, 1e-20, 0.5, 1.0, 2.0, 3.0, 3.141592653589793, -3.141592653589793,
        1.5707963267948966, 6.283185307179586, 100.0, 1e6, 1e15, 9.2e18, 1e19, -1e19, 1e300,
    };
    union { uint64_t u; double d; } v;
    switch (rnd() % 8) {
    case 0: return (double)(float)((unit() * 2 - 1) * 6.283185307179586);
    case 1: return (unit() * 2 - 1) * 6.283185307179586;
    case 2: return (double)(float)((unit() * 2 - 1) * 200.0);
    case 3: return (double)((int)(rnd() % 64) - 32) * 1.5707963267948966 + (unit() - 0.5) * 1e-12;
    case 4: return (unit() * 2 - 1) * 1e6;
    case 5: return ldexp(unit() * 2 - 1, (int)(rnd() % 200) - 100);
    case 6:
        v.u = ((uint64_t)rnd() << 32) | rnd();
        return v.d;
    default: return special[rnd() % (sizeof special / sizeof special[0])];
    }
}

static double cosine(void)
{
    static const double special[] = {1.0, -1.0, 0.0, -0.0, 0.5, -0.5, 1.0000000000000002,
                                     0.9999999999999999, -0.9999999999999999, 2.0, 1e-300};
    union { uint64_t u; double d; } v;
    switch (rnd() % 6) {
    case 0: return (double)(float)(unit() * 2 - 1);
    case 1: return unit() * 2 - 1;
    case 2: return 1.0 - ldexp(unit(), -(int)(rnd() % 50));
    case 3: return -1.0 + ldexp(unit(), -(int)(rnd() % 50));
    case 4:
        v.u = ((uint64_t)rnd() << 32) | rnd();
        return v.d;
    default: return special[rnd() % (sizeof special / sizeof special[0])];
    }
}

#define N 100000

int gdl_x87math_difftest(Lookup lookup)
{
    static const char *const names[] = {"_sin", "_cos", "_acos", "_fmod",
                                        "__CIsin", "__CIcos", "__CIacos", "__CIfmod"};
    void (*fn[8])(void);
    int k, passed = 0;
    unsigned top = fpu_top();
    Stats st[8];

    for (k = 0; k < 8; k++) {
        const uint8_t *p = (const uint8_t *)lookup(names[k]);
        if (!p || (p[0] == 0xFF && p[1] == 0x25)) {
            fprintf(stderr, "fctest: %s missing or cut; run the GDL_FUNCTIONAL_C=OFF build\n", names[k]);
            return 8;
        }
        fn[k] = (void (*)(void))p;
        memset(&st[k], 0, sizeof st[k]);
        st[k].name = names[k];
    }

    for (k = 0; k < N; k++) {
        double x = angle(), c = cosine(), xy[2];
        XcrtX87 o, f, t, xe = xcrt_x87_from_double(x);
        cur_x = x;
        cur_y = 0;
        call_d(fn[0], &x, &o); f = xcrt_sin_x87(xe); call_d(gdl_sin, &x, &t); tally(&st[0], o, f, t);
        call_d(fn[1], &x, &o); f = xcrt_cos_x87(xe); call_d(gdl_cos, &x, &t); tally(&st[1], o, f, t);
        cur_x = c;
        call_d(fn[2], &c, &o); f = xcrt_acos_x87(c); call_d(gdl_acos, &c, &t); tally(&st[2], o, f, t);
        call_st(fn[4], &xe, &o); f = xcrt_sin_x87(xe); call_st(gdl__CIsin, &xe, &t); tally(&st[4], o, f, t);
        call_st(fn[5], &xe, &o); f = xcrt_cos_x87(xe); call_st(gdl__CIcos, &xe, &t); tally(&st[5], o, f, t);
        {
            XcrtX87 ce = xcrt_x87_from_double(c);
            call_st(fn[6], &ce, &o); f = xcrt_acos_x87(c); call_st(gdl__CIacos, &ce, &t); tally(&st[6], o, f, t);
        }
        xy[0] = angle();
        xy[1] = (rnd() & 1) ? angle() : (double)(float)(unit() * 10);
        cur_x = xy[0];
        cur_y = xy[1];
        call_dd(fn[3], xy, &o); f = xcrt_fmod_x87(xy[0], xy[1]); call_dd(gdl_fmod, xy, &t); tally(&st[3], o, f, t);
        call_st2(fn[7], xy, &o); f = xcrt_fmod_x87(xy[0], xy[1]); call_st2(gdl__CIfmod, xy, &t); tally(&st[7], o, f, t);
    }
    for (k = 0; k < 8; k++)
        passed += report(&st[k], top);
    fprintf(stderr, "fctest: x87 math %s, %d of 8 functions differ\n", passed == 8 ? "PASS" : "FAIL", 8 - passed);
    return 8 - passed;
}
