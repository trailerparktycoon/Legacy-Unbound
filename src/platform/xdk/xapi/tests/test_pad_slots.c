/* pad_slots: whose pad is whose, on live pads (pad.c), read as the game's
 * pad manager reads them: four players each on their own, a pad pulled and
 * plugged back in, sticks and triggers at their ends, the keyboard beside
 * player 1's pad, rumble to the right pad and none while rollback replays,
 * a LAN game's ports, and what rollback saves and puts back.
 *
 * pad.c is included for a pretend LAN session (the gdl_net_* calls it makes
 * are the functions here), and vpad.c for its virtual pads and keyboard:
 * SDL's own virtual controllers, which pad.c opens on their plug-in events
 * as it does real ones (test_pad_position.c has the faces by position). */
#include "gdl_buttons.h"
#include "gdl_net.h"
#include "gdl_pad_layout.h"
#include "gdl_platform.h"
#include "gdl_system_back.h"
#include "xdk/xapi.h"

#include <SDL.h>
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "check.h"

static void set_env(const char *name, const char *value)
{
#ifdef _WIN32
    char buf[256];
    snprintf(buf, sizeof buf, "%s=%s", name, value);
    _putenv(buf);
#else
    setenv(name, value, 1);
#endif
}

/* The pretend session: which ports have a player, what each plays, and
 * which one this console is. */
static int in_session, local_port;
static unsigned present;
static GdlNetPad merged[4];

static int test_net_active(void)
{
    return in_session;
}

static int test_net_port_connected(int port)
{
    return (present >> port) & 1;
}

static void test_net_port_state(int port, GdlNetPad *st)
{
    *st = merged[port];
}

static int test_net_local_port(void)
{
    return local_port;
}

#define gdl_net_active test_net_active
#define gdl_net_port_connected test_net_port_connected
#define gdl_net_port_state test_net_port_state
#define gdl_net_local_port test_net_local_port
#include "../pad.c"
#include "../../../sdl/vpad.c"

/* The game's side (gcontrolpadmanager): the handles it has open, what the
 * last frame told it of the devices, and what each port read. */
static HANDLE handle[4];
static DWORD came, went;
static XINPUT_STATE got[4];

static void open_port(int i)
{
    HANDLE h = XInputOpen(XDEVICE_TYPE_GAMEPAD, (DWORD)i, XDEVICE_NO_SLOT, NULL);

    CHECK(h != NULL);
    if (h) /* only ports 0-3 open, which gcc 13 needs to be told */
        handle[i] = h;
}

/* One frame: the pads that went are closed, the ones that came opened, and
 * each open one read. */
static void game_frame(void)
{
    int i;

    gdl_clock_advance_frame();
    CHECK(gdl_platform_poll());
    XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &came, &went);
    for (i = 0; i < 4; i++) {
        if (went & (1u << i)) {
            XInputClose(handle[i]);
            handle[i] = NULL;
        }
        if (came & (1u << i))
            open_port(i);
        memset(&got[i], 0, sizeof got[i]);
        if (handle[i])
            CHECK_EQ(XInputGetState(handle[i], &got[i]), ERROR_SUCCESS);
    }
}

/* Holds these on virtual pad n, or these keys, from now on (vpad.c). */
static void press(int n, const char *names)
{
    char s[192];
    snprintf(s, sizeof s, "%s", names);
    hold(n, s);
}

static void type(const char *names)
{
    char s[192];
    snprintf(s, sizeof s, "%s", names);
    press_keys(s);
}

/* The face buttons, triggers and shoulders a port reads, a bit each by
 * XINPUT_GAMEPAD_A ... */
static unsigned faces(int port)
{
    unsigned m = 0;
    int i;

    for (i = 0; i < 8; i++)
        if (got[port].Gamepad.bAnalogButtons[i])
            m |= 1u << i;
    return m;
}

enum {
    FA = 1 << XINPUT_GAMEPAD_A,
    FB = 1 << XINPUT_GAMEPAD_B,
    FX = 1 << XINPUT_GAMEPAD_X,
    FY = 1 << XINPUT_GAMEPAD_Y
};

static void check_faces(int line, unsigned p1, unsigned p2, unsigned p3, unsigned p4)
{
    const unsigned want[4] = {p1, p2, p3, p4};
    int i;

    for (i = 0; i < 4; i++)
        if (faces(i) != want[i]) {
            fprintf(stderr, "%s:%d: player %d reads buttons %02x, not %02x\n", __FILE__, line, i + 1, faces(i),
                    want[i]);
            check_failures++;
        }
}
#define FACES(p1, p2, p3, p4) check_faces(__LINE__, p1, p2, p3, p4)

static void slots(void)
{
    static const char *const holds[4] = {"a", "b", "x", "y"};
    SDL_VirtualJoystickDesc d;
    SDL_Joystick *fifth;
    int i, index;

    /* Player 1 is always there, for the keyboard; a pad joins them. */
    CHECK_EQ(XGetDevices(XDEVICE_TYPE_GAMEPAD), 1);
    open_port(0);
    game_frame();
    CHECK_EQ(came | went, 0);
    type("Z");
    game_frame();
    FACES(FA, 0, 0, 0);
    type("NONE");
    plug(0, "xbox");
    press(0, "b");
    game_frame();
    CHECK_EQ(came | went, 0);
    FACES(FB, 0, 0, 0);
    /* Each pad after it is the next player, and moves nobody. */
    for (i = 1; i < 4; i++) {
        plug(i, "xbox");
        game_frame();
        CHECK_EQ(came, 1u << i);
        CHECK_EQ(went, 0);
    }
    for (i = 0; i < 4; i++)
        press(i, holds[i]);
    game_frame();
    FACES(FA, FB, FX, FY);
    /* The keyboard stays player 1's alone. */
    type("X");
    game_frame();
    FACES(FA | FB, FB, FX, FY);
    type("NONE");

    /* A fifth has no player to be, and takes nobody's place. */
    SDL_zero(d);
    d.version = SDL_VIRTUAL_JOYSTICK_DESC_VERSION;
    d.type = SDL_JOYSTICK_TYPE_GAMECONTROLLER;
    d.naxes = SDL_CONTROLLER_AXIS_MAX;
    d.nbuttons = SDL_CONTROLLER_BUTTON_DPAD_RIGHT + 1;
    d.vendor_id = 0x045e;
    d.product_id = 0x02ea;
    d.name = "a fifth pad";
    index = SDL_JoystickAttachVirtualEx(&d);
    fifth = index >= 0 ? SDL_JoystickOpen(index) : NULL;
    CHECK(fifth != NULL);
    game_frame();
    CHECK_EQ(came | went, 0);
    FACES(FA, FB, FX, FY);
    index = device_of(fifth);
    SDL_JoystickClose(fifth);
    SDL_JoystickDetachVirtual(index);
    game_frame();
    CHECK_EQ(came | went, 0);
    FACES(FA, FB, FX, FY);

    /* Player 3's pad pulled: they alone are gone. The game asks for it
     * back (nobody has left a session), and plugged in it is theirs. */
    unplug(2);
    game_frame();
    CHECK_EQ(came, 0);
    CHECK_EQ(went, 4);
    FACES(FA, FB, 0, FY);
    CHECK_EQ(gdl_pad_left, 0);
    game_frame();
    CHECK_EQ(came | went, 0);
    plug(2, "xbox");
    press(2, "x");
    game_frame();
    CHECK_EQ(came, 4);
    CHECK_EQ(went, 0);
    FACES(FA, FB, FX, FY);

    /* Player 1's pulled: nobody moves up, and player 1 plays on from the
     * keyboard. Any pad plugged in next is player 1's again. */
    unplug(0);
    type("C");
    game_frame();
    CHECK_EQ(came | went, 0);
    FACES(FX, FB, FX, FY);
    type("NONE");
    plug(0, "switch");
    press(0, "a");
    game_frame();
    CHECK_EQ(came | went, 0);
    FACES(FA, FB, FX, FY);
    /* [controller] glyphs = auto was settled as the controllers started
     * (docs/pc-settings.md, "Button pictures"), with an Xbox pad's letters
     * then: one answer for the whole run, so words and pictures agree. */
    CHECK_EQ(gdl_glyphs_switch(), 0);

    /* A loose cable: out and in between two frames. The game is told both,
     * so it opens the pad again, and it is still player 2's. */
    unplug(1);
    plug(1, "xbox");
    press(1, "b");
    game_frame();
    CHECK_EQ(went, 2);
    CHECK_EQ(came, 2);
    FACES(FA, FB, FX, FY);
    /* A handle from before the pull is no way in to the new pad. */
    {
        HANDLE old = handle[3];
        XINPUT_STATE s;
        unplug(3);
        plug(3, "xbox");
        gdl_clock_advance_frame();
        CHECK(gdl_platform_poll());
        CHECK_EQ(XInputGetState(old, &s), ERROR_DEVICE_NOT_CONNECTED);
        game_frame();
        CHECK_EQ(went, 8);
        CHECK_EQ(came, 8);
    }
    for (i = 0; i < 4; i++)
        press(i, "NONE");
    game_frame();
    FACES(0, 0, 0, 0);
}

static void sticks_and_triggers(void)
{
    /* Full tilt every way: up and right are positive, and the far end up
     * (-32768 from SDL) doesn't turn into full tilt down. */
    press(1, "leftx=-32768 lefty=-32768 rightx=32767 righty=32767");
    game_frame();
    CHECK_EQ(got[1].Gamepad.sThumbLX, -32768);
    CHECK_EQ(got[1].Gamepad.sThumbLY, 32767);
    CHECK_EQ(got[1].Gamepad.sThumbRX, 32767);
    CHECK_EQ(got[1].Gamepad.sThumbRY, -32767);
    CHECK_EQ(got[0].Gamepad.sThumbLX, 0);
    /* The dead zone is the game's own: a small tilt comes through as it is. */
    press(1, "leftx=1 lefty=-1 righty=3000");
    game_frame();
    CHECK_EQ(got[1].Gamepad.sThumbLX, 1);
    CHECK_EQ(got[1].Gamepad.sThumbLY, 1);
    CHECK_EQ(got[1].Gamepad.sThumbRX, 0);
    CHECK_EQ(got[1].Gamepad.sThumbRY, -3000);

    /* Triggers from rest to the end, and half way. Player 2 has Start on
     * the right one: a pull of half or more is a press. */
    press(1, "lefttrigger=32767 righttrigger=-400");
    game_frame();
    CHECK_EQ(got[1].Gamepad.bAnalogButtons[XINPUT_GAMEPAD_LEFT_TRIGGER], 255);
    CHECK_EQ(got[1].Gamepad.wButtons, 0);
    press(1, "lefttrigger=0 righttrigger=400");
    game_frame();
    CHECK(got[1].Gamepad.bAnalogButtons[XINPUT_GAMEPAD_LEFT_TRIGGER] >= 126);
    CHECK(got[1].Gamepad.bAnalogButtons[XINPUT_GAMEPAD_LEFT_TRIGGER] <= 128);
    CHECK_EQ(got[1].Gamepad.wButtons, XINPUT_GAMEPAD_START);
    press(1, "NONE");
    game_frame();
    CHECK_EQ(got[1].Gamepad.bAnalogButtons[XINPUT_GAMEPAD_LEFT_TRIGGER], 0);
    CHECK_EQ(got[1].Gamepad.wButtons, 0);

    /* Player 1's keyboard over their pad: a key tilts the stick all the
     * way, and let go the pad's own tilt is back. */
    press(0, "leftx=9000 lefty=9000 x");
    type("Left Z");
    game_frame();
    CHECK_EQ(got[0].Gamepad.sThumbLX, -32768);
    CHECK_EQ(got[0].Gamepad.sThumbLY, -9000);
    FACES(FA | FX, 0, 0, 0);
    type("NONE");
    game_frame();
    CHECK_EQ(got[0].Gamepad.sThumbLX, 9000);
    FACES(FX, 0, 0, 0);
    press(0, "NONE");
    game_frame();
}

static void motors(int port, int left, int right)
{
    XINPUT_FEEDBACK fb;

    memset(&fb, 0, sizeof fb);
    fb.Header.dwStatus = ERROR_IO_PENDING;
    fb.Rumble.wLeftMotorSpeed = (WORD)left;
    fb.Rumble.wRightMotorSpeed = (WORD)right;
    CHECK_EQ(XInputSetState(handle[port], &fb), ERROR_SUCCESS);
    CHECK_EQ(fb.Header.dwStatus, ERROR_SUCCESS); /* the game waits for this one before the next */
}

/* What pad n's motors do now, and how often they have been told since the
 * last check. */
static int told_before[4];

static void check_motors(int line, int n, int low, int high, int told)
{
    int calls = vpad_rumble_n[n] - told_before[n];

    told_before[n] = vpad_rumble_n[n];
    if (calls != told || (told && (vpad_last_low[n] != low || vpad_last_high[n] != high))) {
        fprintf(stderr, "%s:%d: pad %d told %d times, now %d %d; not %d times, %d %d\n", __FILE__, line, n, calls,
                vpad_last_low[n], vpad_last_high[n], told, low, high);
        check_failures++;
    }
}
#define MOTORS(n, low, high, told) check_motors(__LINE__, n, low, high, told)

static void rumble_test(void)
{
    int i;

    memcpy(told_before, vpad_rumble_n, sizeof told_before);
    /* Player 3 is hit: their pad alone, the heavy motor the heavy one. */
    motors(2, 0x4000, 0x1000);
    MOTORS(2, 0x4000, 0x1000, 1);
    MOTORS(0, 0, 0, 0);
    MOTORS(1, 0, 0, 0);
    MOTORS(3, 0, 0, 0);
    motors(2, 0, 0);
    MOTORS(2, 0, 0, 1);

    /* Rollback replays frames: the motors are left as they are, and at the
     * end each pad gets the last thing the game asked of it, once. */
    motors(1, 0x2000, 0);
    MOTORS(1, 0x2000, 0, 1);
    gdl_pad_rumble_hold(1);
    motors(1, 0x7000, 0x7000);
    motors(1, 0, 0x500);
    motors(3, 0x100, 0);
    for (i = 0; i < 4; i++)
        MOTORS(i, 0, 0, 0);
    gdl_pad_rumble_hold(0);
    MOTORS(0, 0, 0, 0);
    MOTORS(1, 0, 0x500, 1);
    MOTORS(2, 0, 0, 0);
    MOTORS(3, 0x100, 0, 1);
    /* Said once: the next replay owes nothing for it. */
    gdl_pad_rumble_hold(1);
    gdl_pad_rumble_hold(0);
    for (i = 0; i < 4; i++)
        MOTORS(i, 0, 0, 0);
    motors(1, 0, 0);
    motors(3, 0, 0);
    MOTORS(1, 0, 0, 1);
    MOTORS(3, 0, 0, 1);

    /* A pad pulled while something is still owed to it. */
    gdl_pad_rumble_hold(1);
    motors(3, 0x100, 0x100);
    unplug(3);
    game_frame();
    CHECK_EQ(went, 8);
    gdl_pad_rumble_hold(0);
    MOTORS(3, 0, 0, 0);
    plug(3, "xbox");
    game_frame();
    CHECK_EQ(came, 8);
}

/* A LAN or online game: this console's one player is player 3 there, on
 * the pad that is player 1's alone, and the keyboard. */
static void session(void)
{
    GdlNetPad np;

    in_session = 1;
    local_port = 2;
    present = 7;
    memset(merged, 0, sizeof merged);
    /* Pad 4 is plugged in here, but the session has no player 4. */
    game_frame();
    CHECK_EQ(went, 8);
    CHECK_EQ(came, 0);
    gdl_pad_left = 0;

    /* What goes to the session: this pad through player 3's buttons
     * (A and B swapped), with the keyboard's. */
    press(0, "b lefty=-32768 righttrigger=32767");
    type("Right");
    gdl_clock_advance_frame();
    CHECK(gdl_platform_poll());
    memset(&np, 0xAB, sizeof np);
    gdl_pad_local_state(&np);
    CHECK_EQ(np.analog[XINPUT_GAMEPAD_A], 255);
    CHECK_EQ(np.analog[XINPUT_GAMEPAD_B], 0);
    CHECK_EQ(np.analog[XINPUT_GAMEPAD_RIGHT_TRIGGER], 255);
    CHECK_EQ(np.buttons, 0);
    CHECK_EQ(np.lx, 32767);
    CHECK_EQ(np.ly, 32767);
    CHECK_EQ(np.rx | np.ry, 0);

    /* What the game reads is the session's, on every port: not the pads
     * here, which are for a later frame. */
    merged[0].analog[XINPUT_GAMEPAD_Y] = 255;
    merged[1].buttons = XINPUT_GAMEPAD_START;
    merged[1].ry = -32768;
    merged[2].lx = 1234;
    game_frame();
    FACES(FY, 0, 0, 0);
    CHECK_EQ(got[1].Gamepad.wButtons, XINPUT_GAMEPAD_START);
    CHECK_EQ(got[1].Gamepad.sThumbRY, -32768);
    CHECK_EQ(got[2].Gamepad.sThumbLX, 1234);

    /* Only this console's player rumbles here, on their pad; the pads of
     * the other slots belong to nobody. */
    memcpy(told_before, vpad_rumble_n, sizeof told_before);
    motors(2, 0x3000, 0x2000);
    motors(0, 0x1111, 0x1111);
    motors(1, 0x2222, 0x2222);
    MOTORS(0, 0x3000, 0x2000, 1);
    MOTORS(1, 0, 0, 0);
    MOTORS(2, 0, 0, 0);
    motors(2, 0, 0);
    MOTORS(0, 0, 0, 1);

    /* Player 2 leaves the session: noted, so the frame end takes them out
     * of the game instead of asking for their controller. */
    present = 5;
    game_frame();
    CHECK_EQ(went, 2);
    CHECK_EQ(gdl_pad_left, 2);
    gdl_pad_left = 0;
    game_frame();
    CHECK_EQ(gdl_pad_left, 0);
    present = 7;
    game_frame();
    CHECK_EQ(came, 2);
    CHECK_EQ(gdl_pad_left, 0);
}

/* Rollback: frames played ahead on a guess are gone back from and played
 * again. The game's own memory (its handles) goes back with the pads'. */
static void gone_back(void)
{
    unsigned char saved[1024], again[1024];
    HANDLE handles[4];
    XINPUT_STATE first[4];
    size_t n;

    merged[1].lx = 100;
    game_frame();
    n = gdl_pad_sim_state(saved, sizeof saved, 0);
    CHECK(n > 0);
    memcpy(handles, handle, sizeof handles);
    /* Not a byte short of what it needs. */
    memset(again, 0x5A, sizeof again);
    CHECK_EQ(gdl_pad_sim_state(again, n - 1, 0), 0);
    CHECK_EQ(again[0], 0x5A);

    /* The next frame as it really goes. */
    merged[1].lx = 200;
    game_frame();
    memcpy(first, got, sizeof first);
    CHECK_EQ(came | went, 0);

    /* The guess: player 2 has left, player 4 has come, everyone moves. */
    gdl_pad_sim_state(saved, sizeof saved, 1);
    memcpy(handle, handles, sizeof handle);
    present = 13;
    merged[0].lx = merged[2].lx = 5;
    game_frame();
    CHECK_EQ(went, 2);
    CHECK_EQ(came, 8);
    merged[0].lx = 6;
    game_frame();
    merged[0].lx = 7;
    game_frame();

    /* Back, and again with what really came: the same frame, down to the
     * packet numbers, with player 2 never gone and player 4 never come. */
    gdl_pad_sim_state(saved, sizeof saved, 1);
    memcpy(handle, handles, sizeof handle);
    CHECK_EQ(gdl_pad_sim_state(again, sizeof again, 0), n);
    CHECK(memcmp(saved, again, n) == 0);
    present = 7;
    merged[0].lx = 0;
    merged[2].lx = 1234;
    game_frame();
    CHECK_EQ(came | went, 0);
    CHECK(memcmp(first, got, sizeof first) == 0);
    gdl_pad_left = 0;
}

int main(int argc, char **argv)
{
    (void)argc;
    (void)argv;
    set_env("GDL_PAD2_BUTTONS", "start=righttrigger; rt=start");
    set_env("GDL_PAD3_BUTTONS", "a=b; b=a");
    gdl_config_load();
    CHECK_EQ(gdl_platform_init(), 0);
    if (!gdl_vpad_on()) {
        fprintf(stderr, "pad_slots: the controllers didn't start: %s\n", SDL_GetError());
        return 1;
    }
    CHECK_EQ(gdl_glyphs_switch(), 0);
    XInitDevices(0, NULL);
    slots();
    sticks_and_triggers();
    rumble_test();
    session();
    gone_back();
    gdl_platform_shutdown();
    return check_result("xapi_pad_slots");
}
