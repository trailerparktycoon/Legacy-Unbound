/* The game's Options > Graphics page as a player uses it
 * (src/platform/sdl/video_options.c): stepping a line left or right goes
 * through every choice this device is offered and back to the first, each
 * choice does what its words say, at once or from the next start, and is
 * what the page shows when the game starts again. platform_config covers
 * the page's basics (what is pending, no HD pack, the caps' first case).
 *
 *     platform_video_options <scratch folder>
 *
 * video_options.c is included, with the settings file's own code
 * (config.c) behind it and stand-ins for the window. */
#include "../../xdk/xapi/tests/check.h"
#include "gdl_platform.h"
#include "gdl_video_options.h"

#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The window, the display and the HD pack, as platform.c and gl_d3d.c
 * have them. */
static int screen_h, full, vsync_on, swap_interval, hd_off;

int gdl_platform_screen_height(void)
{
    return screen_h;
}
int gdl_platform_fullscreen(void)
{
    return full;
}
void gdl_platform_set_fullscreen(int on)
{
    full = on != 0;
}
uint64_t gdl_platform_set_vsync(int on)
{
    vsync_on = on;
    swap_interval = on ? 2 : 0;
    return on ? 33333 : 0;
}
int gdl_hd_textures_off(void)
{
    return hd_off;
}

static int save_fails; /* the settings file can't be written */
static int page_save(const char *env, const char *value)
{
    return save_fails ? -1 : gdl_setting_save(env, value);
}
static int page_swap_interval(int n)
{
    swap_interval = n;
    return 0;
}
#define gdl_setting_save page_save
#define SDL_GL_SetSwapInterval page_swap_interval
#include "../video_options.c"
#undef gdl_setting_save
#undef SDL_GL_SetSwapInterval

static char ini[1100];

static void set_env(const char *name, const char *value)
{
#ifdef _WIN32
    char buf[1200];
    snprintf(buf, sizeof buf, "%s=%s", name, value);
    _putenv(buf);
#else
    setenv(name, value, 1);
#endif
}

/* The game closed and started again: the file read anew, the window and
 * the renderer from what it says, the page as at its first opening. */
static void restart(void)
{
    memset(state, 0, sizeof state);
    started = 0;
    gdl_config_load();
    gdl_config_apply_caps(screen_h, 16384);
    full = gdl_config.fullscreen;
    vsync_on = gdl_config.vsync;
    swap_interval = 1;
    hd_off = strcmp(gdl_setting_or_default("GDL_HD_TEXTURES"), "off") == 0;
    gdl_video_options_open();
}

static int line_of(const char *label)
{
    int i;

    for (i = 0; i < gdl_video_option_count(); i++)
        if (strcmp(gdl_video_option_label(i), label) == 0)
            return i;
    fprintf(stderr, "no line %s\n", label);
    CHECK(!"every line is on a desktop's page");
    return 0;
}

static int shows(const char *label, const char *want)
{
    const char *v = gdl_video_option_value(line_of(label));

    if (strcmp(v, want) == 0)
        return 1;
    fprintf(stderr, "%s shows \"%s\", not \"%s\"\n", label, v, want);
    return 0;
}

static int saved_is(const char *env, const char *want)
{
    const char *v = gdl_setting_saved(env);

    if (v && strcmp(v, want) == 0)
        return 1;
    fprintf(stderr, "%s = \"%s\" in the file, not \"%s\"\n", env, v ? v : "(none)", want);
    return 0;
}

/* What the running game does with an option, as the file writes it. */
static const char *in_effect(const char *env)
{
    static char buf[16];

    if (strcmp(env, "GDL_INTERPOLATE") == 0)
        return gdl_config.interpolate ? "1" : "0";
    if (strcmp(env, "GDL_ASPECT") == 0)
        return gdl_config.stretch || gdl_config.aspect > 0.0f ? "other" : gdl_config.aspect_auto ? "auto" : "4:3";
    if (strcmp(env, "GDL_FULLSCREEN") == 0)
        return full ? "1" : "0";
    if (strcmp(env, "GDL_VSYNC") == 0)
        return vsync_on && gdl_config.vsync ? "1" : !vsync_on && !gdl_config.vsync ? "0" : "half";
    if (strcmp(env, "GDL_FILTER") == 0)
        return gdl_config.filter_nearest ? "nearest" : "linear";
    if (strcmp(env, "GDL_HD_TEXTURES") == 0)
        return hd_off ? "off" : "auto";
    snprintf(buf, sizeof buf, "%d",
             strcmp(env, "GDL_SCALE") == 0  ? gdl_config.scale
             : strcmp(env, "GDL_MSAA") == 0 ? gdl_config.msaa
                                            : gdl_config.anisotropy);
    return buf;
}

/* Every line on a 1440p desktop: its choices in the order a press to the
 * right goes through them, in the page's words and the file's. */
#define MAX_CHOICES 8
static const struct Line {
    const char *label, *env;
    int restart;
    struct {
        const char *word, *value;
    } c[MAX_CHOICES];
} page[] = {
    {"Frame Rate", "GDL_INTERPOLATE", 1, {{"60 fps", "1"}, {"30 fps", "0"}}},
    {"Resolution", "GDL_SCALE", 0,
     {{"Auto", "0"}, {"640x480", "1"}, {"1280x960", "2"}, {"1920x1440", "3"}, {"2560x1920", "4"}, {"3840x2880", "6"}}},
    {"Widescreen", "GDL_ASPECT", 0, {{"On", "auto"}, {"Off", "4:3"}}},
    {"Fullscreen", "GDL_FULLSCREEN", 0, {{"On", "1"}, {"Off", "0"}}},
    {"Vsync", "GDL_VSYNC", 0, {{"On", "1"}, {"Off", "0"}}},
    {"Anti Aliasing", "GDL_MSAA", 0, {{"Off", "0"}, {"2x", "2"}, {"4x", "4"}, {"8x", "8"}}},
    {"Anisotropy", "GDL_ANISOTROPY", 0, {{"Off", "1"}, {"2x", "2"}, {"4x", "4"}, {"8x", "8"}, {"16x", "16"}}},
    {"Screen Filter", "GDL_FILTER", 0, {{"Smooth", "linear"}, {"Sharp", "nearest"}}},
    {"HD Textures", "GDL_HD_TEXTURES", 1, {{"On", "auto"}, {"Off", "off"}}},
};
#define LINES ((int)(sizeof page / sizeof page[0]))

/* From each choice, a press right shows the next and a press left the one
 * before, round the ends. The choice is in the file at once, in the game
 * at once or (where the page says so) not before a restart, and after one
 * the page shows it with nothing pending. No other line moves. */
static void test_every_choice(void)
{
    int k, n, c, dir, other;

    CHECK_EQ(gdl_video_option_count(), LINES);
    for (k = 0; k < LINES; k++) {
        const struct Line *l = &page[k];
        int i = line_of(l->label);
        for (n = 0; n < MAX_CHOICES && l->c[n].word; n++)
            ;
        CHECK_EQ(gdl_video_option_restart(i), l->restart);
        for (c = 0; c < n; c++)
            for (dir = -1; dir <= 1; dir += 2) {
                int to = (c + n + dir) % n;
                char was[LINES][32];
                CHECK(gdl_setting_save(l->env, l->c[c].value) == 0);
                restart();
                CHECK(shows(l->label, l->c[c].word) && !gdl_video_option_pending(i));
                for (other = 0; other < LINES; other++)
                    snprintf(was[other], sizeof was[other], "%s", gdl_setting_saved(page[other].env));
                gdl_video_option_step(i, dir);
                CHECK(shows(l->label, l->c[to].word));
                CHECK(saved_is(l->env, l->c[to].value));
                CHECK(strcmp(in_effect(l->env), l->c[l->restart ? c : to].value) == 0);
                CHECK_EQ(gdl_video_option_pending(i), l->restart);
                for (other = 0; other < LINES; other++)
                    if (other != k)
                        CHECK(saved_is(page[other].env, was[other]));
                CHECK_EQ(gdl_video_options_close(), 1);
                restart();
                CHECK(shows(l->label, l->c[to].word) && strcmp(in_effect(l->env), l->c[to].value) == 0);
                CHECK(!gdl_video_option_pending(i));
            }
        CHECK(gdl_setting_save(l->env, gdl_setting_default(l->env)) == 0);
    }
    /* A restart-only line put back to what the game runs has nothing to
     * restart for. */
    restart();
    gdl_video_option_step(line_of("Frame Rate"), 1);
    CHECK(gdl_video_option_pending(line_of("Frame Rate")));
    gdl_video_option_step(line_of("Frame Rate"), 1);
    CHECK(!gdl_video_option_pending(line_of("Frame Rate")));
    /* Vsync off leaves the swap as a game started without it has it. */
    CHECK(gdl_setting_save("GDL_VSYNC", "1") == 0);
    restart();
    gdl_video_option_step(line_of("Vsync"), 1);
    CHECK(!vsync_on && swap_interval == 1);
    gdl_video_option_step(line_of("Vsync"), 1);
    CHECK(vsync_on && swap_interval == 2);
}

/* Resolution stops at what each screen is offered, both ways round, and
 * follows the window to another screen while the file keeps the choice. */
static void test_screens(void)
{
    static const struct {
        int h, highest;
        const char *top; /* in pixels, on a 16:9 screen (852 across at 1x) */
    } t[] = {{720, 3, "2556x1440"}, {800, 3, "2556x1440"}, {1080, 4, "3408x1920"}, {1440, 6, "5112x2880"},
             {2160, 8, "6816x3840"}};
    int i, k, res = line_of("Resolution");

    gdl_video_view_w = 852;
    for (k = 0; k < (int)(sizeof t / sizeof t[0]); k++) {
        int steps = 0;
        screen_h = t[k].h;
        CHECK(gdl_setting_save("GDL_SCALE", "0") == 0);
        restart();
        gdl_video_option_step(res, -1);
        CHECK(gdl_config.scale == t[k].highest && shows("Resolution", t[k].top));
        gdl_video_option_step(res, 1);
        CHECK(gdl_config.scale == 0 && shows("Resolution", "Auto"));
        do {
            int was = gdl_config.scale;
            gdl_video_option_step(res, 1);
            CHECK(gdl_config.scale <= t[k].highest && (gdl_config.scale > was || gdl_config.scale == 0));
        } while (gdl_config.scale != 0 && ++steps < 10);
        CHECK_EQ(steps, t[k].highest <= 4 ? t[k].highest : t[k].highest == 6 ? 5 : 6);
    }
    /* 8x chosen on a 4K TV; the window goes to the laptop's 1080p screen
     * and back. */
    for (i = 0; i < 8 && gdl_config.scale != 8; i++)
        gdl_video_option_step(res, 1);
    CHECK(gdl_config.scale == 8);
    gdl_video_options_close();
    screen_h = 1080;
    gdl_video_options_open();
    CHECK(gdl_config.scale == 4 && shows("Resolution", "3408x1920") && saved_is("GDL_SCALE", "8"));
    gdl_video_options_close();
    screen_h = 2160;
    gdl_video_options_open();
    CHECK(gdl_config.scale == 8 && shows("Resolution", "6816x3840") && saved_is("GDL_SCALE", "8"));
    gdl_video_view_w = 0;
    screen_h = 1440;
    CHECK(gdl_setting_save("GDL_SCALE", "0") == 0);
}

/* Values the page doesn't write, from a file edited by hand. The game runs
 * with them until the line is stepped; a step goes to the next choice up
 * or down from there. */
static void test_odd_values(void)
{
    static const struct {
        const char *label, *env, *value, *left, *right;
    } t[] = {
        {"Resolution", "GDL_SCALE", "5", "3", "6"},   {"Anti Aliasing", "GDL_MSAA", "3", "0", "4"},
        {"Anti Aliasing", "GDL_MSAA", "16", "4", "0"}, /* lowered to 8x, the last */
        {"Anisotropy", "GDL_ANISOTROPY", "3", "1", "4"}, {"Anisotropy", "GDL_ANISOTROPY", "12", "4", "16"},
        {"Widescreen", "GDL_ASPECT", "21:9", "auto", "auto"}, {"Widescreen", "GDL_ASPECT", "stretch", "auto", "auto"},
        {"Screen Filter", "GDL_FILTER", "SHARP", "linear", "linear"},
    };
    int k, dir;

    for (k = 0; k < (int)(sizeof t / sizeof t[0]); k++) {
        int i = line_of(t[k].label);
        for (dir = -1; dir <= 1; dir += 2) {
            CHECK(gdl_setting_save(t[k].env, t[k].value) == 0);
            restart();
            CHECK_EQ(gdl_video_options_close(), 0); /* only looked at: nothing is written */
            if (strcmp(t[k].value, "16"))
                CHECK(saved_is(t[k].env, t[k].value));
            gdl_video_options_open();
            gdl_video_option_step(i, dir);
            CHECK(saved_is(t[k].env, dir < 0 ? t[k].left : t[k].right));
            CHECK(strcmp(in_effect(t[k].env), dir < 0 ? t[k].left : t[k].right) == 0);
        }
        CHECK(gdl_setting_save(t[k].env, gdl_setting_default(t[k].env)) == 0);
    }
    CHECK(gdl_setting_save("GDL_ASPECT", "2.35:1") == 0);
    restart();
    CHECK(shows("Widescreen", "2.35/1")); /* the game's font has no ':' */
    CHECK(gdl_setting_save("GDL_ASPECT", "auto") == 0);
}

/* A change the file can't take is made in the game all the same, and
 * written when the page closes if it can be then. With no file at all (a
 * headless run) closing says nothing was saved. */
static void test_unsaved(void)
{
    int aa = line_of("Anti Aliasing");

    CHECK(gdl_setting_save("GDL_MSAA", "2") == 0);
    restart();
    save_fails = 1;
    gdl_video_option_step(aa, 1);
    CHECK(shows("Anti Aliasing", "4x") && gdl_config.msaa == 4 && saved_is("GDL_MSAA", "2"));
    CHECK_EQ(gdl_video_options_close(), -1);
    gdl_video_options_open();
    gdl_video_option_step(aa, 1);
    save_fails = 0;
    CHECK_EQ(gdl_video_options_close(), 1);
    CHECK(gdl_config.msaa == 8 && saved_is("GDL_MSAA", "8"));

    /* The environment's value wins again at the next start; the file has
     * the player's. */
    set_env("GDL_MSAA", "2");
    restart();
    gdl_video_option_step(aa, 1);
    CHECK(gdl_config.msaa == 4 && saved_is("GDL_MSAA", "4"));
    restart();
    CHECK(shows("Anti Aliasing", "2x") && saved_is("GDL_MSAA", "4"));
    set_env("GDL_MSAA", "");

    set_env("GDL_CONFIG", "");
    set_env("GDL_HEADLESS", "1");
    restart();
    gdl_video_option_step(aa, 1);
    CHECK(gdl_config.msaa == 2);
    CHECK_EQ(gdl_video_options_close(), -1);
    set_env("GDL_HEADLESS", "0");
    set_env("GDL_CONFIG", ini);
}

/* gdl_video_option_each_word, which the page sizes itself by
 * (src/game/gfx_menu.c): every word a line can show is among them, and the
 * game's font has every character of each. */
static const char *looked_for;
static int seen, bad_char;
static void word_seen(const char *word, void *ctx)
{
    (void)ctx;
    seen |= strcmp(word, looked_for) == 0;
    bad_char |= strspn(word, "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789/.,() ") != strlen(word);
}
static int hd_there;
static int hd_pack(void)
{
    return hd_there;
}
static void test_words(void)
{
    int i, c, view;

    gdl_video_hd_pack = hd_pack;
    screen_h = 2160;
    save_fails = 1; /* no file written at each step: only the words matter */
    for (view = 0; view < 2; view++) {
        gdl_video_view_w = view ? 1704 : 0;
        gdl_video_view_scale = view ? 5 : 0;
        for (hd_there = 0; hd_there < 2; hd_there++) {
            restart();
            for (i = 0; i < gdl_video_option_count(); i++)
                for (c = 0; c < MAX_CHOICES; c++) {
                    char shown[64];
                    snprintf(shown, sizeof shown, "%s", gdl_video_option_value(i));
                    looked_for = shown;
                    seen = 0;
                    gdl_video_option_each_word(i, word_seen, NULL);
                    if (!seen)
                        fprintf(stderr, "%s: \"%s\" is not one of its words\n", gdl_video_option_label(i), shown);
                    CHECK(seen);
                    word_seen(gdl_video_option_label(i), NULL);
                    gdl_video_option_step(i, 1);
                }
        }
    }
    CHECK(!bad_char);
    save_fails = 0;
    gdl_video_hd_pack = NULL;
    gdl_video_view_w = gdl_video_view_scale = 0;
    /* Past either end of the list there is nothing. */
    for (i = -1; i <= gdl_video_option_count(); i += gdl_video_option_count() + 1) {
        gdl_video_option_step(i, 1);
        gdl_video_option_each_word(i, word_seen, NULL);
        CHECK(!*gdl_video_option_label(i) && !*gdl_video_option_value(i) && !gdl_video_option_restart(i) &&
              !gdl_video_option_pending(i));
    }
}

int main(int argc, char **argv)
{
    int k;

    if (argc < 2) {
        fprintf(stderr, "usage: platform_video_options <scratch folder>\n");
        return 2;
    }
    snprintf(ini, sizeof ini, "%s/video-options.ini", argv[1]);
    remove(ini);
    set_env("GDL_CONFIG", ini);
    set_env("GDL_HEADLESS", "0");
    for (k = 0; k < gdl_setting_count(); k++)
        set_env(gdl_setting_at(k)->env, "");
    screen_h = 1440;
    restart();
    test_every_choice();
    test_screens();
    test_odd_values();
    test_unsaved();
    test_words();
    remove(ini);
    return check_result("platform_video_options");
}
