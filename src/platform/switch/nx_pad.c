/* Which of switch-sdl2's joysticks have a controller behind them.
 *
 * switch-sdl2 2.28 opens every Npad slot as a joystick at start-up,
 * plugged in or not: joystick 0 reads Npad No1 together with the handheld
 * Joy-Con, and joystick i reads No(i+1) (padConfigureInput(8, ...), then
 * padInitializeWithMask per slot). SDL so reports every slot as a
 * connected controller and sends no hot-plug events, and the XAPI pad
 * module (src/platform/xdk/xapi/pad.c) asks here instead. Kept apart from
 * pad.c so libnx's headers never meet the XDK ones. */
#include "gdl_platform.h"

#include <switch.h>

#include <stdio.h>
#include <string.h>

int gdl_nx_pad_present(int device_index)
{
    if (device_index < 0 || device_index > 7)
        return 0;
    if (device_index == 0 && hidGetNpadStyleSet(HidNpadIdType_Handheld) != 0)
        return 1;
    return hidGetNpadStyleSet((HidNpadIdType)(HidNpadIdType_No1 + device_index)) != 0;
}

/* The system's controller screen ("Change Grip/Order") for up to four
 * players: Joy-Con pairs, single Joy-Con held sideways and Pro
 * Controllers, numbered left to right, each player box in the colour of
 * that player's panel in the game (yellow, blue, red, green). switch-sdl2
 * opens the same screen by itself when the Joy-Con leave the console, for
 * up to eight; this one is on demand, from minus and plus held together
 * (pad.c). It blocks until the player closes it; the pads are read again
 * afterwards. Returns the number of players it reported, or -1. */
int gdl_nx_pad_setup(void)
{
    static const HidLaControllerSupportArgColor colors[4] = {
        {230, 200, 40, 255}, {60, 110, 230, 255}, {220, 50, 50, 255}, {50, 190, 70, 255}};
    HidLaControllerSupportArg arg;
    HidLaControllerSupportResultInfo info;
    Result rc;

    hidLaCreateControllerSupportArg(&arg);
    arg.hdr.player_count_min = 0;
    arg.hdr.player_count_max = 4;
    arg.hdr.enable_identification_color = 1;
    for (int i = 0; i < 4; i++)
        arg.identification_color[i] = colors[i];
    memset(&info, 0, sizeof(info));
    printf("gdl: pads: controller screen opened\n");
    gdl_platform_away = 1; /* until the player closes it */
    rc = hidLaShowControllerSupportForSystem(&info, &arg, false);
    gdl_platform_away = 0;
    if (R_FAILED(rc)) {
        printf("gdl: pads: controller screen failed (0x%X)\n", (unsigned)rc);
        return -1;
    }
    printf("gdl: pads: controller screen closed, %d players\n", (int)info.player_count);
    return (int)info.player_count;
}
