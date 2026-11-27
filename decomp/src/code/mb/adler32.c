/* code\mb\adler32.c: the Adler-32 checksum zlib's inflate uses. */
#include "mb/zlib.h"

#define ADLER_MOD 65521   /* largest prime below 2^16 */
#define ADLER_RUN 5552    /* most bytes before the 32-bit sums can overflow */

#define STEP(i) { lo += buf[i]; hi += lo; }
#define STEP4(i) STEP(i) STEP(i + 1) STEP(i + 2) STEP(i + 3)
#define STEP16() STEP4(0) STEP4(4) STEP4(8) STEP4(12)

uLong adler32(uLong adler, const Byte *buf, uInt len)
{
    unsigned long lo = adler & 0xffff;
    unsigned long hi = (adler >> 16) & 0xffff;
    int run;

    if (buf == 0)
        return 1;

    while (len > 0) {
        run = len < ADLER_RUN ? len : ADLER_RUN;
        len -= run;
        while (run >= 16) {
            STEP16();
            buf += 16;
            run -= 16;
        }
        if (run != 0) {
            do {
                lo += *buf++;
                hi += lo;
            } while (--run);
        }
        lo %= ADLER_MOD;
        hi %= ADLER_MOD;
    }
    return (hi << 16) | lo;
}
