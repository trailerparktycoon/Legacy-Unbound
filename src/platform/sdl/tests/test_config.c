/* The settings file (src/platform/sdl/config.c): a new one is written with
 * every setting, its values are read back, the environment wins over it,
 * and a headless run neither reads nor writes one it wasn't given.
 *
 *     platform_config <scratch folder> */
#include "gdl_platform.h"
#include "gdl_server.h"
#include "gdl_video_options.h"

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

static void set_env(const char *name, const char *value)
{
    char buf[1100];
#ifdef _WIN32
    snprintf(buf, sizeof buf, "%s=%s", name, value);
    _putenv(buf);
#else
    (void)buf;
    if (*value)
        setenv(name, value, 1);
    else
        unsetenv(name);
#endif
}

static int file_has(const char *path, const char *text)
{
    static char buf[65536];
    size_t n;
    FILE *f = fopen(path, "r");

    if (!f)
        return 0;
    n = fread(buf, 1, sizeof buf - 1, f);
    buf[n] = 0;
    fclose(f);
    return strstr(buf, text) != NULL;
}

static int option_index(const char *label)
{
    int i;

    for (i = 0; i < gdl_video_option_count(); i++)
        if (strcmp(gdl_video_option_label(i), label) == 0)
            return i;
    return -1;
}

/* Options > Graphics (video_options.c): the page starts from the running
 * values, live ones apply at once, restart-only ones wait, and closing
 * writes the changed ones to the file. */
static void test_video_options(const char *path)
{
    int res = option_index("Resolution"), aa = option_index("Anti Aliasing");
    int wide = option_index("Widescreen");

    CHECK(res >= 0 && aa >= 0 && wide >= 0);
    if (res < 0 || aa < 0 || wide < 0)
        return;
    gdl_video_options_open();
    CHECK(strcmp(gdl_video_option_value(res), "3x") == 0);
    CHECK(strcmp(gdl_video_option_value(aa), "4x") == 0);
    CHECK(strcmp(gdl_video_option_value(wide), "16/9") == 0); /* not in the list */
    CHECK(!gdl_video_option_restart(res) && gdl_video_option_restart(aa));
    gdl_video_option_step(res, 1);
    CHECK(gdl_config.scale == 4); /* live */
    gdl_video_option_step(aa, 1);
    CHECK(strcmp(gdl_video_option_value(aa), "8x") == 0);
    CHECK(gdl_config.msaa == 4 && gdl_video_option_pending(aa)); /* after a restart */
    gdl_video_option_step(aa, -1);
    gdl_video_option_step(aa, -1);
    CHECK(strcmp(gdl_video_option_value(aa), "2x") == 0);
    gdl_video_option_step(wide, -1); /* from a W:H not in the list: the first */
    CHECK(strcmp(gdl_video_option_value(wide), "On") == 0 && gdl_config.aspect_auto);
    gdl_video_option_step(wide, -1); /* wraps */
    CHECK(strcmp(gdl_video_option_value(wide), "Off") == 0 && !gdl_config.aspect_auto &&
          !gdl_config.stretch && gdl_config.aspect == 0.0f);
    CHECK(gdl_video_options_close() == 3);
    CHECK(file_has(path, "scale = 4"));
    CHECK(file_has(path, "msaa = 2"));
    CHECK(file_has(path, "aspect = 4:3"));
    /* Opened again, the pending choice still shows. */
    gdl_video_options_open();
    CHECK(strcmp(gdl_video_option_value(aa), "2x") == 0 && gdl_video_option_pending(aa));
}

int main(int argc, char **argv)
{
    char path[1024];
    FILE *f;

    if (argc < 2) {
        fprintf(stderr, "usage: platform_config <scratch folder>\n");
        return 2;
    }
    snprintf(path, sizeof path, "%s/gdl.ini", argv[1]);
    remove(path);

    /* Headless with no GDL_CONFIG: no file at all, headless defaults. */
    set_env("GDL_HEADLESS", "1");
    set_env("GDL_CONFIG", "");
    set_env("GDL_USER_DIR", argv[1]);
    gdl_config_load();
    CHECK(gdl_config_path()[0] == 0);
    CHECK(gdl_config.width == 640 && gdl_config.height == 480);
    CHECK(gdl_config.scale == 1);
    CHECK(gdl_config.volume == 100);
    CHECK(!gdl_config.aspect_auto && gdl_config.aspect == 0.0f); /* the game's own 4:3 */
    /* The online server: the build's own when nothing names one, off
     * turning it off. */
    set_env("GDL_NET_SERVER", "");
    CHECK(gdl_net_server() && strcmp(gdl_net_server(), GDL_DEFAULT_SERVER) == 0);
    set_env("GDL_NET_SERVER", "localhost:47475");
    CHECK(gdl_net_server() && strcmp(gdl_net_server(), "localhost:47475") == 0);
    set_env("GDL_NET_SERVER", "off");
    CHECK(gdl_net_server() == NULL);
    set_env("GDL_NET_SERVER", "");
    CHECK((f = fopen(path, "r")) == NULL);
    if (f)
        fclose(f);

    /* A windowed run writes every setting at its default. */
    set_env("GDL_HEADLESS", "0");
    gdl_config_load();
    CHECK(strcmp(gdl_config_path(), path) == 0);
    CHECK(file_has(path, "[video]"));
#ifdef __APPLE__
#define SCALE_DEFAULT "3"
#else
#define SCALE_DEFAULT "0"
#endif
    CHECK(file_has(path, "scale = " SCALE_DEFAULT));
    CHECK(file_has(path, "aspect = auto"));
    CHECK(file_has(path, "[settings]"));
    CHECK(file_has(path, "version = 7"));
    CHECK(file_has(path, "delay = auto"));
    CHECK(file_has(path, "[audio]"));
    CHECK(file_has(path, "volume = 100"));
    CHECK(gdl_config.scale == atoi(SCALE_DEFAULT) && gdl_config.width == 0 && gdl_config.aspect_auto);
    CHECK(gdl_config_is_new());
#ifdef __APPLE__
    /* A Mac draws on a render thread by default. */
    CHECK(file_has(path, "render_thread = 1"));
    CHECK(strcmp(gdl_setting_or_default("GDL_RENDER_THREAD"), "1") == 0);
#endif

    /* The launcher's edits: one setting saved, the rest kept. Vsync is
     * on by default on a Mac, off on the PC. */
#ifdef __APPLE__
#define VSYNC_DEFAULT "1"
#define VSYNC_OTHER "0"
#else
#define VSYNC_DEFAULT "0"
#define VSYNC_OTHER "1"
#endif
    CHECK(strcmp(gdl_setting_saved("GDL_VSYNC"), VSYNC_DEFAULT) == 0);
    CHECK(gdl_setting_save("GDL_VSYNC", VSYNC_OTHER) == 0);
    CHECK(gdl_setting_save("GDL_NO_SUCH", "1") != 0);
    CHECK(file_has(path, "vsync = " VSYNC_OTHER));
    CHECK(file_has(path, "aspect = auto"));
    gdl_config_load();
    CHECK(!gdl_config_is_new());
    CHECK(gdl_config.vsync == (VSYNC_OTHER[0] == '1'));
    CHECK(gdl_setting_count() > 0 && strcmp(gdl_setting_at(1)->env, "GDL_FULLSCREEN") == 0);
    CHECK(gdl_config.scale == atoi(SCALE_DEFAULT) && gdl_config.width == 0 && gdl_config.aspect_auto);

    /* A version 1 file wrote the old default, 4:3, out: that becomes auto,
     * and the file says version 7. In a version 2 file 4:3 is a choice. */
    f = fopen(path, "w");
    CHECK(f != NULL);
    if (f) {
        fprintf(f, "[video]\naspect = 4:3\nscale = 2\n[net]\ndelay = 2\n");
        fclose(f);
    }
    gdl_config_load();
    CHECK(gdl_config.aspect_auto && gdl_config.scale == 2);
    CHECK(file_has(path, "aspect = auto"));
    CHECK(file_has(path, "delay = auto"));
    CHECK(file_has(path, "version = 7"));
    /* A version 2 file: its 4:3 is a choice, its delay of 2 the old
     * default (version 3 made auto the default). */
    f = fopen(path, "w");
    CHECK(f != NULL);
    if (f) {
        fprintf(f, "[settings]\nversion = 2\n[video]\naspect = 4:3\n[net]\ndelay = 2\n");
        fclose(f);
    }
    gdl_config_load();
    CHECK(!gdl_config.aspect_auto && gdl_config.aspect == 0.0f);
    CHECK(file_has(path, "aspect = 4:3"));
    CHECK(file_has(path, "delay = auto"));
    CHECK(file_has(path, "version = 7"));
    /* In a version 3 file a delay of 2 is a choice. */
    f = fopen(path, "w");
    CHECK(f != NULL);
    if (f) {
        fprintf(f, "[settings]\nversion = 3\n[net]\ndelay = 2\n");
        fclose(f);
    }
    gdl_config_load();
    CHECK(strcmp(gdl_setting("GDL_NET_DELAY"), "2") == 0);
    CHECK(file_has(path, "delay = 2"));
    /* Version 3 and older: a Switch build's interpolate = 0 was its old
     * default written out and becomes 1, once; on other hosts it was a
     * choice (their default was 1) and stays. */
    for (int sw = 0; sw < 2; sw++) {
        gdl_config_old_interp_off = sw;
        f = fopen(path, "w");
        CHECK(f != NULL);
        if (f) {
            fprintf(f, "[settings]\nversion = 3\n[video]\ninterpolate = 0\n");
            fclose(f);
        }
        gdl_config_load();
        CHECK(gdl_config.interpolate == sw);
        CHECK(file_has(path, sw ? "interpolate = 1" : "interpolate = 0"));
        CHECK(file_has(path, "version = 7"));
        /* At version 4 a 0 is the player's choice: kept. */
        CHECK(gdl_setting_save("GDL_INTERPOLATE", "0") == 0);
        gdl_config_load();
        CHECK(gdl_config.interpolate == 0);
        CHECK(file_has(path, "interpolate = 0"));
    }
    /* Before version 6 a Mac build wrote its old default vsync = 0 out:
     * it becomes 1 there, once; elsewhere 0 is still the default. At
     * version 6 a 0 is the player's choice. */
    f = fopen(path, "w");
    CHECK(f != NULL);
    if (f) {
        fprintf(f, "[settings]\nversion = 5\n[video]\nvsync = 0\n");
        fclose(f);
    }
    gdl_config_load();
    CHECK(file_has(path, "vsync = " VSYNC_DEFAULT));
    CHECK(file_has(path, "version = 7"));
    CHECK(gdl_setting_save("GDL_VSYNC", "0") == 0);
    gdl_config_load();
    CHECK(file_has(path, "vsync = 0"));
    /* Before version 7 a Mac build wrote its old default scale = 0 out:
     * it becomes 3 there, once; elsewhere 0 is still the default. At
     * version 7 a 0 is the player's choice. */
    f = fopen(path, "w");
    CHECK(f != NULL);
    if (f) {
        fprintf(f, "[settings]\nversion = 6\n[video]\nscale = 0\n");
        fclose(f);
    }
    gdl_config_load();
    CHECK(file_has(path, "scale = " SCALE_DEFAULT));
    CHECK(gdl_config.scale == atoi(SCALE_DEFAULT));
    CHECK(gdl_setting_save("GDL_SCALE", "0") == 0);
    gdl_config_load();
    CHECK(file_has(path, "scale = 0"));
    CHECK(gdl_config.scale == 0);
    /* Before version 5 the server was written out empty, the old default
     * (none): it becomes the project's server, once. From 5 on, empty or
     * off is the player's choice (online play off); a name is used as it
     * is (looked up when online play starts). */
    f = fopen(path, "w");
    CHECK(f != NULL);
    if (f) {
        fprintf(f, "[settings]\nversion = 4\n[net]\nserver =\n");
        fclose(f);
    }
    gdl_config_load();
    CHECK(gdl_net_server() && strcmp(gdl_net_server(), GDL_DEFAULT_SERVER) == 0);
    CHECK(file_has(path, "server = " GDL_DEFAULT_SERVER "\n"));
    CHECK(file_has(path, "version = 7"));
    CHECK(gdl_setting_save("GDL_NET_SERVER", "") == 0);
    gdl_config_load();
    CHECK(gdl_net_server() == NULL);
    CHECK(file_has(path, "server = \n"));
    CHECK(gdl_setting_save("GDL_NET_SERVER", "OFF") == 0);
    gdl_config_load();
    CHECK(gdl_net_server() == NULL);
    CHECK(gdl_setting_save("GDL_NET_SERVER", "relay.example.test") == 0);
    gdl_config_load();
    CHECK(gdl_net_server() && strcmp(gdl_net_server(), "relay.example.test") == 0);
    set_env("GDL_NET_SERVER", "localhost:47475"); /* the environment wins */
    CHECK(gdl_net_server() && strcmp(gdl_net_server(), "localhost:47475") == 0);
    set_env("GDL_NET_SERVER", "");
    CHECK(gdl_setting_save("GDL_NET_SERVER", "") == 0);
#ifdef __SWITCH__
    gdl_config_old_interp_off = 1;
#else
    gdl_config_old_interp_off = 0;
#endif
    f = fopen(path, "w");
    CHECK(f != NULL);
    if (f) {
        fprintf(f, "[video]\naspect = 4:3\n");
        fclose(f);
    }
    set_env("GDL_HEADLESS", "1");
    set_env("GDL_CONFIG", path);
    gdl_config_load(); /* headless: migrated in memory, the file left alone */
    CHECK(gdl_config.aspect_auto);
    CHECK(!file_has(path, "version"));
    set_env("GDL_HEADLESS", "0");
    set_env("GDL_CONFIG", "");

    /* The player's values; a missing key is added back, theirs kept. */
    f = fopen(path, "w");
    CHECK(f != NULL);
    if (f) {
        fprintf(f, "; edited\n[Video]\n  scale = 3 \nASPECT=16:9\nfilter = nearest\n[audio]\nvolume = 40\n"
                   "[other]\nscale = 7\n");
        fclose(f);
    }
    gdl_config_load();
    CHECK(gdl_config.scale == 3);
    CHECK(gdl_config.aspect > 1.77f && gdl_config.aspect < 1.78f);
    CHECK(gdl_config.filter_nearest == 1);
    CHECK(gdl_config.volume == 40);
    CHECK(file_has(path, "scale = 3"));
    CHECK(file_has(path, "fullscreen = 0"));

    /* The environment wins. */
    set_env("GDL_SCALE", "2");
    set_env("GDL_VOLUME", "250");
    gdl_config_load();
    CHECK(gdl_config.scale == 2);
    CHECK(gdl_config.volume == 100);
    CHECK(strcmp(gdl_setting("GDL_ASPECT"), "16:9") == 0);
    set_env("GDL_SCALE", "");
    set_env("GDL_VOLUME", "");

    /* Filtering extras: the file's defaults in a window, clamped. */
    CHECK(gdl_config.anisotropy == 16);
    CHECK(gdl_config.msaa == 4);
    CHECK(file_has(path, "anisotropy = 16"));
    CHECK(file_has(path, "msaa = 4"));
    set_env("GDL_ANISOTROPY", "64");
    set_env("GDL_MSAA", "-2");
    gdl_config_load();
    CHECK(gdl_config.anisotropy == 16);
    CHECK(gdl_config.msaa == 0);
    set_env("GDL_ANISOTROPY", "");
    set_env("GDL_MSAA", "");

    /* Headless reads a file it is given, and leaves it alone. */
    set_env("GDL_HEADLESS", "1");
    set_env("GDL_CONFIG", path);
    gdl_config_load();
    CHECK(gdl_config.scale == 3);
    CHECK(gdl_config.volume == 40);
    /* The file written above has anisotropy = 16 and msaa = 4. */
    CHECK(gdl_config.anisotropy == 16);
    CHECK(gdl_config.msaa == 4);
    test_video_options(path);
    set_env("GDL_CONFIG", "");
    gdl_config_load();
    CHECK(gdl_config.anisotropy == 1);
    CHECK(gdl_config.msaa == 0);

    remove(path);
    printf("platform_config: %s\n", failures ? "FAIL" : "ok");
    return failures ? 1 : 0;
}
