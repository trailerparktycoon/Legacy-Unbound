/* Known answers for x87math.c on any host (no game files). The x87 values
 * are what the original returns on the boot path (difftest.c checks the
 * same functions against it case by case). */
#include <math.h>
#include <stdio.h>

#include "../x87math.h"

static int failed;
#define CHECK(c) do { if (!(c)) { printf("test_x87math: FAIL %s (line %d)\n", #c, __LINE__); failed++; } } while (0)

static int is(XcrtX87 x, uint16_t se, uint64_t mant)
{
    if (x.se == se && x.mant == mant)
        return 1;
    printf("test_x87math: got %04X:%016llX, want %04X:%016llX\n", x.se, (unsigned long long)x.mant,
           se, (unsigned long long)mant);
    return 0;
}

int main(void)
{
    XcrtX87 one = xcrt_x87_from_double(1.0);
    CHECK(one.se == 0x3FFF && one.mant == 0x8000000000000000ull);
    CHECK(xcrt_x87_to_double(one) == 1.0);
    CHECK(xcrt_sin_d(0.0) == 0.0 && xcrt_cos_d(0.0) == 1.0);
    /* fsin(pi as a double) through the 66-bit pi: not libm's 1.2246467991473532e-16. */
    CHECK(xcrt_sin_d(3.141592653589793) == 1.2246063538223773e-16);
    /* acos(-1) is fldpi: pi in 64 bits. */
    CHECK(is(xcrt_acos_x87(-1.0), 0x4000, 0xC90FDAA22168C235ull));
    CHECK(is(xcrt_acos_x87(1.0), 0x0000, 0));
    CHECK(is(xcrt_acos_x87(1.5), 0xFFFF, 0xC000000000000000ull));      /* indefinite */
    CHECK(xcrt_fmod_d(5.5, 2.0) == 1.5 && xcrt_fmod_d(-5.5, 2.0) == -1.5);
    CHECK(xcrt_fmod_d(1e300, 3.0) == fmod(1e300, 3.0));
    /* Against the host's libm, which may round differently: within 1 ulp
     * (Apple's acos(0.3) is 1 ulp from glibc's and the x87's). */
    CHECK(fabs(xcrt_sin_d(0.5) - sin(0.5)) < 1e-16 &&
          fabs(xcrt_acos_d(0.3) - acos(0.3)) <= nextafter(acos(0.3), 2.0) - acos(0.3));
    printf("test_x87math: %s\n", failed ? "FAIL" : "PASS");
    return failed != 0;
}
