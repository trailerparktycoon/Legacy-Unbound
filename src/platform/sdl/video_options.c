/* The [video] settings for the game's Options > Graphics page
 * (gdl_video_options.h). The table holds each option's gdl.ini values in
 * the order the page steps through them, the words the page shows for
 * them, and whether the renderer takes a change at once.
 *
 * Live: the internal resolution (gl_d3d.c reads gdl_config.scale at every
 * present), the aspect (gdl_d3d_present), the screen filter, fullscreen
 * and vsync. Restart-only: 60 fps interpolation (d3d_interp.c and the
 * timer decide it once), MSAA and anisotropy (the back buffer and the
 * samplers are made at start), and the HD texture pack (the textures the
 * game has loaded stay as they were uploaded). */
#include "gdl_video_options.h"

#include "gdl_platform.h"

#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct Choice {
    const char *value; /* in gdl.ini */
    const char *word;  /* on the page */
} Choice;

typedef struct Option {
    const char *label;
    const char *env;
    const Choice *choices;
    int n;
    int restart;
    /* The running game's choice, as an index into choices (-1: none of
     * them, the file's own value is shown). */
    int (*running)(const struct Option *o);
    void (*apply)(const char *value);
} Option;

/* The choice whose number is the largest at or below n (else the first). */
static int find_number(const Option *o, int n)
{
    int i, best = 0;

    for (i = 0; i < o->n; i++)
        if (atoi(o->choices[i].value) <= n)
            best = i;
    return best;
}

static const Choice interpolate_choices[] = {{"1", "60 fps"}, {"0", "30 fps"}};
static int interpolate_running(const Option *o)
{
    (void)o;
    return gdl_config.interpolate ? 0 : 1;
}

#ifdef __SWITCH__
static const Choice scale_choices[] = {{"0", "Auto"}, {"1", "1x"}, {"2", "2x"}, {"3", "3x"}};
#else
static const Choice scale_choices[] = {{"0", "Auto"}, {"1", "1x"}, {"2", "2x"}, {"3", "3x"},
                                       {"4", "4x"},   {"6", "6x"}, {"8", "8x"}};
#endif
static int scale_running(const Option *o)
{
    return find_number(o, gdl_config.scale);
}
static void scale_apply(const char *v)
{
    gdl_config.scale = atoi(v);
}

/* On: as wide as the window (Hor+); Off: the original 4:3. stretch or a
 * fixed W:H from the file shows as it is (W/H) until stepped; the page
 * doesn't offer them. */
static const Choice aspect_choices[] = {{"auto", "On"}, {"4:3", "Off"}};
static int aspect_running(const Option *o)
{
    (void)o;
    if (gdl_config.aspect_auto)
        return 0;
    if (!gdl_config.stretch && gdl_config.aspect == 0.0f)
        return 1;
    return -1;
}
static void aspect_apply(const char *v)
{
    gdl_config_set_aspect(v);
}

static const Choice filter_choices[] = {{"linear", "Smooth"}, {"nearest", "Sharp"}};
static int filter_running(const Option *o)
{
    (void)o;
    return gdl_config.filter_nearest ? 1 : 0;
}
static void filter_apply(const char *v)
{
    gdl_config.filter_nearest = strcmp(v, "nearest") == 0;
}

static const Choice msaa_choices[] = {{"0", "Off"}, {"2", "2x"}, {"4", "4x"}, {"8", "8x"}};
static int msaa_running(const Option *o)
{
    return find_number(o, gdl_config.msaa);
}

static const Choice aniso_choices[] = {{"1", "Off"}, {"2", "2x"}, {"4", "4x"}, {"8", "8x"}, {"16", "16x"}};
static int aniso_running(const Option *o)
{
    return find_number(o, gdl_config.anisotropy);
}

#ifndef __SWITCH__
static const Choice onoff_choices[] = {{"1", "On"}, {"0", "Off"}};
static int fullscreen_running(const Option *o)
{
    (void)o;
    return gdl_platform_fullscreen() ? 0 : 1;
}
static void fullscreen_apply(const char *v)
{
    gdl_platform_set_fullscreen(atoi(v));
}
static int vsync_running(const Option *o)
{
    (void)o;
    return gdl_config.vsync ? 0 : 1;
}
static void vsync_apply(const char *v)
{
    gdl_config.vsync = atoi(v) != 0 && !gdl_config.headless;
    gdl_platform_set_vsync(gdl_config.vsync);
    /* Off, the swap interval goes back to what gdl_platform_init set, as
     * a run that starts with vsync off has it. */
    if (!gdl_config.vsync && !gdl_config.headless)
        SDL_GL_SetSwapInterval(1);
}
#endif

/* The HD texture pack (docs/hd-textures.md), from the next start. */
static const Choice hd_choices[] = {{"auto", "On"}, {"off", "Off"}};
static int hd_running(const Option *o)
{
    (void)o;
    return gdl_hd_textures_off() ? 1 : 0;
}

#define N(a) ((int)(sizeof(a) / sizeof((a)[0])))

static const Option options[] = {
    {"Frame Rate", "GDL_INTERPOLATE", interpolate_choices, N(interpolate_choices), 1, interpolate_running, NULL},
    {"Resolution", "GDL_SCALE", scale_choices, N(scale_choices), 0, scale_running, scale_apply},
    {"Widescreen", "GDL_ASPECT", aspect_choices, N(aspect_choices), 0, aspect_running, aspect_apply},
#ifndef __SWITCH__
    {"Fullscreen", "GDL_FULLSCREEN", onoff_choices, N(onoff_choices), 0, fullscreen_running, fullscreen_apply},
    {"Vsync", "GDL_VSYNC", onoff_choices, N(onoff_choices), 0, vsync_running, vsync_apply},
#endif
    {"Anti Aliasing", "GDL_MSAA", msaa_choices, N(msaa_choices), 1, msaa_running, NULL},
    {"Anisotropic Filter", "GDL_ANISOTROPY", aniso_choices, N(aniso_choices), 1, aniso_running, NULL},
    {"Screen Filter", "GDL_FILTER", filter_choices, N(filter_choices), 0, filter_running, filter_apply},
    {"HD Textures", "GDL_HD_TEXTURES", hd_choices, N(hd_choices), 1, hd_running, NULL},
};
#define NOPTIONS N(options)

static struct {
    int cur;     /* the page's choice; -1 shows other_value */
    int running; /* the running game's choice when the page opened */
    int changed; /* stepped since the page opened */
    char other_value[32];
} state[NOPTIONS];
static int started;

int gdl_video_option_count(void)
{
    return NOPTIONS;
}

const char *gdl_video_option_label(int i)
{
    return i >= 0 && i < NOPTIONS ? options[i].label : "";
}

const char *gdl_video_option_value(int i)
{
    if (i < 0 || i >= NOPTIONS)
        return "";
    return state[i].cur >= 0 ? options[i].choices[state[i].cur].word : state[i].other_value;
}

int gdl_video_option_restart(int i)
{
    return i >= 0 && i < NOPTIONS && options[i].restart;
}

int gdl_video_option_pending(int i)
{
    return i >= 0 && i < NOPTIONS && options[i].restart && state[i].cur != state[i].running;
}

void gdl_video_options_open(void)
{
    int i;

    for (i = 0; i < NOPTIONS; i++) {
        const Option *o = &options[i];
        int run = o->running(o);
        /* A restart-only option keeps what the page chose earlier this
         * run, so a pending change still shows; the rest show the game. */
        if (!started || !o->restart || !state[i].changed) {
            state[i].cur = run;
            state[i].running = run;
        }
        if (!started) {
            const char *v = gdl_setting(o->env);
            char *c;
            snprintf(state[i].other_value, sizeof state[i].other_value, "%s", v ? v : "");
            for (c = state[i].other_value; *c; c++)
                if (*c == ':') /* the font has no ':' */
                    *c = '/';
        }
        if (!o->restart)
            state[i].changed = 0;
    }
    started = 1;
}

void gdl_video_option_step(int i, int dir)
{
    const Option *o;
    int c;

    if (i < 0 || i >= NOPTIONS)
        return;
    o = &options[i];
    c = state[i].cur;
    if (c < 0)
        c = 0;
    else
        c = (c + (dir < 0 ? o->n - 1 : 1)) % o->n;
    state[i].cur = c;
    state[i].changed = 1;
    if (o->apply)
        o->apply(o->choices[c].value);
    fprintf(stderr, "gdl: graphics: %s %s%s\n", o->label, o->choices[c].word,
            o->restart && c != state[i].running ? " (after a restart)" : "");
}

int gdl_video_options_close(void)
{
    int i, saved = 0, failed = 0;

    for (i = 0; i < NOPTIONS; i++) {
        const Option *o = &options[i];
        const char *v;
        if (!state[i].changed || state[i].cur < 0)
            continue;
        v = o->choices[state[i].cur].value;
        if (!o->restart)
            state[i].changed = 0;
        if (!gdl_config_path()[0]) {
            failed = 1;
            continue;
        }
        if (gdl_setting_save(o->env, v) == 0)
            saved++;
        else
            failed = 1;
        /* The environment wins over the file at the next start. */
        if (getenv(o->env) && *getenv(o->env))
            fprintf(stderr, "gdl: graphics: %s is set in the environment, which wins over gdl.ini\n", o->env);
    }
    if (saved)
        fprintf(stderr, "gdl: graphics: %d setting%s saved to %s\n", saved, saved == 1 ? "" : "s",
                gdl_config_path());
    if (failed && !gdl_config_path()[0])
        fprintf(stderr, "gdl: graphics: no settings file (headless without GDL_CONFIG); nothing saved\n");
    return failed && !saved ? -1 : saved;
}
