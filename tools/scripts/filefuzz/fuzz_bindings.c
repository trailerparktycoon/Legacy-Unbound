/* Bindings (src/platform/xdk/xapi/bindings.c): the [keyboard] and
 * [controller] lists and the players' own buttons, any text in them. Every
 * bound key and button is one SDL has, a pad and a keyboard read through
 * them, the Options page's rows keep to their room, a rebinding saves, and
 * what is saved reads back as the same bindings.
 *
 * An input: lines, each a setting's number (one byte) and its value; the
 * last line is the key and button pressed for a rebinding.
 *
 * SOURCES: src/platform/xdk/xapi/bindings.c
 * FLAGS: -I/usr/include/SDL2 -Isrc/platform/xdk/xapi -Isrc/platform/xdk/xapi/include -include include/port_compat.h -fsigned-char
 * LIBS: -lSDL2 -lm
 */
#include "filefuzz.h"
#include "gdl_buttons.h"
#include "gdl_net.h"
#include "gdl_pad_layout.h"
#include "gdl_platform.h"
#include "xapi_internal.h"

#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MUST(c)                                                                                                        \
    do {                                                                                                               \
        if (!(c)) {                                                                                                    \
            fprintf(stderr, "%s:%d: not so: %s\n", __FILE__, __LINE__, #c);                                            \
            abort();                                                                                                   \
        }                                                                                                              \
    } while (0)

/* What pad.c reads from a pad: the ones SDL has. */
#define BUTTONS SDL_CONTROLLER_BUTTON_MAX
#define AXES SDL_CONTROLLER_AXIS_MAX

/* ---- the settings, in memory ---- */

static const char *const controls[] = {"A",  "B",     "X",    "Y",       "BLACK",     "WHITE",     "LT",
                                       "RT", "START", "BACK", "LS",      "RS",        "DPAD_UP",   "DPAD_DOWN",
                                       "DPAD_LEFT", "DPAD_RIGHT", "LEFT_UP", "LEFT_DOWN", "LEFT_LEFT", "LEFT_RIGHT",
                                       "RIGHT_UP", "RIGHT_DOWN", "RIGHT_LEFT", "RIGHT_RIGHT"};
#define NSET (24 + 16 + 4)
static char env_of[NSET][40], value[NSET][2048];
static int is_set[NSET], frame, glyphs;
static uint8_t keyboard[SDL_NUM_SCANCODES];
static GdlPhys pad;

static int find(const char *env)
{
    for (int i = 0; i < NSET; i++)
        if (!strcmp(env_of[i], env))
            return i;
    MUST(!"a setting it knows");
    return 0;
}

const char *gdl_setting(const char *env)
{
    int i = find(env);
    return is_set[i] ? value[i] : NULL;
}

const char *gdl_setting_default(const char *env)
{
    return !strncmp(env, "GDL_KEY_", 8) ? "Z, Left Shift" : !strncmp(env, "GDL_BUTTON_", 11) ? "a, lefttrigger" : "";
}

const char *gdl_setting_or_default(const char *env)
{
    const char *v = gdl_setting(env);
    return v ? v : gdl_setting_default(env);
}

int gdl_setting_save_many(const char *const *envs, const char *const *vals, int n)
{
    MUST(n > 0 && n <= NSET);
    for (int k = 0; k < n; k++) {
        int i = find(envs[k]);
        MUST(strlen(vals[k]) < 1984 && !strpbrk(vals[k], "\r\n")); /* what gdl.ini takes */
        snprintf(value[i], sizeof value[i], "%s", vals[k]);
        is_set[i] = 1;
    }
    return 0;
}

int gdl_net_active(void) { return 0; }
int gdl_glyphs_switch(void) { return glyphs; }
uint64_t gdl_clock_frame(void) { return (uint64_t)frame; }
int gdl_pad_phys(int port, GdlPhys *ph)
{
    (void)port;
    *ph = pad;
    return 1;
}
const uint8_t *gdl_pad_keys(int *n)
{
    *n = SDL_NUM_SCANCODES;
    return keyboard;
}

/* ---- what the bindings do: every key's and every button's effect ---- */

typedef struct Effect {
    GdlPadState key[SDL_NUM_SCANCODES], button[4][GDL_PHYS_BUTTONS + GDL_PHYS_AXES];
} Effect;

static void look(Effect *e)
{
    uint8_t k[SDL_NUM_SCANCODES] = {0};
    char out[64];

    memset(e, 0, sizeof *e);
    for (int i = 0; i < SDL_NUM_SCANCODES; i++) {
        k[i] = 1;
        gdl_bind_keys(k, SDL_NUM_SCANCODES, 0, &e->key[i]);
        k[i] = 0;
    }
    for (int p = 0; p < 4; p++)
        for (int i = 0; i < GDL_PHYS_BUTTONS + GDL_PHYS_AXES; i++) {
            GdlPhys ph;
            memset(&ph, 0, sizeof ph);
            if (i < GDL_PHYS_BUTTONS)
                ph.button[i] = 255;
            else
                ph.axis[i - GDL_PHYS_BUTTONS] = 255;
            gdl_bind_pad(p, &ph, &e->button[p][i]);
        }
    for (int p = -1; p < 5; p++)
        for (int r = -1; r < 26; r++)
            for (size_t n = 1; n <= sizeof out; n *= 4) {
                memset(out, 'x', sizeof out);
                gdl_buttons_row_pad(p, r, out, n);
                MUST(memchr(out, 0, n) != NULL);
                memset(out, 'x', sizeof out);
                gdl_buttons_row_keys(p, r, out, n);
                MUST(memchr(out, 0, n) != NULL);
            }
    for (int p = 0; p < 4; p++) {
        gdl_buttons_set_prompt_player(p);
        for (int f = -1; f < 5; f++) {
            char label[4] = "xxx";
            int s = gdl_buttons_face_shows(f, label);
            MUST(s >= -1 && s <= 4 && memchr(label, 0, 4) != NULL);
        }
    }
}

int LLVMFuzzerTestOneInput(const uint8_t *d, size_t size)
{
    static Effect before, after;
    int key = 0, button = 0, row = 0, player = 0;

    if (!env_of[0][0])
        for (int i = 0; i < NSET; i++) {
            if (i < 24)
                snprintf(env_of[i], sizeof env_of[i], "GDL_KEY_%s", controls[i]);
            else if (i < 40)
                snprintf(env_of[i], sizeof env_of[i], "GDL_BUTTON_%s", controls[i - 24]);
            else
                snprintf(env_of[i], sizeof env_of[i], "GDL_PAD%d_BUTTONS", i - 39);
        }
    memset(is_set, 0, sizeof is_set);
    memset(&pad, 0, sizeof pad);
    memset(keyboard, 0, sizeof keyboard);
    gdl_buttons_capture_stop();
    while (size > 1) {
        const uint8_t *end = (const uint8_t *)memchr(d + 1, '\n', size - 1);
        size_t n = end ? (size_t)(end - d - 1) : size - 1;
        if (!end && n >= 5) { /* the press */
            key = (d[1] | d[2] << 8) % SDL_NUM_SCANCODES;
            button = d[3] % (BUTTONS + AXES + 8);
            row = d[4] % 25;
            player = d[5] % 4;
            glyphs = d[0] & 1;
        } else if (n < sizeof value[0]) {
            int i = d[0] % NSET;
            memcpy(value[i], d + 1, n);
            value[i][n] = 0;
            is_set[i] = 1;
        }
        d += n + 1 + (end != NULL);
        size -= n + 1 + (end != NULL);
    }
    gdl_bind_reload();
    look(&before);
    MUST(gdl_buttons_save(player) == 0); /* nothing changed yet */

    /* A rebinding, as the Buttons page does it. */
    if (gdl_buttons_capture(player, row) == 0) {
        int r = GDL_CAPTURE_WAITING;
        for (int i = 0; i < 400 && r == GDL_CAPTURE_WAITING; i++, frame++) {
            int down = i >= 2 && i < 6;
            keyboard[key] = (uint8_t)down;
            if (button < BUTTONS)
                pad.button[button] = down ? 255 : 0;
            else if (button < BUTTONS + AXES)
                pad.axis[button - BUTTONS] = down ? 255 : 0;
            r = gdl_buttons_capture_poll();
        }
        MUST(r == GDL_CAPTURE_BOUND || r == GDL_CAPTURE_CANCELLED);
        MUST(gdl_buttons_capture_poll() == GDL_CAPTURE_IDLE);
    }
    look(&before);
    if (gdl_buttons_save(player) == 1) {
        gdl_bind_reload();
        look(&after);
        MUST(!memcmp(&before, &after, sizeof before));
    }
    gdl_buttons_reset(player);
    look(&before);
    MUST(gdl_buttons_save(player) == 1);
    gdl_bind_reload();
    look(&after);
    MUST(!memcmp(&before, &after, sizeof before));
    return 0;
}

size_t fuzz_seed(unsigned i, uint8_t *out, size_t max)
{
    static const char *const seeds[] = {
        "\x01Z, Left Shift, Keypad 8,Return\n\x28" "a=b; b=a, x; dpad_up=dpup, lefttrigger;lt=\n\x01\x36\x01\x01\x01\x01",
        "\x02,\n\x03Key 135, Comma, Keypad Comma\n\x18" "a, b, x, y\n\x19rightshoulder\n\x01\x87\x01\x29\x02\x01",
        "\x2A;;=;a==b; a=nope; =a; back = ,,start,, ; ls=leftx,rightx,+a,-b\n\x01\x09\x02\x21\x10\x02",
        "\x29white=paddle1,paddle2,paddle3,paddle4;black=rightshoulder,leftshoulder,rightstick,misc1\n\x01\x09\x02\x40\x05\x01",
        "\x04Keypad MemMultiply, ThousandsSeparator, Keypad Hexadecimal, DecimalSeparator\n\x01\x50\x02\x40\x04\x04",
    };
    size_t n;

    if (i >= sizeof seeds / sizeof seeds[0] || (n = strlen(seeds[i])) > max)
        return 0;
    memcpy(out, seeds[i], n);
    return n;
}
