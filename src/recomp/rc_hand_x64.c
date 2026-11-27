/* Kept functions the lifter can't take (gen_recomp.py's report.txt, "not
 * lifted"), written as C for hosts without the x86 (docs/recomp.md).
 * rc_x64.c finds them by name in rc_kept. Each runs as the original was
 * called: arguments on the game's stack after the return address the
 * caller's call left (RC_ARG counts from the first argument here, since
 * rc_native passes no return address), result in eax. */
#include "rc_x64.h"

#include <math.h>
#include <string.h>

/* memmove(dst, src, n), cdecl; the C runtime's memcpy is the same code. */
static void h_memmove(void)
{
    uint32_t d = RC_ARG(0), s = RC_ARG(1), n = RC_ARG(2);
    if (n)
        memmove(RC_P(d), RC_P(s), n);
    R.eax = d;
}

/* strchr(s, c), cdecl. */
static void h_strchr(void)
{
    uint32_t s = RC_ARG(0);
    uint8_t c = (uint8_t)RC_ARG(1);
    for (;; s++) {
        uint8_t v = (uint8_t)RD8(s);
        if (v == c) {
            R.eax = s;
            return;
        }
        if (!v) {
            R.eax = 0;
            return;
        }
    }
}

/* __decomp(x, int *exp), cdecl: the C runtime's frexp core, mantissa in
 * st0 (0 and exponent 0 for zero). */
static void h_decomp(void)
{
    int e = 0;
    double m = frexp(RDF64(R.esp), &e);
    uint32_t out = RC_ARG(2);
    if (out)
        WR32(out, (uint32_t)e);
    R.st0 = m;
    R.fdepth = 1;
}

const RcWrap rc_hand[] = {
    {"__decomp", h_decomp},
    {"_memmove", h_memmove},
    {"_memcpy", h_memmove},
    {"_strchr", h_strchr},
    {0, 0}};
