/* Host-neutral half of the recompiled code's runtime: lookup, dispatch,
 * x87 conversions (docs/recomp.md). */
#include "rc.h"

#include <stdio.h>
#include <stdlib.h>

RcCpu rc_cpu;

const uint8_t rc_parity[256] = {
#define P2(n) n, n ^ 1, n ^ 1, n
#define P4(n) P2(n), P2(n ^ 1), P2(n ^ 1), P2(n)
#define P6(n) P4(n), P4(n ^ 1), P4(n ^ 1), P4(n)
    P6(1), P6(0), P6(0), P6(1)
#undef P2
#undef P4
#undef P6
};

/* Indirect calls look their target up on every call (a few per draw in
 * the game's geometry code), so a direct table by address: index + 1, or
 * 0 for none, over the span of the functions' starts. */
static uint16_t *find_at;
static uint32_t find_lo, find_n;

const RcFunc *rc_find(uint32_t va)
{
    uint32_t lo = 0, hi = rc_func_count;
    if (!find_at && rc_func_count && rc_func_count < 0xFFFF) {
        uint32_t i;
        find_lo = rc_funcs[0].va;
        find_n = rc_funcs[rc_func_count - 1].va - find_lo + 1;
        find_at = calloc(find_n, sizeof *find_at);
        if (find_at)
            for (i = 0; i < rc_func_count; i++)
                find_at[rc_funcs[i].va - find_lo] = (uint16_t)(i + 1);
    }
    if (find_at) {
        uint32_t k = va - find_lo;
        if (k >= find_n || !find_at[k])
            return NULL;
        k = find_at[k] - 1u;
        return rc_active[k] ? &rc_funcs[k] : NULL;
    }
    while (lo < hi) {
        uint32_t mid = (lo + hi) / 2;
        if (rc_funcs[mid].va < va)
            lo = mid + 1;
        else
            hi = mid;
    }
    if (lo < rc_func_count && rc_funcs[lo].va == va && rc_active[lo])
        return &rc_funcs[lo];
    return NULL;
}

/* Indirect targets that aren't C: on the Switch each would be a hole.
 * The first few of each are logged with the site that reached them. */
static void miss(const char *what, uint32_t target, uint32_t site)
{
    static uint32_t seen[64];
    static unsigned n;
    unsigned i;
    for (i = 0; i < n; i++)
        if (seen[i] == target)
            return;
    if (n < 64) {
        seen[n++] = target;
        fprintf(stderr, "recomp: %s to %08X (not C) from %08X\n", what, target, site);
    }
}

void rc_icall(uint32_t target, uint32_t ret)
{
    const RcFunc *f = rc_find(target);
    if (f) {
        R.esp -= 4;
        WR32(R.esp, ret);
        f->fn();
    } else {
        miss("indirect call", target, ret);
        rc_native(target);
    }
}

void rc_tail(uint32_t target)
{
    const RcFunc *f = rc_find(target);
    if (f) {
        f->fn();
    } else {
        /* The host's call pushes its own return address where ours was.
         * C the native code calls sets ret_eip too, so set it after. */
        uint32_t ret = RD32(R.esp);
        if (target < rc_image_hi)
            miss("jump", target, ret);
        R.esp += 4;
        rc_native(target);
        R.ret_eip = ret;
    }
}

void rc_bad_switch(uint32_t va, uint32_t index)
{
    fprintf(stderr, "recomp: switch at %08X has no case %u\n", va, index);
    abort();
}

void rc_trap(uint32_t va)
{
    fprintf(stderr, "recomp: int3 at %08X\n", va);
    abort();
}

double rc_round(double x, uint32_t fcw)
{
    switch ((fcw >> 10) & 3) {
    case 0: {
        /* to nearest, ties to even */
        double r = floor(x), d = x - r;
        if (d > 0.5 || (d == 0.5 && fmod(r, 2.0) != 0.0))
            r += 1.0;
        return r;
    }
    case 1: return floor(x);
    case 2: return ceil(x);
    default: return x < 0 ? ceil(x) : floor(x);
    }
}

/* Out of range or NaN gives the x87's integer indefinite. */
uint32_t rc_fist32(double x, uint32_t fcw)
{
    double r = rc_round(x, fcw);
    if (!(r >= -2147483648.0 && r < 2147483648.0))
        return 0x80000000u;
    return (uint32_t)(int32_t)r;
}

uint32_t rc_fist16(double x, uint32_t fcw)
{
    double r = rc_round(x, fcw);
    if (!(r >= -32768.0 && r < 32768.0))
        return 0x8000u;
    return (uint32_t)(uint16_t)(int16_t)r;
}

uint64_t rc_fist64(double x, uint32_t fcw)
{
    double r = rc_round(x, fcw);
    if (!(r >= -9223372036854775808.0 && r < 9223372036854775808.0))
        return 0x8000000000000000ull;
    return (uint64_t)(int64_t)r;
}

/* __ftol2: truncate to int64, edx:eax. */
uint64_t rc_ftol(double x)
{
    if (!(x >= -9223372036854775808.0 && x < 9223372036854775808.0))
        return 0x8000000000000000ull;
    return (uint64_t)(int64_t)x;
}

double rc_ld80(uint32_t a)
{
    uint64_t m = RD64(a);
    uint32_t se = RD16(a + 8);
    int e = (int)(se & 0x7FFF);
    double v;
    if (e == 0 && m == 0)
        v = 0.0;
    else if (e == 0x7FFF)
        v = (m << 1) ? NAN : INFINITY;
    else
        v = ldexp((double)m, e - 16383 - 63);
    return (se & 0x8000) ? -v : v;
}

void rc_st80(uint32_t a, double x)
{
    uint64_t m = 0;
    uint32_t se = signbit(x) ? 0x8000u : 0u;
    double ax = fabs(x);
    if (isnan(x)) {
        se |= 0x7FFF;
        m = 0xC000000000000000ull;
    } else if (isinf(x)) {
        se |= 0x7FFF;
        m = 0x8000000000000000ull;
    } else if (ax != 0.0) {
        int e;
        double f = frexp(ax, &e);   /* ax = f * 2^e, f in [0.5, 1) */
        m = (uint64_t)ldexp(f, 64);
        se |= (uint32_t)(e - 1 + 16383);
    }
    WR64(a, m);
    WR16(a + 8, se);
}
