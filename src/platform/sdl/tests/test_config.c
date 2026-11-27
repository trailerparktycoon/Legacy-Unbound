/* The settings file (src/platform/sdl/config.c): a new one is written with
 * every setting, its values are read back, the environment wins over it,
 * and a headless run neither reads nor writes one it wasn't given.
 *
 *     platform_config <scratch folder> */
#include "gdl_platform.h"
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
    char buf[4096];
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
    CHECK((f = fopen(path, "r")) == NULL);
    if (f)
        fclose(f);

    /* A windowed run writes every setting at its default. */
    set_env("GDL_HEADLESS", "0");
    gdl_config_load();
    CHECK(strcmp(gdl_config_path(), path) == 0);
    CHECK(file_has(path, "[video]"));
    CHECK(file_has(path, "scale = 0"));
    CHECK(file_has(path, "aspect = auto"));
    CHECK(file_has(path, "[settings]"));
    CHECK(file_has(path, "version = 3"));
    CHECK(file_has(path, "delay = auto"));
    CHECK(file_has(path, "[audio]"));
    CHECK(file_has(path, "volume = 100"));
    CHECK(gdl_config.scale == 0 && gdl_config.width == 0 && gdl_config.aspect_auto);
    CHECK(gdl_config_is_new());

    /* The launcher's edits: one setting saved, the rest kept. */
    CHECK(strcmp(gdl_setting_saved("GDL_VSYNC"), "0") == 0);
    CHECK(gdl_setting_save("GDL_VSYNC", "1") == 0);
    CHECK(gdl_setting_save("GDL_NO_SUCH", "1") != 0);
    CHECK(file_has(path, "vsync = 1"));
    CHECK(file_has(path, "aspect = auto"));
    gdl_config_load();
    CHECK(!gdl_config_is_new());
    CHECK(gdl_config.vsync == 1);
    CHECK(gdl_setting_count() > 0 && strcmp(gdl_setting_at(1)->env, "GDL_FULLSCREEN") == 0);
    CHECK(gdl_config.scale == 0 && gdl_config.width == 0 && gdl_config.aspect_auto);

    /* A version 1 file wrote the old default, 4:3, out: that becomes auto,
     * and the file says version 3. In a version 2 file 4:3 is a choice. */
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
    CHECK(file_has(path, "version = 3"));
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
    CHECK(file_has(path, "version = 3"));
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
