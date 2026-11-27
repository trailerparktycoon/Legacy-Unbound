/* Widescreen for the game's own view tests (docs/pc-settings.md).
 *
 * The gfx lane draws a wider picture (gdl_glb_x_squeeze, GDL_ASPECT), but
 * the game still decides what is "on screen" from its own 4:3 camera:
 *
 * - _MBWorldSphereClip tests spheres against the view's side planes, which
 *   _pbProjCalc stores as sin and cos of the half angle at camera +0x60 and
 *   +0x64. _do_enemies keeps that result per enemy, and enemy_ai_control
 *   and the move_logic routines idle an enemy that is out of range and not
 *   "visible"; the renderer's object test uses it too.
 * - _MBWindowProject gives the screen position the camera code keeps the
 *   players inside (_screen_limitation, someone_will_be_off_screen,
 *   _do_camera, DiffRate, _get_screen_pos).
 *
 * In a wider picture both must see the wider view, or enemies in the side
 * strips stand idle and players meet an invisible wall at the 4:3 edge.
 * The calls into those two functions are redirected here: after
 * _pbProjCalc the side planes are widened to atan(w tan a), and
 * _MBWindowProject's x is pulled towards the centre by the squeeze, so
 * the game's 640-wide screen spans the whole picture. With the game's own
 * 4:3 the wrappers change nothing. The addresses and the arithmetic are
 * in include/gdl_wide.h, shared with the 64-bit host (rc_wide_x64.c). */
#include "boot.h"
#include "gdl_wide.h"

#include <stdint.h>
#include <string.h>
#include <windows.h>

/* src/platform/xdk/gfx: game x over drawn x, 1 at 4:3. */
float gdl_glb_x_squeeze(void);

static void __cdecl widen_side_planes(void)
{
    float k = gdl_glb_x_squeeze();
    uint8_t *pbg, *cam;

    if (!gdl_wide_on(k))
        return;
    pbg = *(uint8_t **)(uintptr_t)GDL_WIDE_PBG;
    if (!pbg || !(cam = *(uint8_t **)(pbg + 4)))
        return;
    gdl_wide_planes((float *)(cam + GDL_WIDE_CAM_SIN), (float *)(cam + GDL_WIDE_CAM_COS), k);
}

/* _pbProjCalc takes nothing and returns nothing; its callers expect no
 * register but esp, ebx, esi, edi and ebp kept, which the C call keeps. */
static void __cdecl projcalc_wide(void)
{
    ((void(__cdecl *)(void))(uintptr_t)GDL_WIDE_PROJCALC)();
    widen_side_planes();
}

typedef void(__cdecl *WinProject)(const float *pt, const void *cam, float *view, int16_t *out);

static void __cdecl winproject_wide(const float *pt, const void *cam, float *view, int16_t *out)
{
    float k = gdl_glb_x_squeeze();

    ((WinProject)(uintptr_t)GDL_WIDE_WINPROJECT)(pt, cam, view, out);
    if (!gdl_wide_on(k) || !out)
        return;
    out[0] = gdl_wide_x(out[0], ((const float *)*(uintptr_t *)(uintptr_t)GDL_WIDE_WINPROJ)[2], k);
}

/* Points a `call rel32` at `site` from `from` to `to`; 0 on success. */
static int patch_call(uint32_t site, uint32_t from, void *to)
{
    uint8_t *p = (uint8_t *)(uintptr_t)site;
    DWORD old;
    int32_t rel;

    if (p[0] != 0xE8)
        return -1;
    memcpy(&rel, p + 1, 4);
    if (site + 5 + (uint32_t)rel != from)
        return -1;
    rel = (int32_t)((uint32_t)(uintptr_t)to - (site + 5));
    if (!VirtualProtect(p, 5, PAGE_EXECUTE_READWRITE, &old))
        return -1;
    memcpy(p + 1, &rel, 4);
    VirtualProtect(p, 5, old, &old);
    FlushInstructionCache(GetCurrentProcess(), p, 5);
    return 0;
}

void gdl_wide_install(void)
{
    size_t i;
    int bad = 0;

    for (i = 0; i < sizeof(gdl_wide_projcalc_calls) / sizeof(gdl_wide_projcalc_calls[0]); i++)
        bad += patch_call(gdl_wide_projcalc_calls[i], GDL_WIDE_PROJCALC, (void *)projcalc_wide) != 0;
    for (i = 0; i < sizeof(gdl_wide_winproject_calls) / sizeof(gdl_wide_winproject_calls[0]); i++)
        bad += patch_call(gdl_wide_winproject_calls[i], GDL_WIDE_WINPROJECT, (void *)winproject_wide) != 0;
    if (bad)
        gdl_boot_log("widescreen: %d call sites weren't as expected; left them alone", bad);
}
