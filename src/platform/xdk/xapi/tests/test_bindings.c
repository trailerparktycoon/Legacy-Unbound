/* bindings: a player's own buttons and keys (bindings.c, gdl_buttons.h,
 * docs/pc-settings.md "Buttons"), checked by what a press then gives the
 * game: remaps made as the Buttons page makes them, kept in gdl.ini and read
 * back, names typed into gdl.ini by hand, the words and pictures shown for
 * them, and that no run of remaps leaves a control with nothing to press.
 *
 * bindings.c is included, over a pretend pad for each player, a pretend
 * keyboard and a pretend clock; its log lines come here too. The settings
 * are the real ones (config.c), on a gdl.ini in a temporary folder. The
 * path from a plugged-in pad is test_pad_slots.c's. */
#include "gdl_button_words.h"
#include "gdl_buttons.h"
#include "gdl_net.h"
#include "gdl_pad_layout.h"
#include "gdl_platform.h"
#include "xdk/xapi.h"

#include <SDL.h>
#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "check.h"
#include "testfs.h"

static GdlPhys pads[4];
static int plugged[4] = {1, 1, 1, 1};
static uint8_t board[SDL_NUM_SCANCODES];
static uint64_t now;
static int in_session;
static char said[8192]; /* what bindings.c wrote to the log */

static int test_net_active(void)
{
    return in_session;
}

static int test_pad_phys(int port, GdlPhys *ph)
{
    *ph = pads[port];
    return plugged[port];
}

static const uint8_t *test_pad_keys(int *nkeys)
{
    *nkeys = SDL_NUM_SCANCODES;
    return board;
}

static uint64_t test_clock_frame(void)
{
    return now;
}

static int test_log(FILE *f, const char *fmt, ...)
{
    size_t n = strlen(said);
    va_list ap;
    int r;

    (void)f;
    va_start(ap, fmt);
    r = vsnprintf(said + n, sizeof said - n, fmt, ap);
    va_end(ap);
    return r;
}

#define gdl_net_active test_net_active
#define gdl_pad_phys test_pad_phys
#define gdl_pad_keys test_pad_keys
#define gdl_clock_frame test_clock_frame
#undef fprintf
#define fprintf test_log
#include "../bindings.c"
#undef fprintf

/* button_glyphs.c, as gl_d3d.c and the Buttons page call it. */
void gdl_button_glyphs_set(int on);
void gdl_button_glyph_keep(int face, const uint32_t *decoded);
uint32_t gdl_button_glyph_sig(int face);
int gdl_button_glyph_swapped(int face);
const uint32_t *gdl_button_glyph_pixels(int xbox_face);
int gdl_button_glyph_face_by_colour(const uint32_t *px);
int gdl_button_letter_hit(char c, float x, float y, float half);

/* The page's rows, and the bits of held(). */
enum {
    R_A, R_B, R_X, R_Y, R_BLACK, R_WHITE, R_LT, R_RT, R_START, R_BACK, R_LS, R_RS, R_UP, R_DOWN, R_LEFT, R_RIGHT,
    R_LUP, R_LDOWN, R_LLEFT, R_LRIGHT, R_RUP, R_RDOWN, R_RLEFT, R_RRIGHT, ROWS
};
#define PAD_ROWS 16
#define BIT(row) (1u << (row))
#define ALL_PAD (BIT(PAD_ROWS) - 1)
#define ALL_KEYS (BIT(ROWS) - 1)

/* Everything on a pad that can be pressed: SDL's buttons but the Guide,
 * and the triggers. */
#define INPUTS (SDL_CONTROLLER_BUTTON_MAX + 2)
static int input_axis(int i)
{
    return i >= SDL_CONTROLLER_BUTTON_MAX;
}
static int input_id(int i)
{
    return input_axis(i) ? SDL_CONTROLLER_AXIS_TRIGGERLEFT + i - SDL_CONTROLLER_BUTTON_MAX : i;
}

/* The controls a state holds, a bit per row. */
static unsigned held(const GdlPadState *st)
{
    static const uint16_t bits[8] = {XINPUT_GAMEPAD_START,      XINPUT_GAMEPAD_BACK,       XINPUT_GAMEPAD_LEFT_THUMB,
                                     XINPUT_GAMEPAD_RIGHT_THUMB, XINPUT_GAMEPAD_DPAD_UP,   XINPUT_GAMEPAD_DPAD_DOWN,
                                     XINPUT_GAMEPAD_DPAD_LEFT,  XINPUT_GAMEPAD_DPAD_RIGHT};
    unsigned m = 0;
    int i;

    for (i = 0; i < 8; i++) {
        if (st->analog[i])
            m |= BIT(i);
        if (st->buttons & bits[i])
            m |= BIT(8 + i);
    }
    m |= st->ly > 0 ? BIT(R_LUP) : st->ly < 0 ? BIT(R_LDOWN) : 0;
    m |= st->lx < 0 ? BIT(R_LLEFT) : st->lx > 0 ? BIT(R_LRIGHT) : 0;
    m |= st->ry > 0 ? BIT(R_RUP) : st->ry < 0 ? BIT(R_RDOWN) : 0;
    m |= st->rx < 0 ? BIT(R_RLEFT) : st->rx > 0 ? BIT(R_RRIGHT) : 0;
    return m;
}

/* What one button of a player's pad gives the game. */
static unsigned pad_gives(int player, int axis, int id)
{
    GdlPhys ph;
    GdlPadState st;

    memset(&ph, 0, sizeof ph);
    memset(&st, 0, sizeof st);
    if (axis)
        ph.axis[id] = 255;
    else
        ph.button[id] = 255;
    gdl_bind_pad(player, &ph, &st);
    return held(&st);
}

/* What one key gives player 1; with Alt held too when alt is 1. */
static unsigned key_gives_alt(int sc, int alt)
{
    static uint8_t k[SDL_NUM_SCANCODES];
    GdlPadState st;

    memset(&st, 0, sizeof st);
    k[sc] = 1;
    gdl_bind_keys(k, SDL_NUM_SCANCODES, alt, &st);
    k[sc] = 0;
    return held(&st);
}

static unsigned key_gives(int sc)
{
    return key_gives_alt(sc, 0);
}

/* The game started on a gdl.ini holding `text`, or on the one the last
 * test left (NULL). */
static char ini[GDL_PATH_MAX + 16];

static void start(const char *text)
{
    if (text)
        test_write(ini, text, strlen(text));
    said[0] = 0;
    gdl_config_load();
    gdl_bind_reload();
}

static int next_frame(void)
{
    now++;
    return gdl_buttons_capture_poll();
}

/* One control changed as on the page: its row picked with everything let
 * go, the new button down, and up. Returns how that ended. */
static int remap(int player, int row, int axis, int id)
{
    uint8_t *in = axis ? &pads[player].axis[id] : &pads[player].button[id];

    CHECK_EQ(gdl_buttons_capture(player, row), 0);
    CHECK_EQ(next_frame(), GDL_CAPTURE_WAITING);
    *in = 255;
    CHECK_EQ(next_frame(), GDL_CAPTURE_WAITING);
    *in = 0;
    return next_frame();
}

static int remap_key(int row, int sc)
{
    CHECK_EQ(gdl_buttons_capture(0, row), 0);
    CHECK_EQ(next_frame(), GDL_CAPTURE_WAITING);
    board[sc] = 1;
    CHECK_EQ(next_frame(), GDL_CAPTURE_WAITING);
    board[sc] = 0;
    return next_frame();
}

static const char *shown(int player, int row)
{
    static char v[64];
    gdl_buttons_row_pad(player, row, v, sizeof v);
    return v;
}

static const char *shown_key(int player, int row)
{
    static char v[64];
    gdl_buttons_row_keys(player, row, v, sizeof v);
    return v;
}

#define CHECK_STR(got, want)                                                                                 \
    do {                                                                                                     \
        const char *check_g_ = (got);                                                                        \
        if (strcmp(check_g_, (want)) != 0) {                                                                 \
            fprintf(stderr, "%s:%d: %s is \"%s\", not \"%s\"\n", __FILE__, __LINE__, #got, check_g_, (want)); \
            check_failures++;                                                                                \
        }                                                                                                    \
    } while (0)

/* Remapping on the page -------------------------------------------------- */

static void page(void)
{
    int i;

    start("");
    /* A trigger for a button, which gets the button's old one: nothing is
     * lost, and only this player's change. */
    CHECK_EQ(remap(1, R_A, 1, SDL_CONTROLLER_AXIS_TRIGGERRIGHT), GDL_CAPTURE_BOUND);
    CHECK_EQ(pad_gives(1, 1, SDL_CONTROLLER_AXIS_TRIGGERRIGHT), BIT(R_A));
    CHECK_EQ(pad_gives(1, 0, SDL_CONTROLLER_BUTTON_A), BIT(R_RT));
    CHECK_STR(shown(1, R_A), "R trigger");
    CHECK_STR(shown(1, R_RT), "A");
    CHECK_EQ(pad_gives(0, 0, SDL_CONTROLLER_BUTTON_A), BIT(R_A));
    CHECK_EQ(pad_gives(2, 0, SDL_CONTROLLER_BUTTON_A), BIT(R_A));
    /* The button it already has: as it was. */
    CHECK_EQ(remap(1, R_A, 1, SDL_CONTROLLER_AXIS_TRIGGERRIGHT), GDL_CAPTURE_BOUND);
    CHECK_EQ(pad_gives(1, 1, SDL_CONTROLLER_AXIS_TRIGGERRIGHT), BIT(R_A));
    CHECK_EQ(pad_gives(1, 0, SDL_CONTROLLER_BUTTON_A), BIT(R_RT));

    /* The Guide button is the system's: still waiting for another. */
    CHECK_EQ(gdl_buttons_capture(1, R_X), 0);
    CHECK_EQ(next_frame(), GDL_CAPTURE_WAITING);
    pads[1].button[SDL_CONTROLLER_BUTTON_GUIDE] = 255;
    for (i = 0; i < 3; i++)
        CHECK_EQ(next_frame(), GDL_CAPTURE_WAITING);
    pads[1].button[SDL_CONTROLLER_BUTTON_GUIDE] = 0;
    CHECK_EQ(gdl_buttons_capture_row(), R_X);
    /* Player 2's menu waits: only their pad reads as nothing, and player
     * 1's keyboard and pad don't choose for them. */
    CHECK(gdl_bind_holding(1));
    CHECK(!gdl_bind_holding(0) && !gdl_bind_holding(2) && !gdl_bind_holding(3));
    board[SDL_SCANCODE_SPACE] = 1;
    pads[0].button[SDL_CONTROLLER_BUTTON_Y] = 255;
    CHECK_EQ(next_frame(), GDL_CAPTURE_WAITING);
    CHECK_EQ(next_frame(), GDL_CAPTURE_WAITING);
    board[SDL_SCANCODE_SPACE] = 0;
    pads[0].button[SDL_CONTROLLER_BUTTON_Y] = 0;
    /* Leaving the page meanwhile: their pad plays again, and nothing has
     * changed, also for a press that comes after. */
    gdl_buttons_capture_stop();
    CHECK(!gdl_bind_holding(1));
    CHECK_EQ(gdl_buttons_capture_row(), -1);
    pads[1].button[SDL_CONTROLLER_BUTTON_B] = 255;
    CHECK_EQ(next_frame(), GDL_CAPTURE_IDLE);
    pads[1].button[SDL_CONTROLLER_BUTTON_B] = 0;
    CHECK_EQ(pad_gives(1, 0, SDL_CONTROLLER_BUTTON_X), BIT(R_X));
    CHECK_EQ(pad_gives(1, 0, SDL_CONTROLLER_BUTTON_B), BIT(R_B));
    CHECK_EQ(key_gives(SDL_SCANCODE_SPACE), 0);

    /* The press that picked the row isn't the new button, however long it
     * is held; held for good, the wait gives up and nothing changes. */
    pads[2].button[SDL_CONTROLLER_BUTTON_A] = 255;
    CHECK_EQ(gdl_buttons_capture(2, R_B), 0);
    for (i = 0; i < 100; i++)
        CHECK_EQ(next_frame(), GDL_CAPTURE_WAITING);
    for (i = 0; i < 100 && next_frame() == GDL_CAPTURE_WAITING; i++)
        ;
    CHECK(i < 100);
    pads[2].button[SDL_CONTROLLER_BUTTON_A] = 0;
    CHECK(!gdl_bind_holding(2));
    CHECK_EQ(pad_gives(2, 0, SDL_CONTROLLER_BUTTON_A), BIT(R_A));
    CHECK_EQ(pad_gives(2, 0, SDL_CONTROLLER_BUTTON_B), BIT(R_B));

    /* A control with two buttons gives up both; whoever had the new one
     * gets the first. */
    start("[controller]\nback = back, guide\n");
    CHECK_STR(shown(3, R_BACK), "Back, Guide");
    CHECK_EQ(remap(3, R_BACK, 0, SDL_CONTROLLER_BUTTON_Y), GDL_CAPTURE_BOUND);
    CHECK_EQ(pad_gives(3, 0, SDL_CONTROLLER_BUTTON_Y), BIT(R_BACK));
    CHECK_EQ(pad_gives(3, 0, SDL_CONTROLLER_BUTTON_BACK), BIT(R_Y));
    CHECK_EQ(pad_gives(3, 0, SDL_CONTROLLER_BUTTON_GUIDE), 0);

    /* Unplugged while it waits: nothing changes, and the pad that comes back
     * isn't held. */
    CHECK_EQ(gdl_buttons_capture(3, R_X), 0);
    CHECK_EQ(next_frame(), GDL_CAPTURE_WAITING);
    plugged[3] = 0;
    pads[3].button[SDL_CONTROLLER_BUTTON_B] = 255; /* what it held when it went */
    for (i = 0; i < 200 && next_frame() == GDL_CAPTURE_WAITING; i++)
        ;
    CHECK(i > 100 && i < 200);
    plugged[3] = 1;
    pads[3].button[SDL_CONTROLLER_BUTTON_B] = 0;
    CHECK(!gdl_bind_holding(3));
    CHECK_STR(shown(3, R_X), "X");

    /* In a LAN game nothing waits: it would happen on one console only. */
    in_session = 1;
    CHECK_EQ(gdl_buttons_capture(0, R_A), -1);
    CHECK(!gdl_bind_holding(0));
    in_session = 0;
}

/* Android's Back (the button, the gesture, or what many handhelds send along
 * with the pad's B, a moment before or after it: gdl_system_back.h) is never
 * the new key. The B it comes with is the new button. */
static void android_back(void)
{
    int late;

    for (late = 0; late < 2; late++) {
        start("");
        CHECK_EQ(gdl_buttons_capture(0, R_X), 0);
        CHECK_EQ(next_frame(), GDL_CAPTURE_WAITING);
        board[SDL_SCANCODE_AC_BACK] = !late;
        CHECK_EQ(next_frame(), GDL_CAPTURE_WAITING);
        pads[0].button[SDL_CONTROLLER_BUTTON_B] = 255;
        CHECK_EQ(next_frame(), GDL_CAPTURE_WAITING);
        board[SDL_SCANCODE_AC_BACK] = 1;
        CHECK_EQ(next_frame(), GDL_CAPTURE_WAITING);
        pads[0].button[SDL_CONTROLLER_BUTTON_B] = 0;
        CHECK_EQ(next_frame(), GDL_CAPTURE_BOUND);
        board[SDL_SCANCODE_AC_BACK] = 0;
        CHECK_EQ(pad_gives(0, 0, SDL_CONTROLLER_BUTTON_B), BIT(R_X));
        CHECK_STR(shown_key(0, R_X), "C");
        CHECK_EQ(key_gives(SDL_SCANCODE_AC_BACK), 0);
    }
    /* On its own it is no press at all. */
    CHECK_EQ(gdl_buttons_capture(0, R_A), 0);
    CHECK_EQ(next_frame(), GDL_CAPTURE_WAITING);
    board[SDL_SCANCODE_AC_BACK] = 1;
    now += CAPTURE_FRAMES;
    CHECK_EQ(next_frame(), GDL_CAPTURE_WAITING);
    CHECK_EQ(next_frame(), GDL_CAPTURE_CANCELLED);
    board[SDL_SCANCODE_AC_BACK] = 0;
    CHECK_STR(shown_key(0, R_A), "Z");
}

/* Player 1's keys on the page, on any keyboard. */
static void page_keys(void)
{
    int i;

    start("");
#ifdef __SWITCH__
    CHECK_EQ(gdl_buttons_rows(0), PAD_ROWS);
#else
    CHECK_EQ(gdl_buttons_rows(0), ROWS);
#endif
    /* Only the first player has keys. */
    CHECK_STR(shown_key(0, R_A), "Z");
    CHECK_STR(shown_key(1, R_A), "");
    /* The first of several, so the column fits the scroll. */
    CHECK_STR(shown_key(0, R_BACK), "Backspace");
    CHECK_STR(shown_key(0, R_LUP), "Up");
    /* While it waits. */
    CHECK_EQ(gdl_buttons_capture(0, R_LUP), 0);
    CHECK_STR(shown_key(0, R_LUP), "...");
    CHECK_STR(shown_key(0, R_LDOWN), "Down");
    gdl_buttons_capture_stop();
    CHECK_STR(shown_key(0, R_LUP), "Up");

    /* Moving on WASD: each key's old control gets the key given up. */
    CHECK_EQ(remap_key(R_LUP, SDL_SCANCODE_W), GDL_CAPTURE_BOUND);
    CHECK_EQ(remap_key(R_LLEFT, SDL_SCANCODE_A), GDL_CAPTURE_BOUND);
    CHECK_EQ(remap_key(R_LDOWN, SDL_SCANCODE_S), GDL_CAPTURE_BOUND);
    CHECK_EQ(remap_key(R_LRIGHT, SDL_SCANCODE_D), GDL_CAPTURE_BOUND);
    CHECK_EQ(key_gives(SDL_SCANCODE_W), BIT(R_LUP));
    CHECK_EQ(key_gives(SDL_SCANCODE_A), BIT(R_LLEFT));
    CHECK_EQ(key_gives(SDL_SCANCODE_S), BIT(R_LDOWN));
    CHECK_EQ(key_gives(SDL_SCANCODE_D), BIT(R_LRIGHT));
    CHECK_EQ(key_gives(SDL_SCANCODE_LEFT), BIT(R_WHITE)); /* A was White's */
    CHECK_EQ(key_gives(SDL_SCANCODE_DOWN), BIT(R_BLACK)); /* and S Black's */
    CHECK_EQ(key_gives(SDL_SCANCODE_UP), 0);
    /* The pad's buttons are as they were. */
    CHECK_EQ(pad_gives(0, 0, SDL_CONTROLLER_BUTTON_LEFTSHOULDER), BIT(R_WHITE));

    /* A stick's line takes a key only: the pad's sticks stay its sticks. */
    CHECK_EQ(gdl_buttons_capture(0, R_RUP), 0);
    CHECK_EQ(next_frame(), GDL_CAPTURE_WAITING);
    pads[0].button[SDL_CONTROLLER_BUTTON_X] = 255;
    CHECK_EQ(next_frame(), GDL_CAPTURE_WAITING);
    pads[0].button[SDL_CONTROLLER_BUTTON_X] = 0;
    CHECK_EQ(next_frame(), GDL_CAPTURE_WAITING);
    board[SDL_SCANCODE_KP_8] = 1;
    CHECK_EQ(next_frame(), GDL_CAPTURE_WAITING);
    board[SDL_SCANCODE_KP_8] = 0;
    CHECK_EQ(next_frame(), GDL_CAPTURE_BOUND);
    CHECK_EQ(key_gives(SDL_SCANCODE_KP_8), BIT(R_RUP));
    CHECK_EQ(pad_gives(0, 0, SDL_CONTROLLER_BUTTON_X), BIT(R_X));

    /* Whatever the key, what the page shows is in the game's font (letters,
     * digits, spaces and a few marks), so no line has a hole in it. A key
     * with other marks, or with no name, is shown by its number: the key
     * left of Z on a European keyboard has none. */
    for (i = 1; i < SDL_NUM_SCANCODES; i++) {
        static const char font[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789 /.,()";
        char name[64];
        key_name((SDL_Scancode)i, name, sizeof name);
        CHECK(name[0] && name[strspn(name, font)] == 0);
    }
    CHECK_EQ(remap_key(R_A, SDL_SCANCODE_LSHIFT), GDL_CAPTURE_BOUND);
    CHECK_STR(shown_key(0, R_A), "Left Shift");
    CHECK_EQ(remap_key(R_A, SDL_SCANCODE_MINUS), GDL_CAPTURE_BOUND);
    CHECK_STR(shown_key(0, R_A), "Key 45");
    CHECK_EQ(remap_key(R_A, SDL_SCANCODE_NONUSBACKSLASH), GDL_CAPTURE_BOUND);
    if (!*SDL_GetScancodeName(SDL_SCANCODE_NONUSBACKSLASH)) /* SDL 3 has one, under sdl2-compat */
        CHECK_STR(shown_key(0, R_A), "Key 100");
    CHECK_EQ(key_gives(SDL_SCANCODE_NONUSBACKSLASH), BIT(R_A));

    /* Reset: every key back, the second one of Back's too. */
    gdl_buttons_reset(0);
    CHECK_EQ(key_gives(SDL_SCANCODE_Z), BIT(R_A));
    CHECK_EQ(key_gives(SDL_SCANCODE_UP), BIT(R_LUP));
    CHECK_EQ(key_gives(SDL_SCANCODE_BACKSPACE), BIT(R_BACK));
    CHECK_EQ(key_gives(SDL_SCANCODE_ESCAPE), BIT(R_BACK));
    CHECK_EQ(key_gives(SDL_SCANCODE_W), 0);
}

/* gdl.ini as a person writes it ------------------------------------------- */

static void typed_keys(void)
{
    static uint8_t k[SDL_NUM_SCANCODES];
    GdlPadState st;

    start("[Keyboard]\n"
          "a =   left SHIFT ,kEYPAD 8,  Space  \n"
          "B=Space\n"        /* the same key as a */
          "x = Z, X, C, V, B\n" /* five */
          "y =\n"
          "start = Enter\n"   /* no such name: it is Return */
          "white = Left  Shift\n"
          "left_up = W, Up\n");
    /* Several, whatever the spaces around them and the case; a name keeps
     * the space inside it. */
    CHECK_EQ(key_gives(SDL_SCANCODE_LSHIFT), BIT(R_A));
    CHECK_EQ(key_gives(SDL_SCANCODE_KP_8), BIT(R_A));
    /* One key for two controls presses both. */
    CHECK_EQ(key_gives(SDL_SCANCODE_SPACE), BIT(R_A) | BIT(R_B));
    /* Up to four. */
    CHECK_EQ(key_gives(SDL_SCANCODE_Z), BIT(R_X));
    CHECK_EQ(key_gives(SDL_SCANCODE_V), BIT(R_X));
    CHECK_EQ(key_gives(SDL_SCANCODE_B), 0);
    CHECK_EQ(key_gives(SDL_SCANCODE_W), BIT(R_LUP));
    CHECK_EQ(key_gives(SDL_SCANCODE_UP), BIT(R_LUP));
    /* Left empty: no key, and shown as such; that isn't an error. */
    CHECK_STR(shown_key(0, R_Y), "None");
    CHECK(strstr(said, "] Y =") == NULL);
    /* A wrong name leaves its control unbound, with one line in the log
     * naming it, and the others as they are. */
    CHECK_STR(shown_key(0, R_START), "None");
    CHECK_EQ(key_gives(SDL_SCANCODE_RETURN), 0);
    CHECK(strstr(said, "START = Enter: entry 1") != NULL);
    CHECK(strstr(said, "WHITE = Left  Shift: entry 1") != NULL);
    said[0] = 0;
    CHECK_EQ(key_gives(SDL_SCANCODE_LSHIFT), BIT(R_A));
    CHECK_STR(said, "");
    /* Not said in the file: the default. */
    CHECK_EQ(key_gives(SDL_SCANCODE_Q), BIT(R_LT));

    /* Left and right together stand still, and a third key still counts. */
    k[SDL_SCANCODE_LEFT] = k[SDL_SCANCODE_RIGHT] = k[SDL_SCANCODE_W] = 1;
    memset(&st, 0, sizeof st);
    gdl_bind_keys(k, SDL_NUM_SCANCODES, 0, &st);
    CHECK_EQ(st.lx, 0);
    CHECK_EQ(st.ly, 32767);
    /* Two keys for one direction are one press, not a cancelled one. */
    k[SDL_SCANCODE_UP] = 1;
    memset(&st, 0, sizeof st);
    gdl_bind_keys(k, SDL_NUM_SCANCODES, 0, &st);
    CHECK_EQ(st.ly, 32767);

    /* Alt+Enter is the window's: it presses neither Start nor anything
     * else, but Start's other keys do, Alt held or not. */
    start("[keyboard]\nstart = Return, Keypad Enter, P\n");
    CHECK_EQ(key_gives(SDL_SCANCODE_RETURN), BIT(R_START));
    CHECK_EQ(key_gives_alt(SDL_SCANCODE_RETURN, 1), 0);
    CHECK_EQ(key_gives_alt(SDL_SCANCODE_KP_ENTER, 1), 0);
    CHECK_EQ(key_gives_alt(SDL_SCANCODE_P, 1), BIT(R_START));
}

static void typed_buttons(void)
{
    char text[1200], junk[300];
    size_t i;

    /* The shared buttons: a wrong one unbinds its control alone. */
    start("[controller]\n"
          "a = B , lefttrigger\n"
          "b = A\n"
          "x = square\n"
          "y =\n");
    CHECK_EQ(pad_gives(0, 0, SDL_CONTROLLER_BUTTON_B), BIT(R_A));
    CHECK_EQ(pad_gives(3, 1, SDL_CONTROLLER_AXIS_TRIGGERLEFT), BIT(R_A) | BIT(R_LT));
    CHECK_EQ(pad_gives(3, 0, SDL_CONTROLLER_BUTTON_A), BIT(R_B));
    CHECK_EQ(pad_gives(0, 0, SDL_CONTROLLER_BUTTON_X), 0);
    CHECK_STR(shown(0, R_X), "None");
    CHECK_STR(shown(0, R_Y), "None");
    CHECK(strstr(said, "X = square") != NULL);
    CHECK(strstr(said, "Y =") == NULL);

    /* A player's own pairs: the good ones hold whatever is between them.
     * An unknown control, an unknown button, no name, no pair at all and a
     * line far too long are each left out, and that control keeps the
     * shared buttons. */
    for (i = 0; i < sizeof junk - 1; i++)
        junk[i] = "qq,"[i % 3];
    junk[sizeof junk - 1] = 0;
    snprintf(text, sizeof text,
             "[controller]\nx = y\n"
             "Player2 = A = b; jump=a; x=square;; y; =a; b=a,%s; %s=b;lt=;  BACK  = start , back\n",
             junk, junk);
    start(text);
    CHECK_EQ(pad_gives(1, 0, SDL_CONTROLLER_BUTTON_B), BIT(R_A) | BIT(R_B));
    CHECK_EQ(pad_gives(1, 0, SDL_CONTROLLER_BUTTON_START), BIT(R_START) | BIT(R_BACK));
    CHECK_EQ(pad_gives(1, 0, SDL_CONTROLLER_BUTTON_BACK), BIT(R_BACK));
    CHECK_EQ(pad_gives(1, 1, SDL_CONTROLLER_AXIS_TRIGGERLEFT), 0); /* lt= : unbound on purpose */
    CHECK_EQ(pad_gives(1, 0, SDL_CONTROLLER_BUTTON_Y), BIT(R_X) | BIT(R_Y)); /* the shared x = y */
    CHECK_EQ(pad_gives(1, 0, SDL_CONTROLLER_BUTTON_A), 0);
    CHECK(strstr(said, "player2: 'jump=a'") != NULL);
    CHECK(strstr(said, "player2: 'x=square'") != NULL);
    /* The other players have the shared ones. */
    CHECK_EQ(pad_gives(0, 0, SDL_CONTROLLER_BUTTON_B), BIT(R_B));
    CHECK_EQ(pad_gives(2, 1, SDL_CONTROLLER_AXIS_TRIGGERLEFT), BIT(R_LT));
}

/* Kept in gdl.ini ---------------------------------------------------------- */

static unsigned seed = 1;

static int pick(int n)
{
    seed = seed * 1103515245u + 12345u;
    return (int)((seed >> 16) % (unsigned)n);
}

static int pick_input(void)
{
    int i;

    do
        i = pick(INPUTS);
    while (i == SDL_CONTROLLER_BUTTON_GUIDE);
    return i;
}

/* Every player changes buttons, and player 1 keys, at random; each is saved
 * and the game started again: every press gives what it did. */
static void kept(void)
{
    unsigned pad_before[4][INPUTS], key_before[SDL_NUM_SCANCODES];
    int p, i, sc, first;

    start("");
    CHECK_EQ(gdl_buttons_save(0), 0); /* nothing changed: nothing to write */
    for (p = 0; p < 4; p++)
        for (i = 0; i < 6; i++) {
            int in = pick_input();
            CHECK_EQ(remap(p, pick(PAD_ROWS), input_axis(in), input_id(in)), GDL_CAPTURE_BOUND);
        }
    CHECK_EQ(remap_key(R_LUP, SDL_SCANCODE_W), GDL_CAPTURE_BOUND);
    CHECK_EQ(remap_key(R_RT, SDL_SCANCODE_RCTRL), GDL_CAPTURE_BOUND);
    for (p = 0; p < 4; p++) {
        for (i = 0; i < INPUTS; i++)
            pad_before[p][i] = pad_gives(p, input_axis(i), input_id(i));
        CHECK_EQ(gdl_buttons_save(p), 1);
        CHECK_EQ(gdl_buttons_save(p), 0);
    }
    for (sc = 1; sc < SDL_NUM_SCANCODES; sc++)
        key_before[sc] = key_gives(sc);
    start(NULL);
    for (p = 0; p < 4; p++)
        for (i = 0; i < INPUTS; i++)
            CHECK_EQ(pad_gives(p, input_axis(i), input_id(i)), pad_before[p][i]);
    for (sc = 1; sc < SDL_NUM_SCANCODES; sc++)
        CHECK_EQ(key_gives(sc), key_before[sc]);
    CHECK_STR(said, "");

    /* Player 3's Reset is player 3's: the rest keep theirs, now and after
     * the next start. */
    gdl_buttons_reset(2);
    CHECK_EQ(gdl_buttons_save(2), 1);
    start(NULL);
    for (i = 0; i < INPUTS; i++) {
        CHECK_EQ(pad_gives(1, input_axis(i), input_id(i)), pad_before[1][i]);
        CHECK_EQ(pad_gives(3, input_axis(i), input_id(i)), pad_before[3][i]);
    }
    CHECK_EQ(pad_gives(2, 0, SDL_CONTROLLER_BUTTON_A), BIT(R_A));
    CHECK_EQ(pad_gives(2, 1, SDL_CONTROLLER_AXIS_TRIGGERLEFT), BIT(R_LT));
    CHECK_EQ(key_gives(SDL_SCANCODE_W), BIT(R_LUP));
    /* A player's empty control stays empty, not the shared one. */
    start("[controller]\nplayer4 = ls=; a=b; b=a\n");
    CHECK_EQ(remap(3, R_X, 0, SDL_CONTROLLER_BUTTON_Y), GDL_CAPTURE_BOUND);
    CHECK_EQ(gdl_buttons_save(3), 1);
    start(NULL);
    CHECK_EQ(pad_gives(3, 0, SDL_CONTROLLER_BUTTON_LEFTSTICK), 0);
    CHECK_EQ(pad_gives(3, 0, SDL_CONTROLLER_BUTTON_Y), BIT(R_X));
    CHECK_EQ(pad_gives(3, 0, SDL_CONTROLLER_BUTTON_A), BIT(R_B));

    /* Reset gives an emptied control its button back, and one with fewer than
     * the shared ones all of them, before any restart. */
    start("[controller]\nstart = start, guide\nplayer2 = ls=; a=; start=x\n");
    CHECK_EQ(pad_gives(1, 0, SDL_CONTROLLER_BUTTON_A), 0);
    gdl_buttons_reset(1);
    CHECK_EQ(pad_gives(1, 0, SDL_CONTROLLER_BUTTON_A), BIT(R_A));
    CHECK_EQ(pad_gives(1, 0, SDL_CONTROLLER_BUTTON_LEFTSTICK), BIT(R_LS));
    CHECK_EQ(pad_gives(1, 0, SDL_CONTROLLER_BUTTON_GUIDE), BIT(R_START));
    CHECK_EQ(pad_gives(1, 0, SDL_CONTROLLER_BUTTON_X), BIT(R_X));

    /* The launcher's Controller tab sets the shared buttons. A player with
     * their own keeps those, until Reset, and the others follow. */
    start("");
    CHECK_EQ(remap(1, R_X, 0, SDL_CONTROLLER_BUTTON_Y), GDL_CAPTURE_BOUND);
    CHECK_EQ(gdl_buttons_save(1), 1);
    CHECK_EQ(gdl_setting_save("GDL_BUTTON_A", "b"), 0);
    CHECK_EQ(gdl_setting_save("GDL_BUTTON_B", "a"), 0);
    start(NULL);
    CHECK_EQ(pad_gives(0, 0, SDL_CONTROLLER_BUTTON_B), BIT(R_A));
    CHECK_EQ(pad_gives(1, 0, SDL_CONTROLLER_BUTTON_A), BIT(R_A));
    CHECK_EQ(pad_gives(1, 0, SDL_CONTROLLER_BUTTON_Y), BIT(R_X));
    gdl_buttons_reset(1);
    CHECK_EQ(gdl_buttons_save(1), 1);
    start(NULL);
    CHECK_EQ(pad_gives(1, 0, SDL_CONTROLLER_BUTTON_B), BIT(R_A));
    CHECK_EQ(pad_gives(1, 0, SDL_CONTROLLER_BUTTON_Y), BIT(R_Y));

    /* Every key SDL has a name for that a list can hold, not only letters. */
    for (first = 1; first < SDL_NUM_SCANCODES; first += ROWS) {
        start("");
        for (sc = first; sc < first + ROWS && sc < SDL_NUM_SCANCODES; sc++) {
            const char *name = SDL_GetScancodeName((SDL_Scancode)sc);
            if (sc != SDL_SCANCODE_AC_BACK && *name && !strchr(name, ',') &&
                (int)SDL_GetScancodeFromName(name) == sc)
                CHECK_EQ(remap_key(sc - first, sc), GDL_CAPTURE_BOUND);
        }
        for (sc = first; sc < first + ROWS && sc < SDL_NUM_SCANCODES; sc++)
            key_before[sc] = key_gives(sc);
        gdl_buttons_save(0);
        start(NULL);
        for (sc = first; sc < first + ROWS && sc < SDL_NUM_SCANCODES; sc++)
            CHECK_EQ(key_gives(sc), key_before[sc]);
    }
}

/* A key SDL has no name for (the one left of Z on most of Europe's keyboards,
 * some of Japan's and Brazil's), or whose name reads back as another or as
 * none (the comma, a second Return key), is still that key after a restart. */
static void any_key_kept(void)
{
    int sc, first, codes[4];

    for (first = 1; first < SDL_NUM_SCANCODES; first += ROWS) {
        start("");
        for (sc = first; sc < first + ROWS && sc < SDL_NUM_SCANCODES; sc++)
            if (sc != SDL_SCANCODE_AC_BACK)
                CHECK_EQ(remap_key(sc - first, sc), GDL_CAPTURE_BOUND);
        CHECK_EQ(gdl_buttons_save(0), 1);
        start(NULL);
        for (sc = first; sc < first + ROWS && sc < SDL_NUM_SCANCODES; sc++)
            CHECK_EQ(key_gives(sc), sc == SDL_SCANCODE_AC_BACK ? 0 : BIT(sc - first));
        CHECK_STR(said, "");
    }
    /* By number in the file, as the page shows it, and among others. */
    start("[keyboard]\nx = key 100, C\ny = Key 54\n");
    CHECK_EQ(key_gives(SDL_SCANCODE_NONUSBACKSLASH), BIT(R_X));
    CHECK_EQ(key_gives(SDL_SCANCODE_C), BIT(R_X));
    CHECK_EQ(key_gives(SDL_SCANCODE_COMMA), BIT(R_Y));
    CHECK_EQ(gdl_pad_parse_keys("Key 0", codes, 4), -1);
    CHECK_EQ(gdl_pad_parse_keys("Key 512", codes, 4), -1);
    CHECK_EQ(gdl_pad_parse_keys("Z, Key", codes, 4), -2);
    CHECK_EQ(gdl_pad_parse_keys("Key 5x", codes, 4), -1);
    CHECK_EQ(gdl_pad_parse_keys("Key -100", codes, 4), -1);
    /* A comma alone is the comma: the page wrote it so before, and the
     * launcher does. */
    start("[keyboard]\ny = ,\nb =\n");
    CHECK_EQ(key_gives(SDL_SCANCODE_COMMA), BIT(R_Y));
    CHECK_STR(shown_key(0, R_B), "None");
}

/* Nobody locked out --------------------------------------------------------- */

/* From the buttons a new gdl.ini has, whatever is changed on the page and in
 * whatever order, every control keeps a button (and for player 1 a key), so
 * Start, A, B and Back always work from something, and no button does two
 * things. Reset then gives back every default. */
static void never_locked_out(void)
{
    int step, i, r;

    start("");
    for (step = 0; step < 1500; step++) {
        unsigned given = 0;
        int in = pick_input(), row = pick(PAD_ROWS);
        CHECK_EQ(remap(1, row, input_axis(in), input_id(in)), GDL_CAPTURE_BOUND);
        CHECK_EQ(pad_gives(1, input_axis(in), input_id(in)), BIT(row));
        for (i = 0; i < INPUTS; i++) {
            unsigned g = pad_gives(1, input_axis(i), input_id(i));
            CHECK_EQ(g & (g - 1), 0);
            given |= g;
        }
        CHECK_EQ(given, ALL_PAD);
        if (check_failures)
            break; /* one is enough to read */
    }
    for (step = 0; step < 300; step++) {
        unsigned given = 0;
        int sc = 1 + pick(SDL_SCANCODE_AC_BACK - 1), row = pick(ROWS); /* Back itself is never taken */
        CHECK_EQ(remap_key(row, sc), GDL_CAPTURE_BOUND);
        CHECK_EQ(key_gives(sc), BIT(row));
        for (i = 1; i < SDL_NUM_SCANCODES; i++) {
            unsigned g = key_gives(i);
            CHECK_EQ(g & (g - 1), 0);
            given |= g;
        }
        CHECK_EQ(given, ALL_KEYS);
        if (check_failures)
            break;
    }
    gdl_buttons_reset(1);
    gdl_buttons_reset(0);
    for (r = 0; r < PAD_ROWS; r++)
        CHECK_EQ(pad_gives(1, controls[r].def_axis, controls[r].def_id), BIT(r));
    CHECK_EQ(key_gives(SDL_SCANCODE_RETURN), BIT(R_START));
    CHECK_EQ(key_gives(SDL_SCANCODE_Z), BIT(R_A));
    CHECK_EQ(key_gives(SDL_SCANCODE_X), BIT(R_B));
    CHECK_EQ(key_gives(SDL_SCANCODE_DOWN), BIT(R_LDOWN));
}

/* The launcher can give one button to two controls, and none to another. A
 * change on the page from there still leaves no control that had a button (or
 * a key) without one: a control with none to swap shares the one pressed. */
static void none_left_without(void)
{
    static const char *const names[] = {"a", "b", "x", "y", "black", "white", "lt", "rt", "start", "back", "ls", "rs",
                                        "dpad_up", "dpad_down", "dpad_left", "dpad_right"};
    int round, step, i;

    start("[controller]\nx =\nb = start\n[keyboard]\ny =\nb = Z\n");
    /* X had none: A keeps its own. */
    CHECK_EQ(remap(1, R_X, 0, SDL_CONTROLLER_BUTTON_A), GDL_CAPTURE_BOUND);
    CHECK_EQ(pad_gives(1, 0, SDL_CONTROLLER_BUTTON_A), BIT(R_A) | BIT(R_X));
    CHECK_STR(shown(1, R_A), "A");
    /* START's own button again changes nothing for B, which has it too. */
    CHECK_EQ(remap(1, R_START, 0, SDL_CONTROLLER_BUTTON_START), GDL_CAPTURE_BOUND);
    CHECK_EQ(pad_gives(1, 0, SDL_CONTROLLER_BUTTON_START), BIT(R_START) | BIT(R_B));
    /* And another one parts them. */
    CHECK_EQ(remap(1, R_B, 0, SDL_CONTROLLER_BUTTON_X), GDL_CAPTURE_BOUND);
    CHECK_EQ(pad_gives(1, 0, SDL_CONTROLLER_BUTTON_START), BIT(R_START));
    CHECK_EQ(pad_gives(1, 0, SDL_CONTROLLER_BUTTON_X), BIT(R_B));
    CHECK_EQ(remap_key(R_Y, SDL_SCANCODE_RETURN), GDL_CAPTURE_BOUND);
    CHECK_EQ(key_gives(SDL_SCANCODE_RETURN), BIT(R_START) | BIT(R_Y));
    CHECK_EQ(remap_key(R_A, SDL_SCANCODE_Z), GDL_CAPTURE_BOUND);
    CHECK_EQ(key_gives(SDL_SCANCODE_Z), BIT(R_A) | BIT(R_B));

    for (round = 0; round < 40; round++) {
        char text[1024];
        unsigned had, given;
        size_t len = 0;
        len += (size_t)snprintf(text, sizeof text, "[controller]\n");
        for (i = 0; i < PAD_ROWS; i++) {
            int in = pick(INPUTS + 3); /* the last few are "(none)" */
            const char *name = "";
            if (in < INPUTS)
                name = input_axis(in)
                           ? SDL_GameControllerGetStringForAxis((SDL_GameControllerAxis)input_id(in))
                           : SDL_GameControllerGetStringForButton((SDL_GameControllerButton)input_id(in));
            len += (size_t)snprintf(text + len, sizeof text - len, "%s = %s\n", names[i], name);
        }
        start(text);
        for (step = 0; step < 12; step++) {
            int in = pick_input();
            for (had = 0, i = 0; i < INPUTS; i++)
                had |= pad_gives(3, input_axis(i), input_id(i));
            CHECK_EQ(remap(3, pick(PAD_ROWS), input_axis(in), input_id(in)), GDL_CAPTURE_BOUND);
            for (given = 0, i = 0; i < INPUTS; i++)
                given |= pad_gives(3, input_axis(i), input_id(i));
            CHECK_EQ(had & ~given, 0);
        }
    }
}

/* The words and pictures ----------------------------------------------------- */

/* The letter a 32 x 32 picture has on it: the one of A, B, X and Y whose
 * strokes its light pixels follow best. */
static char letter_on(const uint32_t *px)
{
    static const char letters[] = "ABXY";
    int l, best = 0, best_miss = 32 * 32 + 1;

    for (l = 0; l < 4; l++) {
        int x, y, miss = 0;
        for (y = 0; y < 32; y++)
            for (x = 0; x < 32; x++) {
                uint8_t c[4];
                memcpy(c, &px[y * 32 + x], 4);
                miss += (c[3] > 128 && c[0] > 180 && c[1] > 180 && c[2] > 180) !=
                        gdl_button_letter_hit(letters[l], (float)x + 0.5f, (float)y + 0.5f, 1.6f);
            }
        if (miss < best_miss) {
            best_miss = miss;
            best = l;
        }
    }
    return letters[best];
}

/* A press by place gives the same control on every pad; what the page and
 * the game's pictures call it is the letter printed there: A B X Y (bottom,
 * right, left, top) on an Xbox pad, B A Y X on a Switch one. After a remap
 * they name the button to press now, at once. */
static void words_and_pictures(void)
{
    static const char *const printed[2] = {"ABXY", "BAYX"};
    static uint32_t game[4][32 * 32];
    int sw, face, place, i;
    char label[4], want[2] = {0, 0};

    start("");
    for (sw = 0; sw < 2; sw++) {
        gdl_glyphs_choose(sw ? "switch" : "xbox");
        CHECK_EQ(gdl_glyphs_switch(), sw);
        gdl_button_glyphs_set(sw);
        for (place = 0; place < 4; place++) {
            want[0] = printed[sw][place];
            CHECK_STR(gdl_buttons_row_label(place), want);
            for (face = 0; face < 4; face++) {
                uint32_t was;
                gdl_buttons_reset(2);
                gdl_buttons_set_prompt_player(2);
                was = gdl_button_glyph_sig(face);
                CHECK_EQ(remap(2, face, 0, place), GDL_CAPTURE_BOUND);
                CHECK_EQ(pad_gives(2, 0, place), BIT(face));
                CHECK_STR(shown(2, face), want);
                if (sw || face != place) {
                    CHECK(gdl_button_glyph_swapped(face));
                    CHECK_EQ(letter_on(gdl_button_glyph_pixels(face)), want[0]);
                } else {
                    CHECK(!gdl_button_glyph_swapped(face)); /* the game's own picture */
                }
                /* gl_d3d.c draws the picture again when this changes. */
                CHECK_EQ(gdl_button_glyph_sig(face) != was, face != place);
                /* Another player's prompts are their own. */
                gdl_buttons_set_prompt_player(1);
                CHECK_EQ(gdl_buttons_face_shows(face, label), -1);
            }
        }
    }
    /* An Xbox button elsewhere: its colour comes along, drawn here until
     * the game's own picture of it has been seen, then that. */
    gdl_glyphs_choose("xbox");
    gdl_button_glyphs_set(0);
    gdl_buttons_set_prompt_player(2);
    for (i = 0; i < 4 * 32 * 32; i++)
        game[i / (32 * 32)][i % (32 * 32)] = 0xff000000u + (uint32_t)i;
    for (place = 0; place < 4; place++) {
        uint32_t drawn;
        face = (place + 1) % 4;
        gdl_buttons_reset(2);
        CHECK_EQ(remap(2, face, 0, place), GDL_CAPTURE_BOUND);
        CHECK_EQ(gdl_button_glyph_face_by_colour(gdl_button_glyph_pixels(face)), place);
        drawn = gdl_button_glyph_sig(face);
        gdl_button_glyph_keep(place, game[place]);
        CHECK(gdl_button_glyph_sig(face) != drawn);
        CHECK(memcmp(gdl_button_glyph_pixels(face), game[place], sizeof game[place]) == 0);
    }

    /* The shoulders and triggers in a face button's prompt, as each pad
     * names them. */
    for (sw = 0; sw < 2; sw++) {
        static const struct {
            int axis, id;
            const char *xbox, *nx; /* "": no picture for it, so the game's own stays */
        } others[] = {
            {1, SDL_CONTROLLER_AXIS_TRIGGERLEFT, "L", "ZL"},   {1, SDL_CONTROLLER_AXIS_TRIGGERRIGHT, "R", "ZR"},
            {0, SDL_CONTROLLER_BUTTON_LEFTSHOULDER, "", "L"},  {0, SDL_CONTROLLER_BUTTON_RIGHTSHOULDER, "", "R"},
            {0, SDL_CONTROLLER_BUTTON_START, "", "+"},         {0, SDL_CONTROLLER_BUTTON_BACK, "", "-"},
            {0, SDL_CONTROLLER_BUTTON_DPAD_UP, "", ""},
        };
        gdl_glyphs_choose(sw ? "switch" : "xbox");
        gdl_button_glyphs_set(sw);
        for (i = 0; i < (int)(sizeof others / sizeof others[0]); i++) {
            const char *l = sw ? others[i].nx : others[i].xbox;
            gdl_buttons_reset(2);
            CHECK_EQ(remap(2, R_A, others[i].axis, others[i].id), GDL_CAPTURE_BOUND);
            CHECK_EQ(gdl_buttons_face_shows(R_A, label), *l ? 4 : -1);
            CHECK_STR(label, l);
        }
    }
    gdl_buttons_reset(2);
    gdl_buttons_set_prompt_player(0);
}

int main(int argc, char **argv)
{
    (void)argc;
    (void)argv;
    snprintf(ini, sizeof ini, "%s/gdl.ini", test_make_root("bindings"));
    test_setenv("GDL_CONFIG", ini);
    page();
    android_back();
    page_keys();
    typed_keys();
    typed_buttons();
    kept();
    any_key_kept();
    never_locked_out();
    none_left_without();
    words_and_pictures();
    gdl_host_remove_tree(test_root);
    return check_result("xapi_bindings");
}
