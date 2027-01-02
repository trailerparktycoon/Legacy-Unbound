/* A settings file (gdl.ini) as another platform's build writes and reads
 * it, for the old saves (docs/old-saves.md): src/platform/sdl/config.c with
 * that platform's macro (AS_SWITCH, AS_ANDROID or AS_MAC; none for Windows
 * and Linux) in place of this machine's. tools/scripts/old_saves.py builds
 * it inside a release's own source to write that release's files, and the
 * check builds it with today's to read them. GDL_CONFIG names the file.
 *
 *   new            a first start, which writes every setting's default
 *   change         every setting changed, as the launcher and the game's
 *                  Options save them
 *   read <out>     a start with the file: every setting's text, then what
 *                  the build makes of them */
#include "gdl_platform.h"
#include "gdl_server.h"
#if __has_include("gdl_portable.h")
#include "gdl_portable.h"
#endif
#if __has_include("gdl_replace.h")
#include "gdl_replace.h"
#endif
#include "xapi_internal.h"

#include <SDL.h>
#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

/* Every header config.c reads is in already, with this machine's macros. */
#undef __APPLE__
#undef __ANDROID__
#undef __SWITCH__
#if defined(AS_SWITCH)
#define __SWITCH__ 1
#elif defined(AS_ANDROID)
#define __ANDROID__ 1
#elif defined(AS_MAC)
#define __APPLE__ 1
#endif
#include "sdl/config.c"

/* config.c's names are in this unit too, so the ones here start with old_. */

/* A choice other than the default for each setting. NULL: 1 for a 0, 0
 * for a 1. A new setting needs a line here. */
static const struct {
    const char *env, *value;
} old_choices[] = {
    {"GDL_DISC_PATH", "/games/discs/my own disc.iso"},
    {"GDL_FULLSCREEN", NULL},
    {"GDL_WIDTH", "1600"},
    {"GDL_HEIGHT", "900"},
    {"GDL_SCALE", "2"},
    {"GDL_FILTER", "nearest"},
    {"GDL_ANISOTROPY", "4"},
    {"GDL_MSAA", "2"},
    {"GDL_ASPECT", "16:9"},
    {"GDL_VSYNC", NULL},
    {"GDL_INTERPOLATE", NULL},
    {"GDL_HD_TEXTURES", "off"},
    {"GDL_HD_STYLE", "detailed"},
    {"GDL_MOVIES", NULL},
    {"GDL_VOLUME", "35"},
    {"GDL_NX_CPU_BOOST", NULL},
    {"GDL_RENDER_THREAD", NULL},
    {"GDL_PAD1_BUTTONS", "a=b; b=a"},
    {"GDL_PAD2_BUTTONS", "x=y, guide; y=x; lt=leftshoulder; white=lefttrigger"},
    {"GDL_PAD3_BUTTONS", "start=back; back=start"},
    {"GDL_PAD4_BUTTONS", "black=rightstick; rs=rightshoulder"},
    {"GDL_START_SCREEN", NULL},
    {"GDL_CONTROLS_SEEN", NULL},
    {"GDL_NET", "join"},
    {"GDL_NET_ADDRESS", "192.0.2.17"},
    {"GDL_NET_DELAY", "5"},
    {"GDL_NET_PORT", "50123"},
    {"GDL_NET_SERVER", "games.example.invalid:50124"},
    {"GDL_NET_TIMEOUT", "45"},
    {"GDL_UPDATE_CHECK", NULL},
    {"GDL_UPDATE_MODE", "notify"},
    {"GDL_UPDATE_URL", "https://updates.example.invalid/feed"},
    {"GDL_UPDATE_RESTART", NULL},
    {"GDL_REPORT_URL", "https://reports.example.invalid"},
    {"GDL_SYNC_KEY", "00001111222233334444"},
    {"GDL_SYNC_URL", "https://sync.example.invalid"},
};

/* The setting's other choice into out: 0 when the table has none. */
static int old_choice(const GdlSetting *s, char *out, size_t n)
{
    static int keys, buttons;
    size_t i;

    if (strncmp(s->env, "GDL_KEY_", 8) == 0) {
        /* One more key each, all different. */
        snprintf(out, n, "%s, F%d", s->def, ++keys);
        return 1;
    }
    if (strncmp(s->env, "GDL_BUTTON_", 11) == 0) {
        snprintf(out, n, buttons++ % 2 ? "%s, guide" : "guide, %s", s->def);
        return 1;
    }
    if (strcmp(s->env, "GDL_GLYPHS") == 0) {
        snprintf(out, n, "%s", strcmp(s->def, "switch") == 0 ? "xbox" : "switch");
        return 1;
    }
    for (i = 0; i < sizeof old_choices / sizeof old_choices[0]; i++)
        if (strcmp(old_choices[i].env, s->env) == 0) {
            snprintf(out, n, "%s", old_choices[i].value ? old_choices[i].value : strcmp(s->def, "1") == 0 ? "0" : "1");
            return 1;
        }
    fprintf(stderr, "settings: no other choice for %s\n", s->env);
    return 0;
}

static int old_change(void)
{
    char value[256];
    int i;

    for (i = 0; i < gdl_setting_count(); i++) {
        const GdlSetting *s = gdl_setting_at(i);
        if (strcmp(s->env, "GDL_SETTINGS_VERSION") == 0)
            continue;
        if (!old_choice(s, value, sizeof value) || strcmp(value, s->def) == 0 || gdl_setting_save(s->env, value) != 0)
            return 1;
    }
    return 0;
}

/* The game's controls, and what gives each of them. */
static const char *const old_controls[] = {
    "a",  "b",    "x",     "y",    "black", "white", "lt",  "rt",  /* GdlPadState's analog buttons */
    "up", "down", "left",  "right", "start", "back", "ls",  "rs",  /* its button bits */
    "lx-", "lx+", "ly-", "ly+", "rx-", "rx+", "ry-", "ry+",
};
#define OLD_CONTROLS ((int)(sizeof old_controls / sizeof old_controls[0]))
static char old_given_by[OLD_CONTROLS][96];

/* A pad's input or a key, held alone, gave st: noted by the controls it
 * gives. */
static void old_note(const GdlPadState *st, const char *what, int id)
{
    const int16_t sticks[4] = {st->lx, st->ly, st->rx, st->ry};
    int i;

    for (i = 0; i < OLD_CONTROLS; i++) {
        size_t n = strlen(old_given_by[i]);
        int on = i < 8    ? st->analog[i] != 0
                 : i < 16 ? st->buttons >> (i - 8) & 1
                          : (i & 1 ? 1 : -1) * sticks[(i - 16) / 2] > 0;
        if (on)
            snprintf(old_given_by[i] + n, sizeof old_given_by[i] - n, "%s%s%d", n ? "," : "", what, id);
    }
}

static void old_print_controls(FILE *f, const char *of)
{
    int i;

    fprintf(f, "%s =", of);
    for (i = 0; i < OLD_CONTROLS; i++)
        if (old_given_by[i][0])
            fprintf(f, " %s:%s", old_controls[i], old_given_by[i]);
    fprintf(f, "\n");
    memset(old_given_by, 0, sizeof old_given_by);
}

static int old_read(const char *out)
{
    FILE *f = fopen(out, "wb");
    int i, p;

    if (!f)
        return 1;
    fprintf(f, "[settings]\n");
    for (i = 0; i < gdl_setting_count(); i++) {
        const GdlSetting *s = gdl_setting_at(i);
        fprintf(f, "%s.%s = %s\n", s->section, s->key, gdl_setting_saved(s->env));
    }
    fprintf(f, "[used]\n");
    fprintf(f, "fixed_clock = %d\n", gdl_config.fixed_clock);
    fprintf(f, "width = %d\nheight = %d\n", gdl_config.width, gdl_config.height);
    fprintf(f, "fullscreen = %d\n", gdl_config.fullscreen);
    fprintf(f, "scale = %d\n", gdl_config.scale);
    fprintf(f, "filter_nearest = %d\n", gdl_config.filter_nearest);
    fprintf(f, "aspect = %.3f\n", gdl_config.aspect);
    fprintf(f, "stretch = %d\naspect_auto = %d\n", gdl_config.stretch, gdl_config.aspect_auto);
    fprintf(f, "volume = %d\n", gdl_config.volume);
    fprintf(f, "vsync = %d\n", gdl_config.vsync);
    fprintf(f, "anisotropy = %d\nmsaa = %d\n", gdl_config.anisotropy, gdl_config.msaa);
    fprintf(f, "interpolate = %d\n", gdl_config.interpolate);
    fprintf(f, "net = %d\n", gdl_config.net);
    fprintf(f, "net_server = %s\n", gdl_net_server() ? gdl_net_server() : "");
    /* Every pad input and every key, one at a time. */
    for (p = 0; p < 4; p++) {
        char of[32];
        for (i = 0; i < GDL_PHYS_BUTTONS + GDL_PHYS_AXES; i++) {
            int axis = i >= GDL_PHYS_BUTTONS, id = axis ? i - GDL_PHYS_BUTTONS : i;
            GdlPhys ph;
            GdlPadState st;
            memset(&ph, 0, sizeof ph);
            memset(&st, 0, sizeof st);
            (axis ? ph.axis : ph.button)[id] = 255;
            gdl_bind_pad(p, &ph, &st);
            old_note(&st, axis ? "axis" : "button", id);
        }
        snprintf(of, sizeof of, "player%d_pad", p + 1);
        old_print_controls(f, of);
    }
    for (i = 0; i < SDL_NUM_SCANCODES; i++) {
        static uint8_t held[SDL_NUM_SCANCODES];
        GdlPadState st;
        memset(&st, 0, sizeof st);
        held[i] = 1;
        gdl_bind_keys(held, SDL_NUM_SCANCODES, 0, &st);
        held[i] = 0;
        old_note(&st, "", i);
    }
    old_print_controls(f, "player1_keys");
    return fclose(f) != 0;
}

int main(int argc, char **argv)
{
    const char *what = argc > 1 ? argv[1] : "";

    gdl_config_load();
    if (!gdl_config_path()[0])
        return 1;
    if (strcmp(what, "new") == 0)
        return 0;
    if (strcmp(what, "change") == 0)
        return old_change();
    if (strcmp(what, "read") == 0 && argc == 3)
        return old_read(argv[2]);
    return 2;
}
