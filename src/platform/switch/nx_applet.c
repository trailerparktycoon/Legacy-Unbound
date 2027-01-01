/* HOME, sleep and docking, through libnx's applet hooks.
 *
 * - Focus: the focus handling mode keeps the system's own suspension on
 *   HOME and sleep but still calls the OnFocusState hook, so platform.c
 *   can pause audio, rumble and the clock before the process stops, and
 *   start them again after.
 * - Sleep: OnResume comes after a wake; focus comes back separately.
 * - Docking: OnOperationMode; the window follows (1280x720 handheld,
 *   1920x1080 docked).
 *
 * The hooks only record what happened; platform.c acts on it from
 * gdl_platform_poll. */
#include "nx_platform.h"

#include "gdl_rt.h"

#include <switch.h>

#include <stdio.h>

static AppletHookCookie cookie;
static int hooked;
static unsigned pending;
static int focus = AppletFocusState_InFocus;
static int docked;

static void on_applet(AppletHookType hook, void *param)
{
    (void)param;
    /* Logged, since which hooks arrive depends on how the NRO was started
     * (docs/switch.md, check S3). */
    printf("gdl: applet: hook %d, focus %d\n", (int)hook, (int)appletGetFocusState());
    switch (hook) {
    case AppletHookType_OnFocusState:
        focus = (int)appletGetFocusState();
        pending |= GDL_NX_FOCUS;
        break;
    case AppletHookType_OnResume:
        pending |= GDL_NX_RESUME;
        break;
    case AppletHookType_OnOperationMode:
        docked = appletGetOperationMode() == AppletOperationMode_Console;
        pending |= GDL_NX_MODE;
        /* SDL's pump remakes the window's EGL surface right after this
         * hook, on this thread: the render thread lets go of the context
         * first, as on Android (platform.c). The next frame end hands it
         * back, on the new surface. */
        gdl_rt_release();
        break;
    default:
        break;
    }
}

void gdl_nx_applet_init(void)
{
    Result rc;

    if (hooked)
        return;
    docked = appletGetOperationMode() == AppletOperationMode_Console;
    focus = (int)appletGetFocusState();
    rc = appletSetFocusHandlingMode(AppletFocusHandlingMode_SuspendHomeSleepNotify);
    if (R_FAILED(rc))
        printf("gdl: applet: focus handling mode not set (0x%X)\n", (unsigned)rc);
    appletHook(&cookie, on_applet, NULL);
    hooked = 1;
    printf("gdl: applet: %s, focus %d\n", docked ? "docked" : "handheld", focus);
}

void gdl_nx_applet_exit(void)
{
    if (hooked)
        appletUnhook(&cookie);
    hooked = 0;
}

unsigned gdl_nx_applet_take(void)
{
    unsigned e = pending;

    pending = 0;
    return e;
}

int gdl_nx_focused(void)
{
    return focus == AppletFocusState_InFocus;
}

int gdl_nx_docked(void)
{
    return docked;
}

void gdl_nx_screen_size(int *w, int *h)
{
    *w = docked ? 1920 : 1280;
    *h = docked ? 1080 : 720;
}
