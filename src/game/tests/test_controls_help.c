/* The start screen's Controls page (controls_help.c, launcher/ui_net.c):
 * each action beside the button or key that gives it now, by the names of
 * an Xbox pad, a Switch pad and the keyboard, after a remap too; the page
 * due once for a new player and not for one from before it; and every name
 * and word drawn in full, with long key names too.
 *
 *     test_controls_help <scratch folder>   (GDL_UI_TEXTLOG=<a file there>) */
#include "gdl_controls_help.h"
#include "gdl_pad_layout.h"
#include "gdl_platform.h"
#include "ui_font.h"
#include "ui_net.h"
#include "xapi_internal.h"

#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;

#define CHECK(c)                                                                  \
    do {                                                                          \
        if (!(c)) {                                                               \
            fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #c); \
            failures++;                                                           \
        }                                                                         \
    } while (0)

static GdlControlsHelp lines[GDL_CONTROLS_HELP_ROWS];
static int nlines;

static void set_env(const char *name, const char *value)
{
#ifdef _WIN32
    _putenv_s(name, value ? value : ""); /* SDL_setenv's don't reach getenv (config.c) here */
#else
    SDL_setenv(name, value ? value : "", 1);
#endif
}

/* The names on the line whose action starts with what, as "B + A", or
 * "(none)" when there is no such line. */
static const char *names(const char *what)
{
    static char out[200];
    int i, k;

    for (i = 0; i < nlines; i++)
        if (strncmp(lines[i].what, what, strlen(what)) == 0) {
            out[0] = 0;
            for (k = 0; k < lines[i].n; k++) {
                if (k)
                    snprintf(out + strlen(out), sizeof out - strlen(out), *lines[i].between ? " %s " : " ",
                             lines[i].between);
                snprintf(out + strlen(out), sizeof out - strlen(out), "%s", lines[i].name[k]);
            }
            return out;
        }
    return "(none)";
}

/* The actions, and the names expected for them. */
static const char *const actions[GDL_CONTROLS_HELP_ROWS] = {
    "Move",   "Quick attack", "Slow attack", "Block",      "Turbo attack",   "Use a potion",     "Charge",
    "Hold to move and attack", "Combo",      "Open your items", "Choose an item", "Close your items", "Pause",
};

static void expect(const char *style, int keys, const char *const want[GDL_CONTROLS_HELP_ROWS])
{
    int i, n = 0;

    nlines = gdl_controls_help(keys, lines, GDL_CONTROLS_HELP_ROWS);
    for (i = 0; i < GDL_CONTROLS_HELP_ROWS; i++) {
        const char *got = names(actions[i]);
        if (strcmp(got, want[i]) != 0) {
            fprintf(stderr, "CHECK failed: %s: %s is \"%s\", not \"%s\"\n", style, actions[i], got, want[i]);
            failures++;
        }
        n += strcmp(want[i], "(none)") != 0;
    }
    CHECK(nlines == n);
}

static int file_has(const char *path, const char *text, long from)
{
    static char buf[65536];
    FILE *f = fopen(path, "rb");
    size_t n, i, k = 0;

    if (!f)
        return 0;
    fseek(f, from, SEEK_SET);
    n = fread(buf, 1, sizeof buf - 1, f);
    fclose(f);
    for (i = 0; i < n; i++) /* Windows ends gdl.ini's lines with \r\n */
        if (buf[i] != '\r')
            buf[k++] = buf[i];
    buf[k] = 0;
    return strstr(buf, text) != NULL;
}

/* Draws the page as net_screen.c does and reads its words back: each name
 * and action in full, and nothing over the lines' right end. */
static void drawn(const char *log, int switch_buttons, int keys, int play)
{
    static uint32_t px[960 * 540];
    static char ok[GDL_CONTROLS_HELP_NAME_MAX], back[GDL_CONTROLS_HELP_NAME_MAX];
    char want[128];
    UiCanvas c;
    UiNet s;
    FILE *f;
    long from = 0;
    int i, k, x;

    memset(&s, 0, sizeof s);
    s.page = UI_NET_CONTROLS;
    s.t = 31.0;
    s.switch_buttons = switch_buttons;
    s.controls = lines;
    s.controls_n = gdl_controls_help(keys, lines, GDL_CONTROLS_HELP_ROWS);
    s.controls_play = play;
    gdl_controls_help_key(GDL_CONTROLS_HELP_START, ok, sizeof ok);
    gdl_controls_help_key(GDL_CONTROLS_HELP_BACK, back, sizeof back);
    s.key_ok = keys ? ok : NULL;
    s.key_back = keys ? back : NULL;
    if ((f = fopen(log, "rb")) != NULL) {
        fseek(f, 0, SEEK_END);
        from = ftell(f);
        fclose(f);
    }
    ui_canvas_init(&c, px, 960, 540, 1.0f);
    ui_net_draw(&c, &s);
    ui_text_log_page("drawn");
    for (i = 0; i < s.controls_n; i++) {
        const uint32_t *row = &px[(110 + 12 + 27 * i + 12) * 960];
        snprintf(want, sizeof want, "text %s\n", lines[i].what);
        CHECK(file_has(log, want, from));
        for (k = 0; k < lines[i].n; k++) {
            snprintf(want, sizeof want, "text %s\n", lines[i].name[k]);
            CHECK(file_has(log, want, from));
        }
        for (x = 894; x < 902; x++)
            CHECK(row[x] == row[60]); /* the line's own colour */
    }
    CHECK(file_has(log, play ? "text Play\n" : "text Back\n", from));
}

static const char *const xbox[] = {"Left stick", "A", "X", "B", "B + A", "Y", "L trigger", "R trigger",
                                   "L bumper or R bumper", "D-pad up", "D-pad left D-pad right", "D-pad down",
                                   "Start"};
static const char *const nintendo[] = {"Left stick", "B", "Y", "A", "A + B", "X", "ZL", "ZR", "L or R", "D-pad up",
                                       "D-pad left D-pad right", "D-pad down", "Plus"};
static const char *const keyboard[] = {"Arrow keys", "Z", "C", "X", "X + Z", "V", "Q", "E", "A or S", "T", "F H",
                                       "G", "Enter"};
/* Player 1's own pad: A and B swapped, the jump of a right trigger onto the
 * right stick's click, no button for Y or WHITE. */
static const char *const own_pad[] = {"Left stick", "B", "X", "A", "A + B", "(none)", "L trigger", "R stick",
                                      "R bumper", "D-pad up", "D-pad left D-pad right", "D-pad down", "Start"};
static const char *const own_keys[] = {"W S A D", "Left Shift", "C", "(none)", "(none)", "V", ";", ".", "A or S",
                                       "T", "F H", "G", "Enter"};

static void first_run(const char *dir)
{
    char path[1024];
    FILE *f;

    snprintf(path, sizeof path, "%s/gdl.ini", dir);
    remove(path);
    set_env("GDL_HEADLESS", "0");
    set_env("GDL_CONFIG", path);
    /* A new player: due until shown, and never again. */
    gdl_config_load();
    CHECK(gdl_controls_help_due());
    gdl_controls_help_shown();
    CHECK(!gdl_controls_help_due());
    CHECK(file_has(path, "controls_seen = 1\n", 0));
    gdl_config_load();
    CHECK(!gdl_controls_help_due());
    /* The setting asks for it again. */
    gdl_setting_save("GDL_CONTROLS_SEEN", "0");
    CHECK(gdl_controls_help_due());
    set_env("GDL_CONTROLS_SEEN", "1");
    CHECK(!gdl_controls_help_due());
    set_env("GDL_CONTROLS_SEEN", "");
    /* Someone who played before there was a page: a gdl.ini without it. */
    f = fopen(path, "w");
    CHECK(f != NULL);
    if (f) {
        fprintf(f, "[settings]\nversion = 8\n[video]\nscale = 2\n");
        fclose(f);
    }
    gdl_config_load();
    CHECK(!gdl_controls_help_due());
    /* Nowhere to save it: once in a run all the same. */
    set_env("GDL_CONFIG", "");
    set_env("GDL_HEADLESS", "1");
    gdl_config_load();
    CHECK(gdl_controls_help_due());
    gdl_controls_help_shown();
    CHECK(!gdl_controls_help_due());
}

int main(int argc, char **argv)
{
    const char *log = SDL_getenv("GDL_UI_TEXTLOG");
    int i;

    if (argc < 2 || !log || !*log) {
        fprintf(stderr, "usage: GDL_UI_TEXTLOG=<file> test_controls_help <scratch folder>\n");
        return 2;
    }
    remove(log); /* the last run's: drawn() reads from the end of what is there */
    CHECK(ui_font_init() == 0);
    gdl_glyphs_choose("xbox");
    expect("Xbox pad", 0, xbox);
    drawn(log, 0, 0, 0);
    gdl_glyphs_choose("switch");
    expect("Switch pad", 0, nintendo);
    drawn(log, 1, 0, 1);
    gdl_glyphs_choose("xbox");
    expect("keyboard", 1, keyboard);
    drawn(log, 0, 1, 0);
    drawn(log, 0, 1, 1);
    /* Every line has an action, a name and no more than the page's room. */
    for (i = 0; i < nlines; i++)
        CHECK(lines[i].n >= 1 && lines[i].what && *lines[i].what);
    CHECK(gdl_controls_help(0, lines, 3) == 3);

    /* A player's own buttons and keys, as Options > Controls > Buttons
     * saves them; a control with nothing bound has no line. */
    set_env("GDL_PAD1_BUTTONS", "a=b; b=a; rt=rightstick; y=; white=");
    set_env("GDL_KEY_LEFT_UP", "W");
    set_env("GDL_KEY_LEFT_DOWN", "S");
    set_env("GDL_KEY_LEFT_LEFT", "A");
    set_env("GDL_KEY_LEFT_RIGHT", "D");
    set_env("GDL_KEY_A", "Left Shift, Z");
    set_env("GDL_KEY_B", "no such key");
    set_env("GDL_KEY_LT", ";");
    set_env("GDL_KEY_RT", ".");
    gdl_bind_reload();
    expect("own pad", 0, own_pad);
    expect("own keys", 1, own_keys);

    /* The longest names there are, on every line at once. */
    set_env("GDL_KEY_LEFT_UP", "Keypad Enter");
    set_env("GDL_KEY_LEFT_DOWN", "Keypad Backspace");
    set_env("GDL_KEY_LEFT_LEFT", "Right Shift");
    set_env("GDL_KEY_LEFT_RIGHT", "PrintScreen");
    set_env("GDL_KEY_A", "Keypad Hexadecimal");
    set_env("GDL_KEY_B", "Keypad MemSubtract");
    set_env("GDL_KEY_BLACK", "Right Shift");
    set_env("GDL_KEY_WHITE", "Left Shift");
    set_env("GDL_KEY_DPAD_LEFT", "Keypad MemMultiply");
    set_env("GDL_KEY_DPAD_RIGHT", "ThousandsSeparator");
    set_env("GDL_KEY_BACK", "Keypad ClearEntry");
    gdl_bind_reload();
    drawn(log, 0, 1, 0);
    drawn(log, 0, 1, 1);

    first_run(argv[1]);
    if (failures)
        return 1;
    printf("controls_help: ok\n");
    return 0;
}
