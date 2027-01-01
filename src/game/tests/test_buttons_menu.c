/* Options > Controls > Buttons as a player uses it (buttons_menu.c): the
 * cursor reaches every line of a list longer than the scroll, each line
 * names its control and what gives it now, A on a line changes that control
 * and no other wherever the list is scrolled to, and it is in gdl.ini before
 * the page is left. The Pictures and Reset lines, a wait nobody answers, and
 * a LAN game too.
 *
 * buttons_menu.c and menu_fit.c are included, over the real bindings and
 * settings (bindings.c, config.c) and pad scripts for the presses. The game's
 * side is here: the font (made-up widths: the real ones are measured by
 * GDL_MENU_FIT, docs/build.md), the sounds, the Controls and Audio menus, and
 * the cursor as the game's do_optmenu moves it. */
#include "gdl_buttons.h"
#include "gdl_net.h"
#include "gdl_pad_layout.h"
#include "gdl_platform.h"

#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../platform/xdk/xapi/tests/check.h"
#include "../../platform/xdk/xapi/tests/testfs.h"

static int in_session, mine = 1;

static int test_net_active(void)
{
    return in_session;
}

#define gdl_net_active test_net_active
#include "../menu_fit.c"
#include "../buttons_menu.c"
#undef gdl_net_active

int gdl_button_glyphs_on(void);
int gdl_button_words_on(void);
int gdl_pad_script_load(const char *text, const char *name);

/* The game's side. */
int OPTMENU_FONT, OPTMENU_MARGIN_TITLE = 20;
int optmenu_rgb_text[3];
const GdlMenuFitMenu gdl_menu_fit_menus[] = {{0, 0}};
static char look[] = "Look", autoattack[] = "Auto Attack";
static OPTMENU_ENTRY game_controls[3];
OPTMENU controls_options, audio_options;
static int buzzes, clicks;
static char note_drawn[64];

int FontHeight(int font, float scale)
{
    (void)font;
    return (int)(24.0f * scale);
}

int FontStringWidth(char *s, int font, float scale)
{
    int w = 0;

    (void)font;
    for (; *s; s++)
        w += *s == ' ' ? 5 : strchr("Iil.,", *s) ? 6 : strchr("MWmw", *s) ? 14 : 10;
    return (int)((float)w * scale);
}

struct FontMessage *DrawTextScaled(int x, int y, int font, int color, float scale, char *str)
{
    (void)x;
    (void)y;
    (void)font;
    (void)color;
    (void)scale;
    snprintf(note_drawn, sizeof note_drawn, "%s", str);
    return NULL;
}

void AudioCursorH(void)
{
    clicks++;
}

void AudioBuzzer(void)
{
    buzzes++;
}

void gdl_gfx_menu_install(void)
{
}

void gdl_gfx_menu_fit_check(void)
{
}

int gdl_prefs_mine(int pidx)
{
    (void)pidx;
    return !in_session || mine;
}

/* A player's pad holding these (Xbox names, "NONE"). */
static void press(int p, const char *names)
{
    char text[128];

    snprintf(text, sizeof text, "0 0 NONE\n0 1 NONE\n0 %d %s\n", p, names);
    CHECK_EQ(gdl_pad_script_load(text, "test"), 0);
}

static OPTMENU *const menu = &gdl_btn_options;

/* The page opened from player p's Controls menu, as DoOptions does it. */
static void open_page(int p)
{
    int i;

    gdl_btn_menu_install();
    gdl_btn_menu_prepare(p);
    menu->pidx = p;
    menu->choice = 0;
    menu->nentries = 0;
    menu->finish = 0;
    gdl_btn_menu_open(menu);
    for (i = 0; menu->entries[i].desc; i++)
        menu->entries[i].y = 100 + 12 * i;
}

enum { NOTHING, DOWN, UP, PRESS_A, PRESS_B };

/* One frame with the page up: what do_optmenu makes of the pad (the cursor
 * goes round the lines that can be chosen; A answers with the line's arg, B
 * with -1), then the page. */
static void frame(int did)
{
    int res = 0, step = did == DOWN ? 1 : did == UP ? -1 : 0;

    gdl_clock_advance_frame();
    if (!menu->nentries)
        while (menu->entries[menu->nentries].desc)
            menu->nentries++;
    if (step) {
        do
            menu->choice = (menu->choice + step + menu->nentries) % menu->nentries;
        while (menu->entries[menu->choice].sel < 0);
        res = 1;
    } else if (did == PRESS_A) {
        res = menu->entries[menu->choice].arg;
    } else if (did == PRESS_B) {
        res = -1;
    }
    note_drawn[0] = 0;
    gdl_btn_menu_do(menu, res);
}

/* The next column of a line: up to two spaces or its end. */
static const char *column(const char **s)
{
    static char out[3][64];
    static int k;
    const char *end;
    size_t n;

    k = (k + 1) % 3;
    while (**s == ' ')
        ++*s;
    end = strstr(*s, "  ");
    n = end ? (size_t)(end - *s) : strlen(*s);
    if (n >= sizeof out[k])
        n = sizeof out[k] - 1;
    memcpy(out[k], *s, n);
    out[k][n] = 0;
    *s += n;
    return out[k];
}

#define CHECK_STR(got, want)                                                                             \
    do {                                                                                                 \
        const char *check_g_ = (got), *check_w_ = (want);                                                \
        if (strcmp(check_g_, check_w_) != 0) {                                                           \
            fprintf(stderr, "%s:%d: \"%s\", not \"%s\"\n", __FILE__, __LINE__, check_g_, check_w_);      \
            check_failures++;                                                                            \
        }                                                                                                \
    } while (0)

/* Line n of player p's list, wherever it is on the scroll: the control and
 * what gives it, or Pictures and its choice, or Reset. */
static void check_line(int p, int n, const char *text)
{
    int rows = gdl_buttons_rows(p);
    const char *s = text;
    char v[64];

    if (n == rows) {
        CHECK_STR(column(&s), "Pictures");
        return;
    }
    if (n > rows) {
        CHECK_STR(s, "Reset");
        return;
    }
    CHECK_STR(column(&s), gdl_buttons_row_label(n));
    gdl_buttons_row_pad(p, n, v, sizeof v);
    if (v[0]) /* a stick's line has only a key */
        CHECK_STR(column(&s), v);
    if (gdl_buttons_has_keys(p)) {
        gdl_buttons_row_keys(p, n, v, sizeof v);
        CHECK_STR(column(&s), v);
    }
    CHECK_STR(column(&s), "");
}

static void every_line(int p)
{
    int total = gdl_buttons_rows(p) + 2, n, i, step;

    open_page(p);
    CHECK_EQ(menu->pidx, p);
    /* The column names are never chosen. */
    CHECK(strncmp(menu->entries[0].desc, "Button ", 7) == 0);
    CHECK_EQ(strstr(menu->entries[0].desc, "Keys") != NULL, gdl_buttons_has_keys(p));
    CHECK_EQ(menu->entries[0].sel, -1);
    /* Down through the whole list and round to the top, then up through it
     * all. The lines around the cursor are its neighbours. */
    for (step = 0; step <= 2 * total; step++) {
        n = step <= total ? step % total : (2 * total - step) % total;
        for (i = 1; menu->entries[i].desc; i++)
            check_line(p, n + i - menu->choice, menu->entries[i].desc);
        CHECK_EQ(i, 8);
        CHECK(menu->choice >= 1 && menu->choice < i);
        if (check_failures)
            return;
        frame(step < total ? DOWN : UP);
        CHECK_EQ(gdl_buttons_capture_row(), -1);
    }
}

/* The cursor to line n of the list, from wherever it is. */
static void go_to(int n)
{
    int i;

    for (i = 0; i < 40 && top + menu->choice - 1 != n; i++)
        frame(DOWN);
    CHECK_EQ(top + menu->choice - 1, n);
}

/* The settings file as the next start of the game reads it. */
static void restart(void)
{
    gdl_config_load();
    gdl_bind_reload();
}

static const char *pad_text(int p, int row)
{
    static char v[64];
    gdl_buttons_row_pad(p, row, v, sizeof v);
    return v;
}

static void change_one(void)
{
    enum { ROW_A = 0, ROW_Y = 3, ROW_START = 8, ROW_DPAD_RIGHT = 15 };
    int i, was;

    /* Player 2, the list scrolled to its 16th line: A, let go, then the new
     * button. Only that control waits, and says so. */
    open_page(1);
    go_to(ROW_DPAD_RIGHT);
    CHECK(top > 0);
    press(1, "A");
    frame(PRESS_A);
    CHECK_EQ(gdl_buttons_capture_row(), ROW_DPAD_RIGHT);
    check_line(1, ROW_DPAD_RIGHT, menu->entries[menu->choice].desc);
    CHECK(strstr(menu->entries[menu->choice].desc, "...") != NULL);
    CHECK_STR(note_drawn, "Press the new button");
    press(1, "NONE");
    frame(NOTHING);
    press(1, "Y");
    frame(NOTHING);
    CHECK_STR(note_drawn, "Press the new button");
    press(1, "NONE");
    was = clicks;
    frame(NOTHING);
    CHECK_EQ(clicks, was + 1);
    CHECK_EQ(gdl_buttons_capture_row(), -1);
    CHECK_STR(note_drawn, "");
    CHECK_STR(pad_text(1, ROW_DPAD_RIGHT), "Y");
    CHECK_STR(pad_text(1, ROW_Y), "Dpad right");
    /* Shown at once, on both lines, and kept though the page is still up:
     * a game closed there (Android's Recents) doesn't lose it. */
    check_line(1, ROW_DPAD_RIGHT, menu->entries[menu->choice].desc);
    go_to(ROW_Y);
    check_line(1, ROW_Y, menu->entries[menu->choice].desc);
    restart();
    CHECK_STR(pad_text(1, ROW_DPAD_RIGHT), "Y");
    CHECK_STR(pad_text(1, ROW_Y), "Dpad right");
    CHECK_STR(pad_text(0, ROW_Y), "Y");

    /* Nobody presses anything: a buzz, a word on it for a while, and the
     * button as it was. */
    go_to(ROW_START);
    frame(PRESS_A);
    was = buzzes;
    for (i = 0; i < 400 && gdl_buttons_capture_row() >= 0; i++)
        frame(NOTHING);
    CHECK_EQ(gdl_buttons_capture_row(), -1);
    CHECK_EQ(buzzes, was + 1);
    CHECK_STR(note_drawn, "Nothing pressed, unchanged");
    for (i = 0; i < 200 && note_drawn[0]; i++)
        frame(NOTHING);
    CHECK_EQ(note_drawn[0], 0);
    CHECK_STR(pad_text(1, ROW_START), "Start");
    check_line(1, ROW_START, menu->entries[menu->choice].desc);

    /* Reset is the last line, for this player, and kept too. */
    frame(PRESS_B);
    open_page(1);
    CHECK_EQ(top + menu->choice - 1, 0);
    go_to(gdl_buttons_rows(1) + 1);
    CHECK_STR(menu->entries[menu->choice].desc, "Reset");
    frame(PRESS_A);
    CHECK_STR(pad_text(1, ROW_DPAD_RIGHT), "Dpad right");
    restart();
    CHECK_STR(pad_text(1, ROW_Y), "Y");
    CHECK_STR(pad_text(1, ROW_A), "A");
}

static void pictures(void)
{
    static const struct {
        const char *word, *value;
        int on;
    } next[3] = {{"Switch", "switch", 1}, {"Auto", "auto", 0}, {"Xbox", "xbox", 0}};
    const char *s;
    int i, line;

    /* From a computer's default, Xbox: each choice shown at once in the
     * line, in the buttons' names and in the game's own pictures and words
     * alike, and kept. With no pad in hand Auto is the Xbox's. */
    gdl_glyphs_choose("xbox");
    open_page(0);
    line = gdl_buttons_rows(0);
    for (i = 0; i < 3; i++) {
        go_to(line);
        frame(PRESS_A);
        CHECK_EQ(gdl_buttons_capture_row(), -1);
        s = menu->entries[menu->choice].desc;
        CHECK_STR(column(&s), "Pictures");
        CHECK_STR(column(&s), next[i].word);
        CHECK_STR(gdl_glyphs_value(), next[i].value);
        CHECK_STR(gdl_setting_saved("GDL_GLYPHS"), next[i].value);
        CHECK_EQ(gdl_button_glyphs_on(), next[i].on);
        CHECK_EQ(gdl_button_words_on(), next[i].on);
        go_to(0);
        s = menu->entries[menu->choice].desc;
        CHECK_STR(column(&s), next[i].on ? "B" : "A");
    }
}

static void lan_game(void)
{
    /* The buttons can be looked at, not changed: a word why, nothing waits
     * and Reset does nothing. */
    restart();
    CHECK_EQ(gdl_buttons_save(0), 0);
    open_page(0);
    in_session = 1;
    frame(PRESS_A);
    CHECK_EQ(gdl_buttons_capture_row(), -1);
    CHECK_STR(note_drawn, "Buttons change outside LAN games");
    go_to(gdl_buttons_rows(0) + 1);
    frame(PRESS_A);
    CHECK_EQ(gdl_buttons_save(0), 0);
    /* The pictures can, on the console of the player whose menu it is: the
     * others run the same menu. */
    go_to(gdl_buttons_rows(0));
    mine = 0;
    frame(PRESS_A);
    CHECK_STR(gdl_glyphs_value(), "xbox");
    mine = 1;
    frame(PRESS_A);
    CHECK_STR(gdl_glyphs_value(), "switch");
    in_session = 0;
}

/* The Controls menu gets one Buttons line after its own, however often a
 * menu is opened. */
static void entry(void)
{
    gdl_btn_menu_install();
    gdl_btn_menu_install();
    CHECK_STR(controls_options.entries[0].desc, "Look");
    CHECK_STR(controls_options.entries[1].desc, "Auto Attack");
    CHECK_STR(controls_options.entries[2].desc, "Buttons");
    CHECK_EQ(controls_options.entries[2].arg, GDL_BTN_ARG);
    CHECK(controls_options.entries[3].desc == NULL);
    CHECK_EQ(gdl_btn_options.mode, GDL_BTN_MODE);
}

int main(int argc, char **argv)
{
    char ini[GDL_PATH_MAX + 16];

    (void)argc;
    (void)argv;
    game_controls[0].desc = look;
    game_controls[1].desc = autoattack;
    controls_options.entries = game_controls;
    /* The scroll the page takes from the Audio menu, in the middle. */
    audio_options.x = 110;
    audio_options.blitx = -1;
    audio_options.blitw = 420;
    audio_options.blity = 30;
    audio_options.blith = 320;
    audio_options.msgy = 330;
    audio_options.flags = 7;
    snprintf(ini, sizeof ini, "%s/gdl.ini", test_make_root("buttons-menu"));
    test_setenv("GDL_CONFIG", ini);
    test_write(ini, "", 0);
    gdl_config_load();
    gdl_clock_init(1);
    press(0, "NONE");
    entry();
    every_line(0);
    every_line(1);
    change_one();
    pictures();
    lan_game();
    gdl_host_remove_tree(test_root);
    return check_result("buttons_menu");
}
