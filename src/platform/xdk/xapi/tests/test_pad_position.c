/* pad_position: face buttons go by position on every pad. A virtual Switch
 * Pro Controller ("switch") or Xbox pad ("xbox") is plugged in after the
 * game's own start-up (gdl_platform_init), opened by pad.c on its hot-plug
 * event, and read as the game reads it (XInputGetState): the bottom button
 * must be the Xbox's A (confirm), the right one B (back), the left X and
 * the top Y, whatever is printed on them.
 *
 * SDL's own mapping for a virtual pad has no letters to follow, so the
 * Switch one gets the mapping SDL's built-in list chose for a real Pro
 * Controller on this system. The list has two rows for it, by letter and by
 * position, and SDL picks one by SDL_HINT_GAMECONTROLLER_USE_BUTTON_LABELS
 * when the controllers start. */
#include "gdl_pad_layout.h"
#include "gdl_platform.h"
#include "xdk/xapi.h"

#include <SDL.h>
#include <stdio.h>
#include <string.h>

#include "check.h"

/* A real Pro Controller as this system's driver numbers its buttons. */
#if defined(_WIN32)
#define PRO_GUID "030000007e0500000920000000000000" /* DirectInput */
enum { PRO_BOTTOM = 0, PRO_RIGHT = 1, PRO_LEFT = 2, PRO_TOP = 3 };
#elif defined(__APPLE__)
#define PRO_GUID "050000007e05000009200000ff070000" /* Apple's GameController: A B X Y as printed */
enum { PRO_BOTTOM = 1, PRO_RIGHT = 0, PRO_LEFT = 3, PRO_TOP = 2 };
#else
#define PRO_GUID "050000007e0500000920000001800000" /* Linux's hid-nintendo */
enum { PRO_BOTTOM = 0, PRO_RIGHT = 1, PRO_LEFT = 3, PRO_TOP = 2 };
#endif

static SDL_Joystick *joy;
static HANDLE pad;

static int attach(int is_switch)
{
    SDL_VirtualJoystickDesc d;
    int index;

    SDL_zero(d);
    d.version = SDL_VIRTUAL_JOYSTICK_DESC_VERSION;
    d.type = SDL_JOYSTICK_TYPE_GAMECONTROLLER;
    d.naxes = SDL_CONTROLLER_AXIS_MAX;
    d.nbuttons = 16;
    d.nhats = 1;
    d.vendor_id = is_switch ? 0x057e : 0x045e;
    d.product_id = is_switch ? 0x2009 : 0x02ea;
    d.name = is_switch ? "Nintendo Switch Pro Controller" : "Xbox One S Controller";
    index = SDL_JoystickAttachVirtualEx(&d);
    if (index >= 0)
        joy = SDL_JoystickOpen(index);
    return joy ? index : -1;
}

/* SDL's mapping for a real Pro Controller, given to the virtual one. */
static void map_as_pro(int index)
{
    char guid[33], row[1024];
    char *m = SDL_GameControllerMappingForGUID(SDL_JoystickGetGUIDFromString(PRO_GUID));
    const char *rest = m ? strchr(m, ',') : NULL;

    CHECK(rest != NULL);
    if (!rest)
        return;
    SDL_JoystickGetGUIDString(SDL_JoystickGetDeviceGUID(index), guid, sizeof guid);
    snprintf(row, sizeof row, "%s%s", guid, rest);
    printf("SDL's mapping: %s\n", m);
    CHECK(SDL_GameControllerAddMapping(row) >= 0);
    SDL_free(m);
}

/* Holds one of the pad's own buttons for a frame and checks that the game
 * reads `want` (XINPUT_GAMEPAD_A ...) and no other face button. */
static void press(const char *place, int raw, int want)
{
    static const char names[] = "ABXY";
    static const int face[4] = {XINPUT_GAMEPAD_A, XINPUT_GAMEPAD_B, XINPUT_GAMEPAD_X, XINPUT_GAMEPAD_Y};
    XINPUT_STATE s;
    int i;

    CHECK_EQ(SDL_JoystickSetVirtualButton(joy, raw, 1), 0);
    gdl_clock_advance_frame();
    CHECK(gdl_platform_poll());
    memset(&s, 0, sizeof s);
    CHECK_EQ(XInputGetState(pad, &s), ERROR_SUCCESS);
    printf("%s button (raw %d): the game reads", place, raw);
    for (i = 0; i < 4; i++)
        if (s.Gamepad.bAnalogButtons[face[i]])
            printf(" %c", names[i]);
    printf("\n");
    fflush(stdout);
    for (i = 0; i < 4; i++)
        CHECK_EQ(s.Gamepad.bAnalogButtons[face[i]], face[i] == want ? 255 : 0);
    SDL_JoystickSetVirtualButton(joy, raw, 0);
}

int main(int argc, char **argv)
{
    int is_switch = argc > 1 && strcmp(argv[1], "switch") == 0, index;

    gdl_config_load();
    CHECK_EQ(gdl_platform_init(), 0);
    if (!gdl_vpad_on()) {
        fprintf(stderr, "pad_position: the controllers didn't start: %s\n", SDL_GetError());
        return 1;
    }
    /* What SDL's own driver for Nintendo pads (HIDAPI) asks, with the same
     * default: 1 is by letter. */
    CHECK_EQ(SDL_GetHintBoolean(SDL_HINT_GAMECONTROLLER_USE_BUTTON_LABELS, SDL_TRUE), SDL_FALSE);
    XInitDevices(0, NULL);
    pad = XInputOpen(XDEVICE_TYPE_GAMEPAD, 0, XDEVICE_NO_SLOT, NULL);
    CHECK(pad != NULL);
    /* The start screen's "Connect a controller" and Controls page follow
     * what is plugged in. */
    CHECK_EQ(gdl_pad_has_controller(0), 0);
    index = attach(is_switch);
    CHECK(index >= 0);
    if (!pad || index < 0)
        return check_result("xapi_pad_position");
    if (is_switch)
        map_as_pro(index);
    press("bottom", is_switch ? PRO_BOTTOM : SDL_CONTROLLER_BUTTON_A, XINPUT_GAMEPAD_A);
    press("right", is_switch ? PRO_RIGHT : SDL_CONTROLLER_BUTTON_B, XINPUT_GAMEPAD_B);
    press("left", is_switch ? PRO_LEFT : SDL_CONTROLLER_BUTTON_X, XINPUT_GAMEPAD_X);
    press("top", is_switch ? PRO_TOP : SDL_CONTROLLER_BUTTON_Y, XINPUT_GAMEPAD_Y);
    /* glyphs = auto still shows the pictures for the letters on the pad. */
    CHECK_EQ(gdl_glyphs_switch(), is_switch);
    CHECK_EQ(gdl_pad_has_controller(0), 1);
    CHECK_EQ(gdl_pad_has_controller(1), 0);
    CHECK_EQ(gdl_pad_has_controller(4), 0);
    XInputClose(pad);
    SDL_JoystickClose(joy);
    CHECK_EQ(SDL_JoystickDetachVirtual(index), 0);
    CHECK(gdl_platform_poll());
    CHECK_EQ(gdl_pad_has_controller(0), 0);
    gdl_platform_shutdown();
    return check_result(is_switch ? "xapi_pad_position switch" : "xapi_pad_position xbox");
}
