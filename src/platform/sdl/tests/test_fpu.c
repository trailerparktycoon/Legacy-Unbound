/* The x87 control word (src/platform/sdl/fpu.c): set to the Xbox's word,
 * or GDL_X87_CW; restored at frame end after something else changes it;
 * and its precision really reaches double arithmetic.
 *
 *     platform_fpu [expected-hex]    (default 027F) */
#include "gdl_platform.h"

#include <stdio.h>
#include <stdlib.h>

static int failures;

#define CHECK(c)                                                                  \
    do {                                                                          \
        if (!(c)) {                                                               \
            fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #c); \
            failures++;                                                           \
        }                                                                         \
    } while (0)

#if defined(_M_IX86) || defined(__i386__)
static void set_cw(uint16_t cw)
{
#if defined(_MSC_VER)
    __asm fldcw cw
#else
    __asm__ volatile("fldcw %0" : : "m"(cw));
#endif
}

/* 1/3 in double, or rounded to a float's 24 bits under 24-bit precision. */
static double third(void)
{
    volatile double a = 1.0, b = 3.0;
    return a / b;
}
#endif

int main(int argc, char **argv)
{
    int expected = argc > 1 ? (int)strtol(argv[1], NULL, 16) : GDL_X87_CW_XBOX;
    int was = 0;

#if defined(_M_IX86) || defined(__i386__)
    CHECK(gdl_fpu_init() == expected);
    CHECK(gdl_fpu_control_word() == expected);
    CHECK(gdl_fpu_check(&was) == 0);

    /* What Direct3D on Windows does without FPU_PRESERVE: 24-bit precision. */
    set_cw(0x007F);
    CHECK(third() == (double)(float)(1.0 / 3.0));
    CHECK(gdl_fpu_check(&was) == 1);
    CHECK(was == 0x007F);
    CHECK(gdl_fpu_control_word() == expected);
    if (expected == GDL_X87_CW_XBOX)
        CHECK(third() == 1.0 / 3.0 && third() != (double)(float)(1.0 / 3.0));
    CHECK(gdl_fpu_check(&was) == 0);
    printf("platform_fpu: x87 control word 0x%04X\n", gdl_fpu_control_word());
#else
    (void)expected;
    CHECK(gdl_fpu_init() == -1);
    CHECK(gdl_fpu_check(&was) == 0);
    printf("platform_fpu: no x87 game code on this build\n");
#endif
    if (failures)
        fprintf(stderr, "platform_fpu: %d failure(s)\n", failures);
    return failures != 0;
}
