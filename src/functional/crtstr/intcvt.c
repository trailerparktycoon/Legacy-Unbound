/* The compiler helpers __ftol2 and __aulldiv of the Xbox C runtime.
 *
 * MSVC 7 calls __ftol2 for every float or double to integer cast (the
 * value in ST(0), the result in edx:eax) and __aulldiv for unsigned 64-bit
 * division. Their register interfaces are bound on the boot path by
 * bind_win32.c; here they are ordinary C functions.
 */
#include "xcrt.h"

/* The original rounds with fistp (whatever the rounding mode), then steps
 * the result toward zero by the sign of the remainder. That is truncation;
 * fistp's "integer indefinite" 0x8000000000000000 for NaN and anything
 * outside int64 comes through unchanged. A plain C cast is undefined for
 * those, and arm64 saturates instead. */
int64_t xcrt_ftol2(double x)
{
    /* NaN fails both compares. -2^63 itself truncates to INT64_MIN too. */
    if (!(x < 9223372036854775808.0 && x > -9223372036854775808.0))
        return INT64_MIN;
    return (int64_t)x;                  /* in range: C truncates toward zero */
}

uint64_t xcrt_aulldiv(uint64_t a, uint64_t b)
{
    return a / b;
}
