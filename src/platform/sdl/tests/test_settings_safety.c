/* The player's settings are never lost (src/platform/sdl/config.c): every
 * setting comes back from gdl.ini as it was saved, whatever is in it; a
 * write that fails leaves the old file and says so; a file edited by hand
 * keeps what it says; an older file's own choices outlive every change of
 * default; the environment is never written into the file; and the caps for
 * a screen touch the saved choice only when docs/pc-settings.md says so.
 * platform_config covers the defaults and each migration's own case.
 *
 * config.c is included, not linked, so its file calls can be made to fail
 * at a chosen moment: a full disk can't be arranged in a real folder. */
#include "../../xdk/xapi/tests/check.h"
#include "../../xdk/xapi/tests/testfs.h"
#include "gdl_platform.h"
#include "gdl_portable.h"
#include "gdl_server.h"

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

/* What goes wrong with config.c's files; all 0 is nothing. */
static struct {
    int disk_full; /* closing a written file reports that its end didn't fit */
    int locked;    /* opening a file to read it is refused */
    void (*meanwhile)(void); /* called once, as the next file is opened to be written */
} fault;

static FILE *fault_fopen(const char *path, const char *mode)
{
    if (fault.locked && mode[0] == 'r') {
        errno = EACCES;
        return NULL;
    }
    if (fault.meanwhile && mode[0] == 'w') {
        void (*meanwhile)(void) = fault.meanwhile;
        fault.meanwhile = NULL;
        meanwhile();
    }
    return fopen(path, mode);
}

static int fault_fclose(FILE *f)
{
    int r = fclose(f);

    if (fault.disk_full) {
        errno = ENOSPC;
        return EOF;
    }
    return r;
}

#define fopen fault_fopen
#define fclose fault_fclose
#include "../config.c"
#undef fopen
#undef fclose

#define COUNT(a) ((int)(sizeof(a) / sizeof((a)[0])))

static char ini[GDL_PATH_MAX + 32]; /* the settings file in use */

/* A windowed run's settings file, <root>/<leaf>, as GDL_CONFIG names it. */
static void use_file(const char *leaf)
{
    snprintf(ini, sizeof ini, "%s/%s", test_root, leaf);
    test_setenv("GDL_CONFIG", ini);
}

static void write_ini(const char *text)
{
    test_write(ini, text, strlen(text));
}

/* A file's bytes, NUL-terminated; "" when it isn't there. */
static const char *slurp(const char *path, char *buf, size_t size)
{
    FILE *f = fopen(path, "rb");
    size_t n = 0;

    if (f) {
        n = fread(buf, 1, size - 1, f);
        fclose(f);
    }
    buf[n] = 0;
    return buf;
}

static int there(const char *path)
{
    FILE *f = fopen(path, "rb");

    if (f)
        fclose(f);
    return f != NULL;
}

/* The settings that are the player's: all but the file's own version. */
static int is_version(int i)
{
    return strcmp(gdl_setting_at(i)->env, "GDL_SETTINGS_VERSION") == 0;
}

/* The file's value of env is want (a mismatch names the setting). */
static int saved_is(const char *env, const char *want)
{
    const char *v = gdl_setting_saved(env);

    if (v && strcmp(v, want) == 0)
        return 1;
    fprintf(stderr, "%s: \"%.80s\", not \"%.80s\"\n", env, v ? v : "(none)", want);
    return 0;
}

/* Every setting saved, loaded, and saved again: the same values, and the
 * same file. The values are what players' paths, keys and buttons hold,
 * and what the file's own format uses ('=', '#', ';', '[', quotes). Each
 * setting gets each value once, and never its neighbour's. */
static void test_round_trip(void)
{
    static const char *const awkward[] = {
        "C:\\Program Files (x86)\\My Games\\Gauntlet (US).iso",
        "D:\\disc\\",
        "/media/J\xC3\xB6rg/Spiele/Gauntlet \xE2\x80\x93 Dark Legacy.iso",
        "/media/Voil\xC3\xA0", /* its last byte, A0, is a space in some character sets */
        "a=b, x; b=a; x=leftshoulder, lefttrigger",
        "=",
        "#1.iso",
        "; and a semicolon",
        "[video]",
        "\"in quotes\"",
        "100% %s %d",
        "",
    };
    static char first[262144], again[262144];
    const char **envs = (const char **)calloc((size_t)gdl_setting_count(), sizeof *envs);
    const char **vals = (const char **)calloc((size_t)gdl_setting_count(), sizeof *vals);
    int round, i, n;

    CHECK(envs && vals && gdl_setting_count() > 60);
    use_file("round.ini");
    gdl_config_load();
    for (round = 0; envs && vals && round < COUNT(awkward); round++) {
        for (i = n = 0; i < gdl_setting_count(); i++)
            if (!is_version(i)) {
                envs[n] = gdl_setting_at(i)->env;
                vals[n++] = awkward[(i + round) % COUNT(awkward)];
            }
        CHECK(gdl_setting_save_many(envs, vals, n) == 0);
        slurp(ini, first, sizeof first);
        gdl_config_load();
        for (i = 0; i < n; i++)
            CHECK(saved_is(envs[i], vals[i]));
        CHECK(gdl_setting_save(envs[0], vals[0]) == 0);
        CHECK(strcmp(slurp(ini, again, sizeof again), first) == 0);
    }
    free((void *)envs);
    free((void *)vals);
}

/* The longest value the game writes is a player's own buttons (up to 1023
 * bytes, bindings.c), and paths come close: they come back whole. One too
 * long for a line doesn't take the settings after it along. */
static void test_long_values(void)
{
    static char buttons[1024], path[5000];

    memset(buttons, 'b', sizeof buttons - 1);
    buttons[sizeof buttons - 2] = 'z';
    memset(path, 'p', sizeof path - 1);
    use_file("long.ini");
    gdl_config_load();
    CHECK(gdl_setting_save("GDL_PAD4_BUTTONS", buttons) == 0 && gdl_setting_save("GDL_VOLUME", "33") == 0);
    gdl_config_load();
    CHECK(saved_is("GDL_PAD4_BUTTONS", buttons));
    CHECK(gdl_setting_save("GDL_DISC_PATH", path) == 0);
    gdl_config_load();
    CHECK(saved_is("GDL_PAD4_BUTTONS", buttons) && saved_is("GDL_VOLUME", "33"));
}

/* A new file explains itself, so every line of it must read as what it is:
 * a line of help that isn't a comment would be taken for a setting. */
static void test_new_file_lines(void)
{
    static char text[262144];
    char *s, *next;
    int keys = 0;

    use_file("new.ini");
    gdl_config_load();
    CHECK(gdl_config_is_new());
    slurp(ini, text, sizeof text);
    for (s = text; *s; s = next) {
        next = s + strcspn(s, "\n");
        if (*next)
            *next++ = 0;
        s[strcspn(s, "\r")] = 0;
        if (*s && *s != '#' && *s != '[') {
            CHECK(keys < gdl_setting_count());
            if (keys < gdl_setting_count()) {
                const GdlSetting *g = gdl_setting_at(keys);
                char want[1400];
                snprintf(want, sizeof want, "%s = %s", g->key, g->def);
                CHECK(strcmp(s, want) == 0);
            }
            keys++;
        }
    }
    CHECK_EQ(keys, gdl_setting_count());
}

/* A save that can't be written says so and leaves the file as it was, with
 * nothing beside it; the change isn't forgotten, and goes in with the next
 * save that works. */
static void test_failed_writes(void)
{
    static char before[65536], now[65536];
    char tmp[GDL_PATH_MAX + 40], inside[GDL_PATH_MAX + 48];

    use_file("kept.ini");
    snprintf(tmp, sizeof tmp, "%s.tmp", ini);
    gdl_config_load();
    CHECK(gdl_setting_save("GDL_KEY_A", "Space") == 0);
    slurp(ini, before, sizeof before);

    fault.disk_full = 1;
    CHECK(gdl_setting_save("GDL_VOLUME", "20") != 0);
    fault.disk_full = 0;
    CHECK(strcmp(slurp(ini, now, sizeof now), before) == 0);
    CHECK(!there(tmp));

    /* Something is in the temporary file's place. */
    snprintf(inside, sizeof inside, "%s/x", tmp);
    CHECK(gdl_host_mkdirs(inside) == 0);
    CHECK(gdl_setting_save("GDL_KEY_B", "F1") != 0);
    CHECK(strcmp(slurp(ini, now, sizeof now), before) == 0);
    gdl_host_remove_tree(tmp);

    CHECK(gdl_setting_save("GDL_KEY_X", "F2") == 0);
    gdl_config_load();
    CHECK(saved_is("GDL_KEY_A", "Space") && saved_is("GDL_VOLUME", "20") && saved_is("GDL_KEY_B", "F1") &&
          saved_is("GDL_KEY_X", "F2"));

    /* The folder is gone (a USB stick taken out in portable mode): the
     * game runs on its defaults, and a save is refused. */
    use_file("gone/gdl.ini");
    gdl_config_load();
    CHECK_EQ(gdl_config.volume, 100);
    CHECK(gdl_setting_save("GDL_VOLUME", "20") != 0);
    CHECK(!there(ini));

    /* A folder with the file's name is never replaced, nor what is in it. */
    use_file("folder.ini");
    snprintf(tmp, sizeof tmp, "%s.tmp", ini);
    snprintf(inside, sizeof inside, "%s/mine", ini);
    CHECK(gdl_host_mkdirs(inside) == 0);
    gdl_config_load();
    CHECK_EQ(gdl_config.volume, 100);
    CHECK(gdl_setting_save("GDL_VOLUME", "20") != 0);
    CHECK(gdl_host_is_dir(inside) && !there(tmp));
}

/* Another program changes one setting in the file. */
static void edit(const char *from, const char *to)
{
    static char text[65536];
    char *at;

    slurp(ini, text, sizeof text);
    at = strstr(text, from);
    CHECK(at != NULL);
    if (at) {
        FILE *f = fopen(ini, "wb");
        CHECK(f != NULL);
        if (f) {
            fwrite(text, 1, (size_t)(at - text), f);
            fputs(to, f);
            fputs(at + strlen(from), f);
            CHECK(fclose(f) == 0);
        }
    }
}

/* What a caller was given stays readable over the next save of the same
 * setting (cross-save's thread saves its key while others read). */
static void test_held_values(void)
{
    const char *held;
    char was[16];

    use_file("held.ini");
    gdl_config_load();
    gdl_config_load(); /* the next start: the file's own values */
    held = gdl_setting("GDL_VOLUME");
    snprintf(was, sizeof was, "%s", held ? held : "");
    CHECK(gdl_setting_save("GDL_VOLUME", "25") == 0);
    CHECK(held && strcmp(held, was) == 0);
    CHECK(gdl_setting_save("GDL_VOLUME", gdl_setting("GDL_VOLUME")) == 0 && saved_is("GDL_VOLUME", "25"));
    /* Locked just then: refused, and written with the next one. */
    fault.locked = 1;
    CHECK(gdl_setting_save("GDL_MSAA", "2") != 0);
    fault.locked = 0;
    CHECK(gdl_setting_save("GDL_KEY_X", "F3") == 0);
    gdl_config_load();
    CHECK(saved_is("GDL_MSAA", "2") && saved_is("GDL_KEY_X", "F3") && saved_is("GDL_VOLUME", "25"));
}

/* n bytes of text as the settings file, zeros and all. */
static void write_bytes(const char *text, size_t n)
{
    FILE *f = fopen(ini, "wb");

    CHECK(f != NULL);
    if (f) {
        CHECK(fwrite(text, 1, n, f) == n);
        CHECK(fclose(f) == 0);
    }
}

/* A power cut or a bad card leaves gdl.ini cut short, empty or full of
 * zeros: the sync key and the settings come back from gdl.ini.bak. */
static void test_damaged(void)
{
    static char whole[65536], text[65536];
    char bak[GDL_PATH_MAX + 40];
    size_t n, cut;

    use_file("damaged.ini");
    snprintf(bak, sizeof bak, "%s.bak", ini);
    gdl_config_load();
    CHECK(there(bak));
    CHECK(gdl_setting_save("GDL_VOLUME", "35") == 0 && gdl_setting_save("GDL_KEY_A", "Space") == 0);
    CHECK(gdl_setting_save("GDL_SYNC_KEY", "ABCD-1234") == 0); /* and the copy with it */
    slurp(ini, whole, sizeof whole);
    n = strlen(whole);

    for (cut = 0; cut < n; cut += n / 60) { /* cut short anywhere */
        write_bytes(whole, cut);
        gdl_config_load();
        CHECK(saved_is("GDL_VOLUME", "35") && saved_is("GDL_KEY_A", "Space") && saved_is("GDL_SYNC_KEY", "ABCD-1234"));
        CHECK(!gdl_config_is_new());
        slurp(ini, text, sizeof text);
        CHECK(strstr(text, "ABCD-1234") != NULL && strstr(text, END_MARK) != NULL); /* whole again */
    }
    memset(text, 0, sizeof text);
    write_bytes(text, n); /* the right length, nothing in it */
    gdl_config_load();
    CHECK(saved_is("GDL_VOLUME", "35") && saved_is("GDL_SYNC_KEY", "ABCD-1234"));
    memcpy(text, whole, n); /* zeros in the middle */
    memset(text + n / 3, 0, n / 3);
    write_bytes(text, n);
    gdl_config_load();
    CHECK(saved_is("GDL_VOLUME", "35") && saved_is("GDL_KEY_A", "Space") && saved_is("GDL_SYNC_KEY", "ABCD-1234"));

    /* What the player did isn't damage: a line taken out of a whole file is
     * at its default, a short file of their own is all there is, and with
     * the file deleted everything is. */
    edit("volume = 35", "");
    gdl_config_load();
    CHECK(saved_is("GDL_VOLUME", "100") && saved_is("GDL_SYNC_KEY", "ABCD-1234"));
    write_ini("[settings]\nversion = 8\n[audio]\nvolume = 40\n");
    gdl_config_load();
    CHECK(saved_is("GDL_VOLUME", "40") && saved_is("GDL_SYNC_KEY", ""));
    remove(ini);
    gdl_config_load();
    CHECK(gdl_config_is_new() && saved_is("GDL_VOLUME", "100"));

    /* Sync turned off: a damaged file doesn't turn it on again. */
    CHECK(gdl_setting_save("GDL_SYNC_KEY", "ABCD-1234") == 0 && gdl_setting_save("GDL_SYNC_KEY", "") == 0);
    write_bytes("", 0);
    gdl_config_load();
    CHECK(saved_is("GDL_SYNC_KEY", ""));
}

static int lock_was_free;
static SDL_Thread *second;

static int SDLCALL try_lock(void *unused)
{
    (void)unused;
    lock_was_free = SDL_TryLockMutex(saving) == 0;
    if (lock_was_free)
        SDL_UnlockMutex(saving);
    return 0;
}

static int SDLCALL save_volume(void *unused)
{
    (void)unused;
    return gdl_setting_save("GDL_VOLUME", "33");
}

static void another_saver(void)
{
    SDL_WaitThread(SDL_CreateThread(try_lock, "try", NULL), NULL);
    second = SDL_CreateThread(save_volume, "second", NULL);
}

/* Two threads saving at once, as when the game's sync clears its key while
 * the player saves a setting: the second waits for the first to have written
 * the file, and both are in it. */
static void test_two_savers(void)
{
    int result = -1;

    use_file("two.ini");
    gdl_config_load();
    lock_was_free = 1;
    fault.meanwhile = another_saver;
    CHECK(gdl_setting_save("GDL_MSAA", "2") == 0);
    CHECK(!lock_was_free);
    CHECK(second != NULL);
    SDL_WaitThread(second, &result);
    CHECK(result == 0);
    gdl_config_load();
    CHECK(saved_is("GDL_MSAA", "2") && saved_is("GDL_VOLUME", "33"));
}

/* A file written by hand, in Notepad (CRLF, no last newline), in capitals,
 * with lines that are nothing, a key twice (the last counts) and another
 * program's section. What it says is used, stays in the file the game
 * writes back, and the rest is at the defaults. */
static void test_hand_written(void)
{
    int pass, i;

    use_file("hand.ini");
    write_ini("\r\n; mine\r\n"
              "[SETTINGS]\r\nVersion = 8\r\n"
              "  [ Video ] the picture\r\n"
              "Scale=3\r\n"
              "\tMSAA\t=\t2\r\n"
              "msaa = 8\r\n"
              "just words\r\n"
              "= 5\r\n"
              "[\r\n"
              "FILTER = Nearest\r\n"
              "[somebody else]\r\n"
              "volume = 3\r\n"
              "[keyboard]\r\n"
              "a = Left Shift, =\r\n"
              "scale = 7\r\n"
              "[audio]\r\n"
              "volume = 40");
    for (pass = 0; pass < 2; pass++) {
        gdl_config_load();
        CHECK(!gdl_config_is_new());
        CHECK(gdl_config.scale == 3 && gdl_config.msaa == 8 && gdl_config.filter_nearest && gdl_config.volume == 40);
        CHECK(saved_is("GDL_KEY_A", "Left Shift, ="));
        /* A file from before the Controls page is of someone who has played. */
        CHECK(saved_is("GDL_CONTROLS_SEEN", "1"));
        for (i = 0; i < gdl_setting_count(); i++) {
            const GdlSetting *g = gdl_setting_at(i);
            if (strcmp(g->env, "GDL_SCALE") && strcmp(g->env, "GDL_MSAA") && strcmp(g->env, "GDL_FILTER") &&
                strcmp(g->env, "GDL_KEY_A") && strcmp(g->env, "GDL_VOLUME") && strcmp(g->env, "GDL_CONTROLS_SEEN"))
                CHECK(saved_is(g->env, g->def));
        }
    }
}

/* The same from Notepad's "UTF-8 with BOM", which puts three bytes before
 * the first line: a section there counts, as does one after a comment. */
static void test_byte_order_mark(void)
{
    use_file("bom.ini");
    write_ini("\xEF\xBB\xBF[video]\r\nscale = 2\r\n[audio]\r\nvolume = 30\r\n");
    gdl_config_load();
    CHECK(gdl_config.scale == 2 && gdl_config.volume == 30 && saved_is("GDL_SCALE", "2"));
    write_ini("\xEF\xBB\xBF# mine\r\n[video]\r\nscale = 3\r\n");
    gdl_config_load();
    CHECK(gdl_config.scale == 3 && saved_is("GDL_SCALE", "3"));
    /* Nothing, or next to nothing, in the file is still a new one. */
    use_file("bom2.ini");
    write_ini("\xEF\xBB\xBF");
    gdl_config_load();
    CHECK(gdl_config.volume == 100);
    write_ini("a");
    gdl_config_load();
    CHECK(gdl_config.volume == 100);
}

/* The changes of default (docs/pc-settings.md, "Settings file version").
 * A file older than the change has the old default, which becomes the new
 * one; from that version on the same value is the player's choice. */
#ifdef __APPLE__
#define ON_MAC 1
#else
#define ON_MAC 0
#endif
static const struct {
    int version;
    const char *env, *line, *old, *now;
    int here; /* this build makes it */
} changes[] = {
    {2, "GDL_ASPECT", "[video]\naspect = 4:3\n", "4:3", "auto", 1},
    {3, "GDL_NET_DELAY", "[net]\ndelay = 2\n", "2", "auto", 1},
    {4, "GDL_INTERPOLATE", "[video]\ninterpolate = 0\n", "0", "1", 1}, /* as the Switch: the flag below */
    {5, "GDL_NET_SERVER", "[net]\nserver =\n", "", GDL_DEFAULT_SERVER, 1},
    {6, "GDL_VSYNC", "[video]\nvsync = 0\n", "0", "1", ON_MAC},
    {7, "GDL_SCALE", "[video]\nscale = 0\n", "0", "3", ON_MAC},
    {8, "GDL_GLYPHS", "[controller]\nglyphs = xbox\n", "xbox", "auto", 1}, /* as Android: the flag below */
};

/* A file of that version (1 had none) holding text. */
static void write_version(int version, const char *text)
{
    char buf[4096];

    if (version > 1)
        snprintf(buf, sizeof buf, "[settings]\nversion = %d\n%s", version, text);
    else
        snprintf(buf, sizeof buf, "%s", text);
    write_ini(buf);
}

static void test_old_files(void)
{
    static const char mine[] = "[video]\naspect = 16:9\nvsync = 1\nscale = 2\ninterpolate = 1\n"
                               "[net]\ndelay = 4\nserver = my.example:1\n[controller]\nglyphs = switch\n"
                               "player2 = a=b; b=a\n[sync]\nkey = abc\n";
    static char old[2048], first[65536], again[65536];
    int was_interp = gdl_config_old_interp_off, was_glyphs = gdl_config_old_glyphs_xbox, v, i;

    for (i = 0; i < COUNT(changes); i++)
        strcat(old, changes[i].line);
    use_file("old.ini");
    gdl_config_old_interp_off = gdl_config_old_glyphs_xbox = 1;
    for (v = 1; v <= 9; v++) {
        write_version(v, old);
        gdl_config_load();
        for (i = 0; i < COUNT(changes); i++) {
            int moved = v < changes[i].version && changes[i].here;
            CHECK(saved_is(changes[i].env, moved ? changes[i].now : changes[i].old));
        }
        /* Once: the file is at this version now (a newer build's stays at
         * its own), and the next start changes nothing. */
        CHECK(saved_is("GDL_SETTINGS_VERSION", v < 9 ? "8" : "9"));
        slurp(ini, first, sizeof first);
        gdl_config_load();
        CHECK(strcmp(slurp(ini, again, sizeof again), first) == 0);

        write_version(v, mine);
        gdl_config_load();
        CHECK(saved_is("GDL_ASPECT", "16:9") && saved_is("GDL_VSYNC", "1") && saved_is("GDL_SCALE", "2") &&
              saved_is("GDL_INTERPOLATE", "1") && saved_is("GDL_NET_DELAY", "4") &&
              saved_is("GDL_NET_SERVER", "my.example:1") && saved_is("GDL_GLYPHS", "switch") &&
              saved_is("GDL_PAD2_BUTTONS", "a=b; b=a") && saved_is("GDL_SYNC_KEY", "abc"));
    }
    gdl_config_old_interp_off = was_interp;
    gdl_config_old_glyphs_xbox = was_glyphs;
}

/* Every setting's variable set, for a first run and for one that saves
 * something: the run has them, the file never does. */
static void test_environment(void)
{
    static char text[262144];
    int i;

    for (i = 0; i < gdl_setting_count(); i++)
        if (!is_version(i))
            test_setenv(gdl_setting_at(i)->env, "from-the-environment");
    test_setenv("GDL_SCALE", "8");
    test_setenv("GDL_MSAA", "16");
    test_setenv("GDL_VOLUME", "12");
    use_file("env.ini");
    gdl_config_load();
    CHECK(gdl_config.volume == 12 && strcmp(gdl_setting("GDL_KEY_A"), "from-the-environment") == 0);
    gdl_config_apply_caps(1080, 0); /* lowered for this run only */
    CHECK(gdl_config.scale == 4 && gdl_config.msaa == 8);
    for (i = 0; i < gdl_setting_count(); i++)
        CHECK(saved_is(gdl_setting_at(i)->env, gdl_setting_at(i)->def));
    CHECK(gdl_setting_save("GDL_KEY_B", "F5") == 0);
    CHECK(strstr(slurp(ini, text, sizeof text), "from-the-environment") == NULL);
    CHECK(strcmp(gdl_setting("GDL_KEY_B"), "from-the-environment") == 0); /* it still wins */
    for (i = 0; i < gdl_setting_count(); i++)
        test_setenv(gdl_setting_at(i)->env, "");
    gdl_config_load();
    for (i = 0; i < gdl_setting_count(); i++)
        CHECK(saved_is(gdl_setting_at(i)->env,
                       strcmp(gdl_setting_at(i)->env, "GDL_KEY_B") ? gdl_setting_at(i)->def : "F5"));
}

/* The picture on the screens players have: how wide it is drawn at 1x with
 * widescreen on, the scale Auto takes, and the highest one offered. */
static void test_screens(void)
{
    static const struct {
        int w, h, width, auto_scale, cap, in_file;
    } t[] = {
        {1280, 800, 768, 2, 3, 1},   /* Steam Deck */
        {1280, 720, 852, 2, 3, 0},   /* a 720p handheld */
        {1366, 768, 852, 2, 3, 0},   /* an old laptop */
        {1920, 1080, 852, 3, 4, 1},  {2560, 1440, 852, 3, 6, 1}, {3840, 2160, 852, 5, 8, 1},
        {2560, 1080, 1136, 3, 4, 0}, /* 21:9 */
        {3440, 1440, 1144, 3, 6, 0}, {3840, 1600, 1152, 4, 6, 0},
        {5120, 1440, 1704, 3, 6, 0}, /* 32:9 */
        {7680, 1440, 1704, 3, 6, 0}, /* three screens: no wider than 32:9 */
        {1024, 768, 640, 2, 3, 0},   {1280, 1024, 640, 3, 4, 0}, {1080, 1920, 640, 4, 8, 0}, /* never under 4:3 */
    };
    static const int choices[] = {0, 1, 2, 3, 4, 6, 8};
    static char before[65536], now[65536];
    char v[16];
    int i, c, android, was = gdl_config_scale_run_only;

    use_file("screens.ini");
    gdl_config_load();
    for (i = 0; i < COUNT(t); i++) {
        CHECK_EQ(gdl_view_width((float)t[i].w / (float)t[i].h), t[i].width);
        CHECK_EQ(gdl_scale_auto(t[i].h), t[i].auto_scale);
        CHECK_EQ(gdl_scale_device_cap(t[i].h, 16384), t[i].cap);
        /* A saved scale the screen can use is left alone. One above it is
         * lowered: in the file too, but on Android for this run only. */
        for (android = 0; t[i].in_file && android < 2; android++)
            for (c = 0; c < COUNT(choices); c++) {
                int over = choices[c] > t[i].cap;
                gdl_config_scale_run_only = android;
                snprintf(v, sizeof v, "%d", choices[c]);
                CHECK(gdl_setting_save("GDL_SCALE", v) == 0);
                slurp(ini, before, sizeof before);
                gdl_config_load();
                gdl_config_apply_caps(t[i].h, 16384);
                CHECK_EQ(gdl_config.scale, over ? t[i].cap : choices[c]);
                CHECK((strcmp(slurp(ini, now, sizeof now), before) == 0) == !(over && !android));
                CHECK_EQ(atoi(gdl_setting_saved("GDL_SCALE")), over && !android ? t[i].cap : choices[c]);
            }
    }
    /* No screen to go by: nothing is lowered. */
    gdl_config_scale_run_only = 0;
    CHECK(gdl_setting_save("GDL_SCALE", "8") == 0);
    gdl_config_load();
    gdl_config_apply_caps(0, 0);
    CHECK(gdl_config.scale == 8 && saved_is("GDL_SCALE", "8"));
    gdl_config_scale_run_only = was;
}

/* Values no menu writes, from a file edited by hand: the nearest thing that
 * works, never a picture or a volume out of range. */
static void test_odd_values(void)
{
    static const struct {
        const char *value;
        int shape; /* 0 the original 4:3, 1 auto, 2 stretch, 3 its own */
    } aspects[] = {
        {"", 1},      {"AUTO", 1},   {"Stretch", 2}, {"21:9", 3},    {"2.35:1", 3}, {"100:1", 3},
        {"4:3", 0},   {"5:4", 0},    {"9:16", 0},    {"16:0", 0},    {"0:9", 0},    {"-16:9", 0},
        {"16:-9", 0}, {"16/9", 0},   {"16:", 0},     {"wide", 0},    {"nan:1", 0},
    };
    static const struct {
        const char *env, *value;
        int got;
    } n[] = {
        {"GDL_SCALE", "-3", 0},        {"GDL_SCALE", "3x", 3},       {"GDL_MSAA", "-5", 0},
        {"GDL_MSAA", "1000", 16},      {"GDL_ANISOTROPY", "0", 1},   {"GDL_ANISOTROPY", "-1", 1},
        {"GDL_ANISOTROPY", "999", 16}, {"GDL_VOLUME", "-20", 0},     {"GDL_VOLUME", "250", 100},
        {"GDL_VOLUME", "", 100},       {"GDL_FULLSCREEN", "2", 1},   {"GDL_INTERPOLATE", "", 1},
    };
    int i;

    use_file("odd.ini");
    gdl_config_load();
    for (i = 0; i < COUNT(aspects); i++) {
        int shape = aspects[i].shape;
        CHECK(gdl_setting_save("GDL_ASPECT", aspects[i].value) == 0);
        gdl_config_load();
        if (gdl_config.aspect_auto != (shape == 1) || gdl_config.stretch != (shape == 2) ||
            (gdl_config.aspect > 0.0f) != (shape == 3)) {
            fprintf(stderr, "aspect \"%s\": auto %d, stretch %d, %f\n", aspects[i].value, gdl_config.aspect_auto,
                    gdl_config.stretch, gdl_config.aspect);
            CHECK(!"the aspect's shape");
        }
        CHECK(gdl_view_width(gdl_config.aspect) >= 640 && gdl_view_width(gdl_config.aspect) <= 1704);
    }
    CHECK(gdl_setting_save("GDL_ASPECT", "") == 0);
    for (i = 0; i < COUNT(n); i++) {
        int got;
        CHECK(gdl_setting_save(n[i].env, n[i].value) == 0);
        gdl_config_load();
        got = strcmp(n[i].env, "GDL_SCALE") == 0        ? gdl_config.scale
              : strcmp(n[i].env, "GDL_MSAA") == 0       ? gdl_config.msaa
              : strcmp(n[i].env, "GDL_ANISOTROPY") == 0 ? gdl_config.anisotropy
              : strcmp(n[i].env, "GDL_VOLUME") == 0     ? gdl_config.volume
              : strcmp(n[i].env, "GDL_FULLSCREEN") == 0 ? gdl_config.fullscreen
                                                        : gdl_config.interpolate;
        if (got != n[i].got)
            fprintf(stderr, "%s = %s: %d, not %d\n", n[i].env, n[i].value, got, n[i].got);
        CHECK_EQ(got, n[i].got);
        CHECK(gdl_setting_save(n[i].env, gdl_setting_default(n[i].env)) == 0);
    }
}

/* [net] mode: a run that starts in a lobby has every console step the same
 * frames (the fixed clock), so it doesn't wait for this one's screen. That
 * is for the run alone: the player's own Vsync stays in the file and is back
 * at the next start. A word it doesn't know starts no network game. */
static void test_net_mode(void)
{
    static const struct {
        const char *mode;
        int net; /* 1 hosts, 2 joins */
    } modes[] = {
        {"host", 1}, {"off", 0},         {"join", 2}, {"", 0}, {"host-online", 1}, {"HOST", 1},
        {"on", 0},   {"Join-Online", 2}, {"1", 0},
    };
    int i;

    use_file("net.ini");
    gdl_config_load();
    CHECK(gdl_setting_save("GDL_VSYNC", "1") == 0);
    for (i = 0; i < COUNT(modes); i++) {
        CHECK(gdl_setting_save("GDL_NET", modes[i].mode) == 0);
        gdl_config_load();
        if (gdl_config.net != modes[i].net)
            fprintf(stderr, "mode = %s: %d, not %d\n", modes[i].mode, gdl_config.net, modes[i].net);
        CHECK_EQ(gdl_config.net, modes[i].net);
        CHECK_EQ(gdl_config.fixed_clock, modes[i].net != 0);
        CHECK_EQ(gdl_config.vsync, modes[i].net == 0);
        CHECK(saved_is("GDL_VSYNC", "1"));
    }

    /* The launcher joins a friend's game by the environment: nothing of it
     * is left for the next start. */
    CHECK(gdl_setting_save("GDL_NET", "off") == 0);
    test_setenv("GDL_NET", "join-online");
    gdl_config_load();
    CHECK(gdl_config.net == 2 && !gdl_config.vsync);
    CHECK(gdl_setting_save("GDL_VOLUME", "40") == 0);
    test_setenv("GDL_NET", "");
    gdl_config_load();
    CHECK(gdl_config.net == 0 && gdl_config.vsync && gdl_config.volume == 40);
}

/* Portable mode (portable.c): portable.txt in the game's folder puts the
 * settings in user-data beside it, made on the first run. GDL_USER_DIR
 * wins, a headless run never uses it, and where user-data can't be made
 * (here a file has its name) there is no portable folder to lose them in. */
static void test_portable(void)
{
    char game[GDL_PATH_MAX + 8], path[GDL_PATH_MAX + 32], dir[GDL_PATH_MAX], *p;

    snprintf(game, sizeof game, "%s/game", test_root);
    CHECK(gdl_host_mkdirs(game) == 0);
    test_setenv("GDL_CONFIG", "");
    /* With none given, the folder this program is in. */
    test_setenv("GDL_GAME_DIR", "");
    CHECK(gdl_portable_game_dir(dir, sizeof dir) && gdl_host_is_dir(dir) && !strchr(dir, '\\') &&
          dir[strlen(dir) - 1] != '/');
    snprintf(path, sizeof path, "%s/", game); /* as Windows writes it */
    for (p = path; *p; p++)
        if (*p == '/')
            *p = '\\';
    test_setenv("GDL_GAME_DIR", path);
    CHECK(gdl_portable_game_dir(dir, sizeof dir) && strcmp(dir, game) == 0);
    CHECK(!gdl_portable_dir(dir, sizeof dir)); /* no marker */
    snprintf(path, sizeof path, "%s/portable.txt", game);
    test_write(path, "", 0);
    snprintf(path, sizeof path, "%s/user-data", game);
    CHECK(!gdl_host_is_dir(path));
    CHECK(gdl_portable_dir(dir, sizeof dir) && strcmp(dir, path) == 0 && gdl_host_is_dir(path));
    if (strcmp(dir, path) == 0) {
        /* Only with the folder found: never the player's own. */
        test_setenv("GDL_USER_DIR", "");
        gdl_config_load();
        snprintf(path, sizeof path, "%s/user-data/gdl.ini", game);
        CHECK(strcmp(gdl_config_path(), path) == 0 && gdl_config_is_new() && there(path));
        test_setenv("GDL_HEADLESS", "1");
        gdl_config_load();
        CHECK(gdl_config_path()[0] == 0 && gdl_setting_save("GDL_VOLUME", "1") != 0);
        test_setenv("GDL_HEADLESS", "0");
    }
    test_setenv("GDL_USER_DIR", test_root);
    gdl_config_load();
    snprintf(path, sizeof path, "%s/gdl.ini", test_root);
    CHECK(strcmp(gdl_config_path(), path) == 0);

    snprintf(path, sizeof path, "%s/user-data", game);
    gdl_host_remove_tree(path);
    test_write(path, "", 0);
    CHECK(!gdl_portable_dir(dir, sizeof dir));
    test_setenv("GDL_GAME_DIR", "");
}

int main(void)
{
    int i;

    /* Everything under a folder of its own, and none of this run's own
     * settings variables. */
    test_make_root("settings-safety");
    test_setenv("GDL_USER_DIR", test_root);
    test_setenv("GDL_HEADLESS", "0");
    test_setenv("GDL_FIXED_CLOCK", "");
    for (i = 0; i < gdl_setting_count(); i++)
        test_setenv(gdl_setting_at(i)->env, "");

    test_round_trip();
    test_long_values();
    test_new_file_lines();
    test_failed_writes();
    test_held_values();
    test_damaged();
    test_two_savers();
    test_hand_written();
    test_byte_order_mark();
    test_old_files();
    test_environment();
    test_screens();
    test_odd_values();
    test_net_mode();
    test_portable();

    gdl_host_remove_tree(test_root);
    return check_result("platform_settings_safety");
}
