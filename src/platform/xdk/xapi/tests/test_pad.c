/* pad: pad script playback gives exact states and device changes per
 * frame under the fixed clock. With the argument "env" the script comes
 * from GDL_PAD_SCRIPT (tests/pad_script.txt) instead. */
#include "gdl_buttons.h"
#include "gdl_platform.h"
#include "gdl_system_back.h"
#include "xdk/xapi.h"

#include <stddef.h>
#include <stdio.h>
#include <string.h>

#include "check.h"
#include "../xapi_internal.h"

#include <SDL.h>

static const char script_text[] =
    "# a test script\n"
    "0 0 NONE\n"
    "2 0 A START LX=-32768 LY=100\n"
    "3 0 A=128 RT=200 RY=-5   # replaces the whole state\n"
    "5 1 B\n"
    "7 0 UNPLUG\n"
    "9 0 UP\n"
    "11 1 UNPLUG\n"
    "+1 1 BLACK WHITE LT RX=32767\n";

static void step_to(uint64_t frame)
{
    while (gdl_clock_frame() < frame)
        gdl_clock_advance_frame();
}

static XINPUT_STATE get(HANDLE h, DWORD expect_result)
{
    XINPUT_STATE s;
    memset(&s, 0xAB, sizeof(s));
    CHECK_EQ(XInputGetState(h, &s), expect_result);
    return s;
}

/* The binding parsers, and the defaults the settings file offers. */
static void bindings(void)
{
    int codes[4], axis[4], ids[4];

    CHECK_EQ(gdl_pad_parse_keys("Backspace, Escape", codes, 4), 2);
    CHECK_EQ(codes[0], SDL_SCANCODE_BACKSPACE);
    CHECK_EQ(codes[1], SDL_SCANCODE_ESCAPE);
    CHECK_EQ(gdl_pad_parse_keys(" Left Shift ,Keypad 8", codes, 4), 2);
    CHECK_EQ(codes[0], SDL_SCANCODE_LSHIFT);
    CHECK_EQ(codes[1], SDL_SCANCODE_KP_8);
    CHECK_EQ(gdl_pad_parse_keys("Z, Nonsense", codes, 4), -2);
    CHECK_EQ(gdl_pad_parse_keys("", codes, 4), 0);
    CHECK_EQ(gdl_pad_parse_buttons("rightshoulder, lefttrigger", axis, ids, 4), 2);
    CHECK_EQ(axis[0], 0);
    CHECK_EQ(ids[0], SDL_CONTROLLER_BUTTON_RIGHTSHOULDER);
    CHECK_EQ(axis[1], 1);
    CHECK_EQ(ids[1], SDL_CONTROLLER_AXIS_TRIGGERLEFT);
    CHECK_EQ(gdl_pad_parse_buttons("a, bogus", axis, ids, 4), -2);
    /* Every default parses. */
    CHECK_EQ(gdl_pad_parse_keys(gdl_setting_default("GDL_KEY_BACK"), codes, 4), 2);
    CHECK_EQ(gdl_pad_parse_keys(gdl_setting_default("GDL_KEY_LEFT_UP"), codes, 4), 1);
    CHECK_EQ(codes[0], SDL_SCANCODE_UP);
    CHECK_EQ(gdl_pad_parse_buttons(gdl_setting_default("GDL_BUTTON_BLACK"), axis, ids, 4), 1);
    CHECK_EQ(ids[0], SDL_CONTROLLER_BUTTON_RIGHTSHOULDER);
}

/* Android's system Back (pad.c, gdl_system_back.h) is player 1's Back,
 * the button Escape is on a keyboard. Every start-screen page (the menu,
 * Saves, Join online's room code, Find a game, the lobby, the update and
 * notice pages) goes back on that button as on B, so Back goes back on
 * each as Escape and B do; in the game it is Escape's button too. A
 * handheld's B sent with it is one press. */
static void system_back(void)
{
    static Uint8 keys[SDL_NUM_SCANCODES];
    GdlPadState esc, sys;
    GdlSystemBack s = {0};

    /* Escape's buttons, and the system Back's: the same. */
    memset(&esc, 0, sizeof esc);
    keys[SDL_SCANCODE_ESCAPE] = 1;
    gdl_bind_keys(keys, SDL_NUM_SCANCODES, 0, &esc);
    keys[SDL_SCANCODE_ESCAPE] = 0;
    CHECK_EQ(esc.buttons, XINPUT_GAMEPAD_BACK);
    memset(&sys, 0, sizeof sys);
    CHECK_EQ(gdl_system_back_key(&s, 1000), 1);
    if (gdl_system_back_read(&s, 1))
        sys.buttons |= XINPUT_GAMEPAD_BACK;
    CHECK_EQ(sys.buttons, esc.buttons);
    CHECK(!memcmp(sys.analog, esc.analog, sizeof sys.analog));

    /* Held while the key is down; gone once it is up. */
    CHECK_EQ(gdl_system_back_read(&s, 1), 1);
    CHECK_EQ(gdl_system_back_read(&s, 0), 1);
    CHECK_EQ(gdl_system_back_read(&s, 0), 0);
    /* A tap down and up between two reads still reads once. */
    CHECK_EQ(gdl_system_back_key(&s, 2000), 1);
    CHECK_EQ(gdl_system_back_read(&s, 0), 1);
    CHECK_EQ(gdl_system_back_read(&s, 0), 0);

    /* The pad's B, then Back from the same press: Back doesn't count. */
    CHECK_EQ(gdl_system_back_pad(&s, 3000), 1);
    CHECK_EQ(gdl_system_back_key(&s, 3000 + GDL_SYSTEM_BACK_MS - 1), 0);
    CHECK_EQ(gdl_system_back_read(&s, 1), 0);
    /* Back first, then the B: Back is let go, and the report page drops
     * the B. */
    CHECK_EQ(gdl_system_back_key(&s, 4000), 1);
    CHECK_EQ(gdl_system_back_pad(&s, 4010), 0);
    CHECK_EQ(gdl_system_back_read(&s, 1), 0);
    /* Apart, both count. */
    CHECK_EQ(gdl_system_back_pad(&s, 5000), 1);
    CHECK_EQ(gdl_system_back_key(&s, 5000 + GDL_SYSTEM_BACK_MS), 1);
    CHECK_EQ(gdl_system_back_read(&s, 0), 1);
    CHECK_EQ(gdl_system_back_pad(&s, 5000 + 2 * GDL_SYSTEM_BACK_MS), 1);

    /* On the top menu a system Back alone leaves the app, once, when no
     * pad's B can still come with it. */
    {
        uint64_t armed = 0;

        memset(&s, 0, sizeof s);
        CHECK_EQ(gdl_system_back_key(&s, 1000), 1);
        CHECK_EQ(gdl_system_back_leave(&s, &armed, 1, 1005), 0);
        CHECK_EQ(gdl_system_back_leave(&s, &armed, 0, 1000 + GDL_SYSTEM_BACK_MS - 1), 0);
        CHECK_EQ(gdl_system_back_leave(&s, &armed, 0, 1000 + GDL_SYSTEM_BACK_MS), 1);
        CHECK_EQ(gdl_system_back_leave(&s, &armed, 0, 1010 + GDL_SYSTEM_BACK_MS), 0);
        /* Not one that came from a page the press closed. */
        CHECK_EQ(gdl_system_back_key(&s, 3000), 1);
        CHECK_EQ(gdl_system_back_leave(&s, &armed, 0, 3000 + GDL_SYSTEM_BACK_MS), 0);
        /* Back, then the pad's B of the same press; the B first; B alone. */
        CHECK_EQ(gdl_system_back_key(&s, 5000), 1);
        CHECK_EQ(gdl_system_back_leave(&s, &armed, 1, 5005), 0);
        CHECK_EQ(gdl_system_back_pad(&s, 5020), 0);
        CHECK_EQ(gdl_system_back_leave(&s, &armed, 0, 5000 + GDL_SYSTEM_BACK_MS), 0);
        CHECK_EQ(gdl_system_back_pad(&s, 7000), 1);
        CHECK_EQ(gdl_system_back_leave(&s, &armed, 1, 7005), 0);
        CHECK_EQ(gdl_system_back_key(&s, 7020), 0);
        CHECK_EQ(gdl_system_back_leave(&s, &armed, 0, 7020 + GDL_SYSTEM_BACK_MS), 0);
    }
}

/* Minus and plus on the Switch (pad.c, nx_setup_combo): the controller
 * screen outside a network game, never in one, where the two held leave
 * it (net.c, leave_wanted). */
static void setup_combo(void)
{
    int st = 0;

    /* Still held from before the run (a session just left): not until both
     * are up. */
    CHECK_EQ(gdl_pad_setup_opens(&st, 1, 1, 0), 0);
    CHECK_EQ(gdl_pad_setup_opens(&st, 1, 0, 0), 0);
    CHECK_EQ(gdl_pad_setup_opens(&st, 1, 1, 0), 0);
    CHECK_EQ(gdl_pad_setup_opens(&st, 0, 0, 0), 0);
    /* On its own console: once per press, whichever goes down first; one
     * alone never. */
    CHECK_EQ(gdl_pad_setup_opens(&st, 1, 0, 0), 0);
    CHECK_EQ(gdl_pad_setup_opens(&st, 1, 1, 0), 1);
    CHECK_EQ(gdl_pad_setup_opens(&st, 1, 1, 0), 0);
    CHECK_EQ(gdl_pad_setup_opens(&st, 0, 1, 0), 0);
    CHECK_EQ(gdl_pad_setup_opens(&st, 1, 1, 0), 1);
    CHECK_EQ(gdl_pad_setup_opens(&st, 0, 0, 0), 0);
    CHECK_EQ(gdl_pad_setup_opens(&st, 1, 1, 0), 1);
    CHECK_EQ(gdl_pad_setup_opens(&st, 0, 0, 0), 0);
    /* In a network game: pressed, held for the two seconds, pressed again. */
    CHECK_EQ(gdl_pad_setup_opens(&st, 0, 1, 1), 0);
    for (int i = 0; i < 60; i++)
        CHECK_EQ(gdl_pad_setup_opens(&st, 1, 1, 1), 0);
    CHECK_EQ(gdl_pad_setup_opens(&st, 0, 0, 1), 0);
    CHECK_EQ(gdl_pad_setup_opens(&st, 1, 1, 1), 0);
    /* It ends with the two held, or with minus alone (it leaves a lobby)
     * and plus just after: nothing until both are up. */
    CHECK_EQ(gdl_pad_setup_opens(&st, 1, 1, 0), 0);
    CHECK_EQ(gdl_pad_setup_opens(&st, 0, 0, 0), 0);
    CHECK_EQ(gdl_pad_setup_opens(&st, 1, 0, 1), 0);
    CHECK_EQ(gdl_pad_setup_opens(&st, 1, 0, 0), 0);
    CHECK_EQ(gdl_pad_setup_opens(&st, 1, 1, 0), 0);
    CHECK_EQ(gdl_pad_setup_opens(&st, 0, 0, 0), 0);
    /* Then as before. */
    CHECK_EQ(gdl_pad_setup_opens(&st, 1, 1, 0), 1);
}

static void env_run(void)
{
    XINPUT_STATE s;
    HANDLE h;
    DWORD ins, rem;

    XInitDevices(0, NULL);
    CHECK_EQ(XGetDevices(XDEVICE_TYPE_GAMEPAD), 1);
    h = XInputOpen(XDEVICE_TYPE_GAMEPAD, 0, XDEVICE_NO_SLOT, NULL);
    CHECK(h != NULL);
    step_to(2);
    s = get(h, ERROR_SUCCESS);
    CHECK_EQ(s.Gamepad.wButtons, XINPUT_GAMEPAD_START);
    CHECK_EQ(s.Gamepad.bAnalogButtons[XINPUT_GAMEPAD_A], 255);
    CHECK_EQ(s.Gamepad.sThumbLX, -32768);
    CHECK_EQ(s.Gamepad.sThumbLY, 100);
    step_to(3);
    CHECK(XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &ins, &rem));
    CHECK_EQ(ins, 2);
    CHECK_EQ(rem, 0);
}

/* Button remapping (bindings.c, gdl_buttons.h) with GDL_PAD_SCRIPT_RAW=1,
 * so the script's lines are pad buttons, GDL_PAD2_BUTTONS="a=y" and
 * GDL_CONFIG naming a scratch settings file. */
static int contains(const char *path, const char *text)
{
    static char buf[16384];
    FILE *f = fopen(path, "rb");
    size_t n;

    if (!f)
        return 0;
    n = fread(buf, 1, sizeof buf - 1, f);
    fclose(f);
    buf[n] = 0;
    return strstr(buf, text) != NULL;
}

static void remap_run(void)
{
    static const char text[] = "0 0 NONE\n"
                               "0 1 NONE\n"
                               "2 0 A\n"  /* picks the row */
                               "4 0 NONE\n"
                               "6 0 B\n"  /* the new button for A */
                               "8 0 NONE\n"
                               "10 0 B\n" /* now gives A */
                               "12 0 A\n" /* and the old one gives B */
                               "14 0 NONE\n"
                               "14 1 Y\n"; /* player 2's own: Y gives A */
    const char *ini = gdl_config_path();
    XINPUT_STATE s;
    HANDLE h0, h1;
    char v[64], label[4];
    int i, r;

    CHECK(ini && *ini);
    remove(ini);
    CHECK_EQ(gdl_pad_script_load(text, "remap"), 0);
    CHECK_EQ(XGetDevices(XDEVICE_TYPE_GAMEPAD), 3);
    h0 = XInputOpen(XDEVICE_TYPE_GAMEPAD, 0, XDEVICE_NO_SLOT, NULL);
    h1 = XInputOpen(XDEVICE_TYPE_GAMEPAD, 1, XDEVICE_NO_SLOT, NULL);
    CHECK(h0 && h1);
    CHECK_EQ(gdl_buttons_rows(1), 16);
    CHECK(strcmp(gdl_buttons_row_label(0), "A") == 0);
    CHECK(strcmp(gdl_buttons_row_label(4), "Black") == 0);
    gdl_buttons_row_pad(1, 0, v, sizeof v);
    CHECK(strcmp(v, "Y") == 0);

    step_to(2);
    CHECK_EQ(get(h0, ERROR_SUCCESS).Gamepad.bAnalogButtons[XINPUT_GAMEPAD_A], 255);
    CHECK_EQ(gdl_buttons_capture(0, 0), 0);
    CHECK_EQ(gdl_buttons_capture_row(), 0);
    /* Waiting: the pad reads as nothing pressed. */
    CHECK_EQ(get(h0, ERROR_SUCCESS).Gamepad.bAnalogButtons[XINPUT_GAMEPAD_A], 0);
    CHECK_EQ(gdl_buttons_capture_poll(), GDL_CAPTURE_WAITING);
    gdl_buttons_row_pad(0, 0, v, sizeof v);
    CHECK(strcmp(v, "...") == 0);
    step_to(4);
    CHECK_EQ(gdl_buttons_capture_poll(), GDL_CAPTURE_WAITING);
    step_to(6);
    CHECK_EQ(gdl_buttons_capture_poll(), GDL_CAPTURE_WAITING);
    CHECK_EQ(get(h0, ERROR_SUCCESS).Gamepad.bAnalogButtons[XINPUT_GAMEPAD_B], 0);
    step_to(8);
    CHECK_EQ(gdl_buttons_capture_poll(), GDL_CAPTURE_BOUND);
    CHECK_EQ(gdl_buttons_capture_poll(), GDL_CAPTURE_IDLE);
    gdl_buttons_row_pad(0, 0, v, sizeof v);
    CHECK(strcmp(v, "B") == 0);
    gdl_buttons_row_pad(0, 1, v, sizeof v);
    CHECK(strcmp(v, "A") == 0);

    step_to(10);
    s = get(h0, ERROR_SUCCESS);
    CHECK_EQ(s.Gamepad.bAnalogButtons[XINPUT_GAMEPAD_A], 255);
    CHECK_EQ(s.Gamepad.bAnalogButtons[XINPUT_GAMEPAD_B], 0);
    step_to(12);
    s = get(h0, ERROR_SUCCESS);
    CHECK_EQ(s.Gamepad.bAnalogButtons[XINPUT_GAMEPAD_A], 0);
    CHECK_EQ(s.Gamepad.bAnalogButtons[XINPUT_GAMEPAD_B], 255);
    step_to(14);
    s = get(h1, ERROR_SUCCESS);
    CHECK_EQ(s.Gamepad.bAnalogButtons[XINPUT_GAMEPAD_A], 255);
    CHECK_EQ(s.Gamepad.bAnalogButtons[XINPUT_GAMEPAD_Y], 255); /* Y kept its own */

    /* The prompts: player 1's A picture shows the B button, B's the A;
     * player 2's A shows Y. */
    gdl_buttons_set_prompt_player(0);
    CHECK_EQ(gdl_buttons_face_shows(0, label), 1);
    CHECK_EQ(gdl_buttons_face_shows(1, label), 0);
    CHECK_EQ(gdl_buttons_face_shows(2, label), -1);
    gdl_buttons_set_prompt_player(1);
    CHECK_EQ(gdl_buttons_face_shows(0, label), 3);
    gdl_buttons_set_prompt_player(0);

    /* Saved as player1's own; nothing more to save after. */
    CHECK_EQ(gdl_buttons_save(0), 1);
    CHECK(contains(ini, "player1 = a=b; b=a; x=x; y=y; black=rightshoulder"));
    CHECK(contains(ini, "lt=lefttrigger"));
    CHECK_EQ(gdl_buttons_save(0), 0);
    /* Read back. */
    gdl_bind_reload();
    gdl_buttons_row_pad(0, 0, v, sizeof v);
    CHECK(strcmp(v, "B") == 0);
    /* Reset: the shared buttons again, and an empty player1. */
    gdl_buttons_reset(0);
    gdl_buttons_row_pad(0, 0, v, sizeof v);
    CHECK(strcmp(v, "A") == 0);
    CHECK_EQ(gdl_buttons_save(0), 1);
    CHECK(contains(ini, "player1 = \n") || contains(ini, "player1 = \r\n"));

    /* Nothing pressed for 5 seconds: unchanged. */
    step_to(16);
    CHECK_EQ(gdl_pad_script_load("0 0 NONE\n0 1 NONE\n", "remap2"), 0);
    CHECK_EQ(gdl_buttons_capture(1, 2), 0);
    for (i = 0, r = GDL_CAPTURE_WAITING; i < 400 && r == GDL_CAPTURE_WAITING; i++) {
        gdl_clock_advance_frame();
        r = gdl_buttons_capture_poll();
    }
    CHECK_EQ(r, GDL_CAPTURE_CANCELLED);
    gdl_buttons_row_pad(1, 2, v, sizeof v);
    CHECK(strcmp(v, "X") == 0);
    /* No row past the end; the stick rows are the keyboard's. */
    CHECK_EQ(gdl_buttons_capture(1, 16), -1);
    CHECK_EQ(gdl_buttons_capture(0, 24), -1);
    XInputClose(h0);
    XInputClose(h1);
}

int main(int argc, char **argv)
{
    XINPUT_STATE s;
    XINPUT_CAPABILITIES caps;
    XINPUT_FEEDBACK fb;
    HANDLE h0, h1;
    DWORD ins, rem;
    WORD l, r;

#if GDL_PTR32
    GDL_STATIC_ASSERT(offsetof(XINPUT_FEEDBACK, Rumble) == 0x42, "rumble offset");
    GDL_STATIC_ASSERT(offsetof(XINPUT_CAPABILITIES, In) == 2, "caps offset");
#endif
    gdl_config_load(); /* GDL_HEADLESS=1: no real pads */
    gdl_clock_init(1);
    bindings();
    system_back();
    setup_combo();
    if (argc > 1 && strcmp(argv[1], "env") == 0) {
        env_run();
        return check_result("xapi_pad_env");
    }
    if (argc > 1 && strcmp(argv[1], "remap") == 0) {
        remap_run();
        return check_result("xapi_pad_remap");
    }

    /* Bad scripts are refused. */
    CHECK_EQ(gdl_pad_script_load("x 0 A\n", "bad1"), -1);
    CHECK_EQ(gdl_pad_script_load("0 4 A\n", "bad2"), -1);
    CHECK_EQ(gdl_pad_script_load("0 0 JUMP\n", "bad3"), -1);
    CHECK_EQ(gdl_pad_script_load("0 0 A=300\n", "bad4"), -1);
    CHECK_EQ(gdl_pad_script_load(script_text, "test"), 0);

    XInitDevices(0, NULL);
    CHECK_EQ(XGetDevices(XDEVICE_TYPE_GAMEPAD), 1);
    CHECK(XInputOpen(XDEVICE_TYPE_GAMEPAD, 1, XDEVICE_NO_SLOT, NULL) == NULL);
    CHECK_EQ(GetLastError(), ERROR_DEVICE_NOT_CONNECTED);
    h0 = XInputOpen(XDEVICE_TYPE_GAMEPAD, 0, XDEVICE_NO_SLOT, NULL);
    CHECK(h0 != NULL);
    CHECK_EQ(XInputGetCapabilities(h0, &caps), ERROR_SUCCESS);
    CHECK_EQ(caps.SubType, XINPUT_DEVSUBTYPE_GC_GAMEPAD);

    /* Frame 0 and 1: released; the packet number holds while nothing
     * changes. */
    s = get(h0, ERROR_SUCCESS);
    CHECK_EQ(s.dwPacketNumber, 1);
    CHECK_EQ(s.Gamepad.wButtons, 0);
    CHECK_EQ(s.Gamepad.bAnalogButtons[0], 0);
    CHECK_EQ(s.Gamepad.sThumbLX, 0);
    step_to(1);
    CHECK(!XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &ins, &rem));
    CHECK_EQ(get(h0, ERROR_SUCCESS).dwPacketNumber, 1);

    step_to(2);
    s = get(h0, ERROR_SUCCESS);
    CHECK_EQ(s.dwPacketNumber, 2);
    CHECK_EQ(s.Gamepad.wButtons, XINPUT_GAMEPAD_START);
    CHECK_EQ(s.Gamepad.bAnalogButtons[XINPUT_GAMEPAD_A], 255);
    CHECK_EQ(s.Gamepad.bAnalogButtons[XINPUT_GAMEPAD_B], 0);
    CHECK_EQ(s.Gamepad.sThumbLX, -32768);
    CHECK_EQ(s.Gamepad.sThumbLY, 100);

    step_to(3);
    s = get(h0, ERROR_SUCCESS);
    CHECK_EQ(s.dwPacketNumber, 3);
    CHECK_EQ(s.Gamepad.wButtons, 0);
    CHECK_EQ(s.Gamepad.bAnalogButtons[XINPUT_GAMEPAD_A], 128);
    CHECK_EQ(s.Gamepad.bAnalogButtons[XINPUT_GAMEPAD_RIGHT_TRIGGER], 200);
    CHECK_EQ(s.Gamepad.sThumbLX, 0);
    CHECK_EQ(s.Gamepad.sThumbRY, -5);
    step_to(4);
    CHECK_EQ(get(h0, ERROR_SUCCESS).dwPacketNumber, 3);

    /* Frame 5: port 1 arrives. */
    step_to(5);
    CHECK(XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &ins, &rem));
    CHECK_EQ(ins, 2);
    CHECK_EQ(rem, 0);
    h1 = XInputOpen(XDEVICE_TYPE_GAMEPAD, 1, XDEVICE_NO_SLOT, NULL);
    CHECK(h1 != NULL && h1 != h0);
    CHECK_EQ(get(h1, ERROR_SUCCESS).Gamepad.bAnalogButtons[XINPUT_GAMEPAD_B], 255);

    /* Rumble completes at once. */
    memset(&fb, 0, sizeof(fb));
    fb.Header.dwStatus = ERROR_IO_PENDING;
    fb.Rumble.wLeftMotorSpeed = 0x1234;
    fb.Rumble.wRightMotorSpeed = 0xFEDC;
    CHECK_EQ(XInputSetState(h1, &fb), ERROR_SUCCESS);
    CHECK_EQ(fb.Header.dwStatus, ERROR_SUCCESS);
    gdl_pad_rumble(1, &l, &r);
    CHECK_EQ(l, 0x1234);
    CHECK_EQ(r, 0xFEDC);

    /* Frame 7: port 0 pulled; its handle stops working. */
    step_to(7);
    get(h0, ERROR_DEVICE_NOT_CONNECTED);
    CHECK(XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &ins, &rem));
    CHECK_EQ(ins, 0);
    CHECK_EQ(rem, 1);
    XInputClose(h0);

    /* Frame 9: back, holding up. */
    step_to(9);
    CHECK(XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &ins, &rem));
    CHECK_EQ(ins, 1);
    CHECK_EQ(rem, 0);
    h0 = XInputOpen(XDEVICE_TYPE_GAMEPAD, 0, XDEVICE_NO_SLOT, NULL);
    CHECK_EQ(get(h0, ERROR_SUCCESS).Gamepad.wButtons, XINPUT_GAMEPAD_DPAD_UP);

    /* Frames 11 and 12: port 1 pulled and replugged between two polls,
     * which reads as both a removal and an insertion. */
    step_to(10);
    CHECK(!XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &ins, &rem));
    step_to(13);
    CHECK(XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &ins, &rem));
    CHECK_EQ(ins, 2);
    CHECK_EQ(rem, 2);
    CHECK_EQ(XGetDevices(XDEVICE_TYPE_GAMEPAD), 3);
    get(h1, ERROR_DEVICE_NOT_CONNECTED); /* opened on the old connection */
    XInputClose(h1);
    h1 = XInputOpen(XDEVICE_TYPE_GAMEPAD, 1, XDEVICE_NO_SLOT, NULL);
    s = get(h1, ERROR_SUCCESS);
    CHECK_EQ(s.Gamepad.bAnalogButtons[XINPUT_GAMEPAD_BLACK], 255);
    CHECK_EQ(s.Gamepad.bAnalogButtons[XINPUT_GAMEPAD_WHITE], 255);
    CHECK_EQ(s.Gamepad.bAnalogButtons[XINPUT_GAMEPAD_LEFT_TRIGGER], 255);
    CHECK_EQ(s.Gamepad.sThumbRX, 32767);
    return check_result("xapi_pad");
}
