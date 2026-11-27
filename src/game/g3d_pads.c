/* G3DGetActivePadCount on the Switch, until gdl_game builds C++.
 *
 * shell3d/gcontrolpads.cpp returns its pad manager's count of active pads,
 * which fakelib.c's sceMtapPortOpen and sceMtapGetConnection compare with
 * port * 4 + slot. The manager is C++ (gdl_game builds C only), so the
 * generated stub returned 0 and every multitap port read as closed
 * (hardware run 6). This counts the gamepads the platform reports
 * plugged in, through XGetDevices (src/platform/xdk/xapi/pad.c). Once
 * gdl_game builds gcontrolpads.cpp, the game's own definition comes first
 * in the link and this one goes unused. */
#include "xdk/xapi.h"

int G3DGetActivePadCount(void)
{
    DWORD ports = XGetDevices(XDEVICE_TYPE_GAMEPAD);
    int n = 0;

    for (; ports; ports &= ports - 1)
        n++;
    return n;
}
