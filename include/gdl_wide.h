/* Widescreen for the game's own view tests: what the Win32 boot path
 * (src/platform/boot/wide.c) and the 64-bit recompiled host
 * (src/recomp/rc_wide_x64.c) share. Addresses are the game's; see wide.c
 * for why these calls are wrapped.
 *
 * The arithmetic is done in double with + - * / and sqrt only, which give
 * the same bits on the x87 at the game's 53-bit precision and on SSE2, so
 * every host widens the view exactly alike (libm's atan2, sin and cos
 * don't). */
#ifndef GDL_WIDE_H
#define GDL_WIDE_H

#include <math.h>
#include <stdint.h>

enum {
    GDL_WIDE_PBG = 0x14EAAC,        /* [_pbg]: +4 the current camera */
    GDL_WIDE_WINPROJ = 0xB891C4,    /* _MBWindowProject's scale: x, y, then centre x, y */
    GDL_WIDE_PROJCALC = 0xA9DD0,    /* _pbProjCalc */
    GDL_WIDE_WINPROJECT = 0x9DE90,  /* _MBWindowProject */
    GDL_WIDE_CAM_SIN = 0x60,        /* side planes: sin and cos of the half angle */
    GDL_WIDE_CAM_COS = 0x64,
};

/* The calls into _pbProjCalc and _MBWindowProject that are wrapped. */
static const uint32_t gdl_wide_projcalc_calls[] = {
    0x94BEC, /* _MBWorldToScreen */
    0x94CAF, /* _MBScreenToWorld */
    0xAA5B0, /* _pbUpdateMatricies */
    0xAA832, /* _pbWinSetup */
};

static const uint32_t gdl_wide_winproject_calls[] = {
    0x2795E,                   /* _get_screen_pos */
    0x27C5F, 0x27CE3,          /* DiffRate */
    0x2929A,                   /* someone_will_be_off_screen */
    0x2AB34, 0x2ABCE, 0x2AD16, 0x2ADB0, /* _do_camera */
    0x2BC7F, 0x2BD6B,          /* _screen_limitation */
};

/* After _pbProjCalc: the side planes (sin, cos of the half angle a) become
 * those of atan(tan(a) / k), k the squeeze (game x over drawn x). */
static inline void gdl_wide_planes(float *s, float *c, float k)
{
    double y = (double)*s / k, x = *c, r = sqrt(y * y + x * x);
    if (r > 0.0) {
        *s = (float)(y / r);
        *c = (float)(x / r);
    }
}

/* After _MBWindowProject: x pulled towards the centre cx by the squeeze. */
static inline int16_t gdl_wide_x(int16_t x, float cx, float k)
{
    return (int16_t)floor((double)cx + ((double)x - cx) * k + 0.5);
}

/* 1 when the squeeze widens anything. */
static inline int gdl_wide_on(float k)
{
    return k > 0.0f && k < 1.0f;
}

#endif /* GDL_WIDE_H */
