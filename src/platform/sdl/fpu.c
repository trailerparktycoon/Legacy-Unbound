/* The x87 control word game code runs under.
 *
 * The game is x87 code (no SSE outside the XDK), so its float results
 * depend on the control word's precision and rounding fields. The Xbox C
 * runtime's start-up (_fpmath) sets only the precision, to 53 bits
 * (_controlfp(_PC_53, _MCW_PC)), and its sin and cos take 0x027F as the
 * normal word: 53-bit precision, round to nearest, every exception masked.
 * That is also what a new Windows thread starts with, but a GL driver or
 * another library may change it on the thread that owns the context, so
 * the platform layer sets it at start-up and puts it back at each frame
 * end. GDL_X87_CW=<hex> overrides it, for trying values recorded in xemu.
 *
 * Only 32-bit x86 builds have game code on the x87; elsewhere these do
 * nothing. */
#include "gdl_platform.h"

#include <stdio.h>
#include <stdlib.h>

#if defined(_M_IX86) || defined(__i386__)
#define HAVE_X87 1

static uint16_t read_cw(void)
{
    uint16_t cw;
#if defined(_MSC_VER)
    __asm fnstcw cw
#else
    __asm__ volatile("fnstcw %0" : "=m"(cw));
#endif
    return cw;
}

static void write_cw(uint16_t cw)
{
#if defined(_MSC_VER)
    __asm fldcw cw
#else
    __asm__ volatile("fldcw %0" : : "m"(cw));
#endif
}
#else
#define HAVE_X87 0
#endif

static uint16_t wanted = GDL_X87_CW_XBOX;

int gdl_fpu_init(void)
{
    const char *v = getenv("GDL_X87_CW");

    wanted = GDL_X87_CW_XBOX;
    if (v && *v) {
        char *end;
        unsigned long cw = strtoul(v, &end, 16);
        if (*end || cw > 0xFFFF)
            fprintf(stderr, "gdl: GDL_X87_CW=%s is not a 16-bit hex word; using 0x%04X\n", v,
                    GDL_X87_CW_XBOX);
        else
            wanted = (uint16_t)cw;
    }
#if HAVE_X87
    write_cw(wanted);
    return read_cw();
#else
    return -1;
#endif
}

int gdl_fpu_control_word(void)
{
#if HAVE_X87
    return read_cw();
#else
    return -1;
#endif
}

int gdl_fpu_check(int *was)
{
#if HAVE_X87
    /* Compare the fields that mean something: the exception masks,
     * precision, rounding and infinity control (bit 6 and the top bits are
     * reserved). */
    uint16_t cw = read_cw();
    if ((cw & 0x1F3F) == (wanted & 0x1F3F))
        return 0;
    if (was)
        *was = cw;
    write_cw(wanted);
    return 1;
#else
    (void)was;
    return 0;
#endif
}
