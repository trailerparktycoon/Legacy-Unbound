/* The float control word (src/platform/sdl/fpu.c): the x87's set to the
 * Xbox's word, or GDL_X87_CW; restored at frame end after something else
 * changes it; and its precision really reaches double arithmetic. On the
 * 64-bit builds the same for SSE's and NEON's, with denormals.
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
#elif defined(_M_X64) || defined(__x86_64__)
#include <xmmintrin.h>
#define HAVE_SIMD 1
/* Denormals flushed and read as zero, as -ffast-math's start-up code sets it. */
static void flush_denormals(void) { _mm_setcsr(_mm_getcsr() | 0x8040); }
#elif defined(__aarch64__)
#define HAVE_SIMD 1
static void flush_denormals(void) { __asm__ volatile("msr fpcr, %0" : : "r"((uint64_t)1 << 24)); }
#endif

#ifdef HAVE_SIMD
/* Half the smallest normal double: 0 where denormals are flushed. */
static double half_smallest(void)
{
    volatile double a = 2.2250738585072014e-308, b = 0.5;
    return a * b;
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
#ifdef HAVE_SIMD
    CHECK(half_smallest() > 0);
    flush_denormals();
    CHECK(half_smallest() == 0);
    CHECK(gdl_fpu_check(&was) == 1);
    CHECK(half_smallest() > 0);
    CHECK(gdl_fpu_check(&was) == 0);
#endif
    printf("platform_fpu: float control word 0x%04X\n", (unsigned)gdl_fpu_control_word());
#endif
    if (failures)
        fprintf(stderr, "platform_fpu: %d failure(s)\n", failures);
    return failures != 0;
}
