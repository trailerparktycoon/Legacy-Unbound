/* Widescreen for the game's view tests on the 64-bit host: the C's calls
 * that src/platform/boot/wide.c repoints in the x86 go to the same
 * wrappers here, written to the game's memory (include/gdl_wide.h has the
 * sites and the arithmetic, shared with wide.c). */
#include "rc_x64.h"

#include "gdl_wide.h"

/* src/platform/xdk/gfx: game x over drawn x, 1 at 4:3. */
float gdl_glb_x_squeeze(void);

/* Both originals are cdecl: the arguments stay on the game's stack for
 * the caller to pop, so after the call they are still at R.esp. */
static void projcalc_wide(void)
{
    float k = gdl_glb_x_squeeze();
    uint32_t pbg, cam;

    rc_native(GDL_WIDE_PROJCALC);
    if (!gdl_wide_on(k))
        return;
    pbg = RD32(GDL_WIDE_PBG);
    if (!pbg || !(cam = RD32(pbg + 4)))
        return;
    gdl_wide_planes(RC_G2H(float *, cam + GDL_WIDE_CAM_SIN), RC_G2H(float *, cam + GDL_WIDE_CAM_COS), k);
}

static void winproject_wide(void)
{
    float k = gdl_glb_x_squeeze();
    uint32_t out;
    int16_t *x;

    rc_native(GDL_WIDE_WINPROJECT);
    out = RC_ARG(3);
    if (!gdl_wide_on(k) || !out)
        return;
    x = RC_G2H(int16_t *, out);
    *x = gdl_wide_x(*x, *RC_G2H(const float *, RD32(GDL_WIDE_WINPROJ) + 8), k);
}

void rc_wide_install(void)
{
    uint32_t pc = rc_x64_host_fn(projcalc_wide), wp = rc_x64_host_fn(winproject_wide);
    size_t i;
    int bad = 0;

    for (i = 0; i < sizeof(gdl_wide_projcalc_calls) / sizeof(gdl_wide_projcalc_calls[0]); i++)
        bad += rc_x64_repoint(gdl_wide_projcalc_calls[i], GDL_WIDE_PROJCALC, pc) != 0;
    for (i = 0; i < sizeof(gdl_wide_winproject_calls) / sizeof(gdl_wide_winproject_calls[0]); i++)
        bad += rc_x64_repoint(gdl_wide_winproject_calls[i], GDL_WIDE_WINPROJECT, wp) != 0;
    if (bad)
        gdl_boot_log("widescreen: %d call sites weren't as expected; left them alone", bad);
}
