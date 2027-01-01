/* The launcher's jobs behind its window (launcher_core.c), as a player meets
 * them: their game files found under any name, their pick kept and a wrong
 * one refused, what they are told when there are none, which game program
 * Play starts, the rate vsync gives on their screen, and portable mode's copy
 * of their settings and saves, which must lose none.
 *
 * Replaced, by the target's defines: SDL_GetBasePath (_NSGetExecutablePath on
 * a Mac) puts the launcher in a made-up checkout under lt_root,
 * SDL_GetPrefPath the user folder next to that, and SDL_GetTicks is a clock
 * the test moves, as the launcher reads the folders once a second at most.
 * The discs are made here: a volume descriptor, a root folder of one name and
 * a program's header, nothing from the game. There is never a game program
 * when Play is pressed, so nothing starts. */
#include "gdl_disc_pick.h"
#include "gdl_platform.h"
#include "launcher_core.h"
#include "lc_copy.h"
#include "lc_test.h"

#include <SDL.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif

#define ROOT "My Games/Legacy Unbound" /* a checkout: play.bat is here */
#define HERE ROOT "/build/pc64"        /* the launcher's own folder */
#define USER "user/gdl-port/gdl"       /* the player's files, where every release has kept them */
#define DATA HERE "/user-data"         /* and in portable mode */
#define SHELF "Downloads/Discs"        /* some other folder */

#ifdef _WIN32
#define GAME_PROGRAM "gdl.exe"
#else
#define GAME_PROGRAM "gdl"
#endif

#define GAME 0x4D57000Eu /* the game's title id, and another's */
#define OTHER 0x4D570001u
#define USA 1u
#define EUROPE 4u

/* ---- what is replaced ---- */

static Uint32 clock_ms = 1000;

Uint32 SDLCALL SDL_GetTicks(void)
{
    return clock_ms;
}

static void a_second_later(void)
{
    clock_ms += 1001;
    lc_disc_again(0); /* as the window does when it is in front again */
}

char *SDLCALL SDL_GetBasePath(void)
{
    char p[LT_PATH];

    snprintf(p, sizeof p, "%s/", lt_path(HERE));
    return SDL_strdup(p);
}

#ifdef __APPLE__
int _NSGetExecutablePath(char *buf, uint32_t *size)
{
    snprintf(buf, *size, "%s/gdl-launcher", lt_path(HERE));
    return 0;
}
#endif

/* SDL makes the folder too. */
char *SDLCALL SDL_GetPrefPath(const char *org, const char *app)
{
    char p[LT_PATH];

    snprintf(p, sizeof p, "%.900s/user/%s/%s/", lt_root, org, app);
    lt_mkdirs(p);
    return SDL_strdup(p);
}

/* ---- made-up discs ---- */

#define SECTOR 2048

static void put32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}

static void program_header(uint8_t *h, uint32_t title, uint32_t region)
{
    memset(h, 0, SECTOR);
    memcpy(h, "XBEH", 4);
    put32(h + 0x104, 0x10000);
    put32(h + 0x118, 0x10178);
    put32(h + 0x178 + 8, title);
    put32(h + 0x178 + 0xA0, region);
}

static void disc_image(const char *name, uint32_t title, uint32_t region)
{
    static uint8_t d[35 * SECTOR];
    uint8_t *volume = d + 32 * SECTOR, *dir = d + 33 * SECTOR;

    memset(d, 0, sizeof d);
    memcpy(volume, "MICROSOFT*XBOX*MEDIA", 20);
    memcpy(volume + 0x7EC, "MICROSOFT*XBOX*MEDIA", 20);
    put32(volume + 20, 33);
    put32(volume + 24, SECTOR);
    memset(dir, 0xFF, SECTOR);
    put32(dir, 0);
    put32(dir + 4, 34);
    put32(dir + 8, SECTOR);
    dir[12] = 0;
    dir[13] = 11;
    memcpy(dir + 14, "default.xbe", 11);
    program_header(d + 34 * SECTOR, title, region);
    lt_write_bytes(lt_path(name), d, sizeof d);
}

/* The files extracted from the game's disc, in the folder name. */
static void disc_folder(const char *name)
{
    char p[LT_PATH];
    uint8_t h[SECTOR];

    program_header(h, GAME, USA);
    snprintf(p, sizeof p, "%s/default.xbe", name);
    lt_write_bytes(lt_path(p), h, sizeof h);
}

/* ---- helpers ---- */

/* path is lt_root/name. From lt_root's own folder on: Windows mixes its
 * slashes, and a Mac gives the folder's real path. */
static int is_at(const char *path, const char *name)
{
    char want[LT_PATH];
    size_t i, n, m;

    snprintf(want, sizeof want, "/run/%s", name);
    n = strlen(path);
    m = strlen(want);
    if (n < m)
        return 0;
    for (i = 0; i < m; i++) {
        char c = path[n - m + i];
        if ((c == '\\' ? '/' : c) != want[i])
            return 0;
    }
    return 1;
}

#define CHECK_AT(path, name)                                                                             \
    do {                                                                                                 \
        const char *lt_p = (path);                                                                       \
        if (!is_at(lt_p, name)) {                                                                        \
            fprintf(stderr, "%s:%d: CHECK failed: %s is \"%s\", not %s\n", __FILE__, __LINE__, #path,    \
                    lt_p, name);                                                                         \
            lt_failures++;                                                                               \
        }                                                                                                \
    } while (0)

/* The launcher just started, in a checkout holding only itself, for a
 * player with no settings yet. */
static void started(void)
{
    static const char *const vars[] = {"GDL_DISC_DIR", "GDL_DISC_IMAGE", "GDL_DISC_PATH", "GDL_EXE",
                                       "GDL_USER_DIR", "GDL_CONFIG",     "GDL_VOLUME"};
    static const char *const old[] = {"My Games", "user", "Downloads", "elsewhere"};
    size_t i;

    for (i = 0; i < sizeof vars / sizeof vars[0]; i++)
        lt_setenv(vars[i], NULL);
    for (i = 0; i < sizeof old / sizeof old[0]; i++)
        lt_remove(lt_path(old[i]));
    lt_write(lt_path(ROOT "/play.bat"), "@echo off\n");
    lt_write(lt_path(HERE "/gdl-launcher"), "");
    lt_setenv("GDL_GAME_DIR", lt_path(HERE));
    gdl_config_load();
    a_second_later();
}

/* Closed and opened again: the settings are read from gdl.ini. */
static void restarted(void)
{
    gdl_config_load();
    a_second_later();
}

/* Play pressed with no game program there: why it won't start. */
static const char *play_says(void)
{
    static char err[600];

    err[0] = 0;
    if (lc_game_exe()[0]) {
        CHECK_STR(lc_game_exe(), ""); /* and Play not pressed: it would start */
        return err;
    }
    CHECK(lc_play(err, (int)sizeof err, 0, NULL) != 0);
    return err;
}

/* ---- the game files ---- */

static void knows_where_it_is(void)
{
    started();
    CHECK_AT(lc_exe_dir(), HERE);
    CHECK_AT(lc_root(), ROOT);
}

/* An image next to the launcher, whatever the player calls it, with another
 * game's beside it: Play takes it, and stops only at the missing program. */
static void image_of_any_name(void)
{
    static const char *const names[] = {"my disc.iso", "GAUNTLET.ISO",  "Dark Legacy (USA) [!] v1.0.Iso",
                                        "BACKUP.XISO", "backup.2.xiso", "100%s sure, it's #1 & mine.iso"};
    char now[LT_PATH];
    size_t i;

    started();
    disc_image(HERE "/0 another game.iso", OTHER, USA);
    disc_image(HERE "/not named yet", GAME, USA);
    a_second_later();
    CHECK(!lc_has_disc());
    snprintf(now, sizeof now, "%s", lt_path(HERE "/not named yet"));
    for (i = 0; i < sizeof names / sizeof names[0]; i++) {
        char name[300];

        snprintf(name, sizeof name, HERE "/%s", names[i]);
        CHECK(rename(now, lt_path(name)) == 0);
        snprintf(now, sizeof now, "%s", lt_path(name));
        a_second_later();
        CHECK(lc_has_disc());
        CHECK(!lc_has_disc_dir());
        CHECK_AT(lc_disc_where(), name);
        CHECK_AT(lc_hd_disc(), name);
        CHECK_HAS(play_says(), "next to gdl-launcher");
    }
}

/* With the launcher left open, files copied in or taken away are noticed. */
static void noticed_while_open(void)
{
    started();
    CHECK(!lc_has_disc());
    disc_folder(HERE "/disc");
    a_second_later();
    CHECK(lc_has_disc_dir());
    CHECK_AT(lc_disc_where(), HERE "/disc");
    CHECK_AT(lc_hd_disc(), HERE "/disc");
    lt_remove(lt_path(HERE "/disc"));
    a_second_later();
    CHECK(!lc_has_disc());
    CHECK_STR(lc_hd_disc(), "");
}

/* Everything there at once, then taken away from the top. */
static void order_they_are_taken_in(void)
{
    started();
    disc_folder("elsewhere/files");
    disc_image("elsewhere/named.iso", GAME, USA);
    disc_image(SHELF "/picked.iso", GAME, USA);
    disc_folder(HERE "/disc");
    disc_folder(ROOT "/assets/disc");
    disc_image(HERE "/beside.iso", GAME, USA);
    CHECK_INT(lc_disc_set(lt_path(SHELF "/picked.iso")), GDL_DISC_OK);
    lt_setenv("GDL_DISC_DIR", lt_path("elsewhere/files"));
    lt_setenv("GDL_DISC_IMAGE", lt_path("elsewhere/named.iso"));
    a_second_later();
    CHECK_AT(lc_disc_where(), "elsewhere/files");
    CHECK(lc_has_disc_dir());
    lt_setenv("GDL_DISC_DIR", NULL);
    a_second_later();
    CHECK_AT(lc_disc_where(), "elsewhere/named.iso");
    CHECK(!lc_has_disc_dir());
    lt_setenv("GDL_DISC_IMAGE", NULL);
    a_second_later();
    CHECK_AT(lc_disc_where(), SHELF "/picked.iso");
    CHECK_INT(lc_disc_set(""), GDL_DISC_OK);
    CHECK_AT(lc_disc_where(), HERE "/disc");
    lt_remove(lt_path(HERE "/disc"));
    a_second_later();
    CHECK_AT(lc_disc_where(), ROOT "/assets/disc");
    CHECK(lc_has_disc_dir());
    lt_remove(lt_path(ROOT "/assets/disc"));
    a_second_later();
    CHECK_AT(lc_disc_where(), HERE "/beside.iso");
    lt_remove(lt_path(HERE "/beside.iso"));
    a_second_later();
    /* None: the page names where the disc folder would go. */
    CHECK(!lc_has_disc());
    CHECK_STR(lc_disc_image(), "");
    CHECK_AT(lc_disc_where(), HERE "/disc");
}

/* ---- the player's pick ---- */

/* Taken at once, over what the launcher was started with, and still there
 * after a restart, with the marks gdl.ini itself uses in its name. */
static void pick_is_kept(void)
{
    static const char odd[] = SHELF "/Dark Legacy = [USA]; #1, it's mine.ISO";

    started();
    disc_folder(HERE "/disc");
    disc_image("elsewhere/named.iso", GAME, USA);
    disc_image(odd, GAME, USA);
    disc_folder(SHELF "/extracted files");
    lt_setenv("GDL_DISC_IMAGE", lt_path("elsewhere/named.iso"));
    a_second_later();
    CHECK_AT(lc_disc_where(), "elsewhere/named.iso");
    CHECK_INT(lc_disc_set(lt_path(odd)), GDL_DISC_OK);
    CHECK_AT(lc_disc_where(), odd);
    restarted();
    CHECK_AT(lc_disc_where(), odd);
    CHECK_HAS(play_says(), "next to gdl-launcher");
    /* A folder of the extracted files as well. */
    CHECK_INT(lc_disc_set(lt_path(SHELF "/extracted files")), GDL_DISC_OK);
    CHECK_AT(lc_disc_where(), SHELF "/extracted files");
    CHECK(lc_has_disc_dir());
    restarted();
    CHECK_AT(lc_disc_where(), SHELF "/extracted files");
    /* Forgotten, it stays so. */
    CHECK_INT(lc_disc_set(""), GDL_DISC_OK);
    CHECK_AT(lc_disc_where(), HERE "/disc");
    restarted();
    CHECK_AT(lc_disc_where(), HERE "/disc");
}

/* What isn't the game is refused with its own reason, and the earlier pick
 * is still the one, now and after a restart. */
static void wrong_pick_is_refused(void)
{
    static const struct {
        const char *name;
        int why;
        const char *says;
    } wrong[] = {{SHELF "/another.iso", GDL_DISC_OTHER_GAME, "another game"},
                 {SHELF "/pal.iso", GDL_DISC_NOT_US, "US"},
                 {SHELF "/holiday.iso", GDL_DISC_NOT_XBOX, "isn't an Xbox disc image"},
                 {SHELF "/cut short.iso", GDL_DISC_CUT, "Copy it again"},
                 {SHELF, GDL_DISC_NOT_XBOX, "isn't an Xbox disc image"},
                 {SHELF "/gone.iso", GDL_DISC_GONE, "moved"}};
    size_t i;

    started();
    disc_image("elsewhere/mine.iso", GAME, USA);
    disc_image(SHELF "/another.iso", OTHER, USA);
    disc_image(SHELF "/pal.iso", GAME, EUROPE);
    lt_write(lt_path(SHELF "/holiday.iso"), "pictures");
    /* A copy that stopped before the game's program. */
    lt_write_bytes(lt_path(SHELF "/cut short.iso"), lt_read(lt_path("elsewhere/mine.iso")), 34 * SECTOR);
    CHECK_INT(lc_disc_set(lt_path("elsewhere/mine.iso")), GDL_DISC_OK);
    for (i = 0; i < sizeof wrong / sizeof wrong[0]; i++) {
        CHECK_INT(lc_disc_set(lt_path(wrong[i].name)), wrong[i].why);
        CHECK_HAS(gdl_disc_check_text(wrong[i].why), wrong[i].says);
        a_second_later();
        CHECK_AT(lc_disc_where(), "elsewhere/mine.iso");
        restarted();
        CHECK_AT(lc_disc_where(), "elsewhere/mine.iso");
    }
}

/* gdl.ini can't be written (config.c writes gdl.ini.tmp first, and a folder
 * has that name): the player is told (-1), and the pick they had is the one
 * after a restart. */
static void pick_that_cannot_be_kept(void)
{
    started();
    disc_image(SHELF "/first.iso", GAME, USA);
    disc_image(SHELF "/second.iso", GAME, USA);
    CHECK_INT(lc_disc_set(lt_path(SHELF "/first.iso")), GDL_DISC_OK);
    lt_mkdirs(lt_path(USER "/gdl.ini.tmp"));
    CHECK_INT(lc_disc_set(lt_path(SHELF "/second.iso")), -1);
    lt_remove(lt_path(USER "/gdl.ini.tmp"));
    restarted();
    CHECK_AT(lc_disc_where(), SHELF "/first.iso");
}

/* The picked image's drive is out, or the file was moved: another copy next
 * to the launcher does, else Play says what to do. Back in, the pick is used
 * again with no word from the player. */
static void picked_image_goes_away(void)
{
    char away[LT_PATH];

    started();
    disc_image(SHELF "/mine.iso", GAME, USA);
    disc_image(HERE "/spare.iso", GAME, USA);
    CHECK_INT(lc_disc_set(lt_path(SHELF "/mine.iso")), GDL_DISC_OK);
    CHECK_AT(lc_disc_where(), SHELF "/mine.iso");
    snprintf(away, sizeof away, "%s", lt_path(SHELF "/moved"));
    CHECK(rename(lt_path(SHELF "/mine.iso"), away) == 0);
    a_second_later();
    CHECK_AT(lc_disc_where(), HERE "/spare.iso");
    lt_remove(lt_path(HERE "/spare.iso"));
    restarted();
    CHECK(!lc_has_disc());
    CHECK_HAS(play_says(), "weren't found");
    CHECK_HAS(play_says(), "mine.iso: It can't be opened."); /* which, and why */
    CHECK(rename(away, lt_path(SHELF "/mine.iso")) == 0);
    a_second_later();
    CHECK_AT(lc_disc_where(), SHELF "/mine.iso");
}

/* ---- no game files, or no game ---- */

/* A PC's DVD drive shows only the disc's video part: a player who copied
 * that is told so, not to choose a file they think they have. */
static void only_the_video_part(void)
{
    started();
    CHECK(!lc_disc_video_only());
    CHECK_HAS(lc_disc_help(), "Click Game files");
    CHECK_HAS(lc_disc_help(), "any name");
    lt_mkdirs(lt_path(HERE "/disc"));
    a_second_later();
    CHECK(!lc_disc_video_only());
    lt_write(lt_path(HERE "/disc/Video_TS/VTS_01_1.VOB"), "video");
    a_second_later();
    CHECK(!lc_has_disc());
    CHECK(lc_disc_video_only());
    CHECK_HAS(lc_disc_help(), "only VIDEO_TS");
    CHECK_HAS(lc_disc_help(), "full image of your disc");
    CHECK_HAS(play_says(), "only VIDEO_TS");
    /* With a real image as well, nothing is wrong. */
    disc_image(HERE "/full.iso", GAME, USA);
    a_second_later();
    CHECK(!lc_disc_video_only());
    CHECK_AT(lc_disc_where(), HERE "/full.iso");
}

static void play_refuses(void)
{
    started();
    CHECK_HAS(play_says(), "weren't found");
    CHECK_HAS(play_says(), lc_disc_help());
    /* Named by GDL_DISC_IMAGE, so not looked at before: Play says which
     * file, and what is wrong with it. */
    disc_image("elsewhere/another.iso", OTHER, USA);
    lt_setenv("GDL_DISC_IMAGE", lt_path("elsewhere/another.iso"));
    a_second_later();
    CHECK_HAS(play_says(), "another.iso can't be used");
    CHECK_HAS(play_says(), "of another game");
    CHECK_STR(lc_hd_disc(), "");
    /* All is well but for the game. */
    disc_image("elsewhere/another.iso", GAME, USA);
    a_second_later();
    CHECK_STR(lc_game_exe(), "");
    CHECK_HAS(play_says(), GAME_PROGRAM " isn't next to gdl-launcher");
    CHECK_HAS(play_says(), "Download");
}

/* The game program, taken away from the top. The files are empty, and Play
 * isn't pressed. */
static void which_game_program(void)
{
    static const char *const order[] = {"elsewhere/my own build.exe", HERE "/" GAME_PROGRAM,
                                        HERE "/boot/gdlboot.exe",     HERE "/gdlboot.exe",
                                        ROOT "/build/w32/boot/gdlboot.exe",
                                        ROOT "/build/ci-Win32/boot/gdlboot.exe"};
    size_t i, n = sizeof order / sizeof order[0];

    started();
    CHECK_STR(lc_game_exe(), "");
    for (i = 0; i < n; i++)
        lt_write(lt_path(order[i]), "");
    lt_setenv("GDL_EXE", lt_path(order[0]));
    for (i = 0; i < n; i++) {
        CHECK_AT(lc_game_exe(), order[i]);
        lt_remove(lt_path(order[i]));
        lt_setenv("GDL_EXE", NULL);
    }
    CHECK_STR(lc_game_exe(), "");
}

/* On the screens gdl.ini's note on vsync names (and a TV's 59.94 Hz, which
 * Windows calls 59), a rate within 3% of the game's 29.4 that shows each
 * frame for the same number of refreshes; on others none. */
static void vsync_rates(void)
{
    static const int fits[] = {59, 60, 90, 120, 144, 240}, none[] = {-1, 0, 50, 75, 100, 165};
    size_t i;

    for (i = 0; i < sizeof fits / sizeof fits[0]; i++) {
        double fps = lc_vsync_fps(fits[i]), each = fps > 0.0 ? fits[i] / fps : 0.5;
        double off = each - (int)(each + 0.5);

        CHECK(fps > 29.4 * 0.97 && fps < 29.4 * 1.03);
        CHECK(off > -0.001 && off < 0.001);
    }
    for (i = 0; i < sizeof none / sizeof none[0]; i++)
        CHECK(lc_vsync_fps(none[i]) == 0.0);
}

/* ---- portable mode ---- */

#define SAVE "/saves/slot 1/hero.sav"

static char msg[1200];
static uint8_t pack[150000]; /* an HD pack, more than one read of the copy */

static int has_pack(const char *name)
{
    size_t n;
    const char *got = lt_read_bytes(lt_path(name), &n);

    return n == sizeof pack && memcmp(got, pack, n) == 0;
}

/* A player who has played for a while, and what they have in their folder. */
static void played(void)
{
    size_t i;

    started();
    for (i = 0; i < sizeof pack; i++)
        pack[i] = (uint8_t)((i * 7) ^ (i >> 8));
    CHECK_INT(gdl_setting_save("GDL_VOLUME", "35"), 0);
    lt_write(lt_path(USER SAVE), "wizard, level 40");
    lt_write(lt_path(USER "/last-run.log"), "log");
    lt_write_bytes(lt_path(USER "/hd-textures.gtp"), pack, sizeof pack);
    /* Made or fetched again when needed, and big. */
    lt_write(lt_path(USER "/hd-textures-work/1.png"), "upscaled");
    lt_write(lt_path(USER "/upscaler/upscaler.exe"), "downloaded");
}

/* Nothing in the user folder has changed since played(). */
static void user_folder_untouched(void)
{
    CHECK_HAS(lt_read(lt_path(USER "/gdl.ini")), "volume = 35");
    CHECK_STR(lt_read(lt_path(USER SAVE)), "wizard, level 40");
    CHECK_STR(lt_read(lt_path(USER "/last-run.log")), "log");
    CHECK(has_pack(USER "/hd-textures.gtp"));
    CHECK_STR(lt_read(lt_path(USER "/hd-textures-work/1.png")), "upscaled");
}

/* Portable mode is off: the player's own folder is in use, as it was. */
static void still_the_user_folder(void)
{
    CHECK(!lc_portable_on());
    CHECK(!lt_exists(lt_path(HERE "/portable.txt")));
    CHECK_AT(gdl_config_path(), USER "/gdl.ini");
    restarted();
    CHECK_AT(gdl_config_path(), USER "/gdl.ini");
    CHECK_STR(gdl_setting("GDL_VOLUME"), "35");
    user_folder_untouched();
}

static void portable_brings_everything(void)
{
    played();
    disc_image(SHELF "/mine.iso", GAME, USA);
    CHECK_INT(lc_disc_set(lt_path(SHELF "/mine.iso")), GDL_DISC_OK);
    CHECK(!lc_portable_on());
    CHECK(!lc_portable_locked());
    CHECK_AT(lc_portable_game_dir(), HERE);
    CHECK_INT(lc_portable_set(1, msg, (int)sizeof msg), 0);
    CHECK_HAS(msg, "5 files were copied");
    CHECK_HAS(msg, "left as it was");
    CHECK(lc_portable_on());
    CHECK_STR(lt_read(lt_path(DATA SAVE)), "wizard, level 40");
    CHECK_STR(lt_read(lt_path(DATA "/last-run.log")), "log");
    CHECK(has_pack(DATA "/hd-textures.gtp"));
    CHECK(!lt_exists(lt_path(DATA "/hd-textures-work")));
    CHECK(!lt_exists(lt_path(DATA "/upscaler")));
    /* Used from here on: the settings, the HD pack and the pick. */
    CHECK_AT(gdl_config_path(), DATA "/gdl.ini");
    CHECK_AT(lc_user_dir(), DATA);
    CHECK_AT(lc_hd_pack(0), DATA "/hd-textures.gtp");
    CHECK_STR(gdl_setting("GDL_VOLUME"), "35");
    CHECK_INT(gdl_setting_save("GDL_VOLUME", "60"), 0);
    user_folder_untouched();
    restarted();
    CHECK(lc_portable_on());
    CHECK_STR(gdl_setting("GDL_VOLUME"), "60");
    CHECK_AT(lc_disc_where(), SHELF "/mine.iso");
    /* Asked for again, nothing happens. */
    CHECK_INT(lc_portable_set(1, msg, (int)sizeof msg), 0);
    CHECK_HAS(msg, "Already using");
}

/* On, off and on again: each folder keeps its own saves and settings. */
static void portable_and_back(void)
{
    played();
    CHECK_INT(lc_portable_set(1, msg, (int)sizeof msg), 0);
    CHECK_INT(gdl_setting_save("GDL_VOLUME", "60"), 0);
    lt_write(lt_path(DATA SAVE), "wizard, level 41");
    CHECK_INT(lc_portable_set(0, msg, (int)sizeof msg), 0);
    CHECK_HAS(msg, "already had settings");
    still_the_user_folder();
    CHECK_STR(lt_read(lt_path(DATA SAVE)), "wizard, level 41");
    CHECK_INT(lc_portable_set(1, msg, (int)sizeof msg), 0);
    CHECK_HAS(msg, "already had settings");
    CHECK(lc_portable_on());
    CHECK_STR(gdl_setting("GDL_VOLUME"), "60");
    CHECK_STR(lt_read(lt_path(DATA SAVE)), "wizard, level 41");
    user_folder_untouched();
}

/* On another computer the user folder has no settings: switched off there,
 * the player's files come along, and user-data stays. */
static void portable_off_on_a_new_computer(void)
{
    played();
    CHECK_INT(lc_portable_set(1, msg, (int)sizeof msg), 0);
    lt_remove(lt_path("user"));
    restarted();
    CHECK_INT(lc_portable_set(0, msg, (int)sizeof msg), 0);
    CHECK_HAS(msg, "copied");
    CHECK(!lc_portable_on());
    CHECK_AT(gdl_config_path(), USER "/gdl.ini");
    CHECK_STR(gdl_setting("GDL_VOLUME"), "35");
    CHECK_STR(lt_read(lt_path(USER SAVE)), "wizard, level 40");
    CHECK_STR(lt_read(lt_path(DATA SAVE)), "wizard, level 40");
}

/* What was put in user-data by hand before any settings or whole saves are
 * there is moved aside, not lost. */
static void portable_keeps_a_save_already_there(void)
{
    played();
    lt_write(lt_path(DATA SAVE), "knight, level 99");
    CHECK_INT(lc_portable_set(1, msg, (int)sizeof msg), 0);
    CHECK_STR(lt_read(lt_path(DATA SAVE)), "wizard, level 40");
    CHECK_STR(lt_read(lt_path(DATA "/saves.before/slot 1/hero.sav")), "knight, level 99");
    CHECK(has_pack(DATA "/hd-textures.gtp"));
    CHECK_STR(gdl_setting("GDL_VOLUME"), "35");
    user_folder_untouched();
}

/* GDL_USER_DIR wins over portable.txt, and the switch says so. */
static void portable_locked_by_the_environment(void)
{
    started();
    lt_setenv("GDL_USER_DIR", lt_path("elsewhere"));
    lt_mkdirs(lt_path("elsewhere"));
    restarted();
    CHECK(lc_portable_locked());
    CHECK(lc_portable_set(1, msg, (int)sizeof msg) != 0);
    CHECK_HAS(msg, "GDL_USER_DIR is set");
    CHECK_HAS(msg, lt_path("elsewhere"));
    CHECK(!lt_exists(lt_path(HERE "/portable.txt")));
    lt_write(lt_path(HERE "/portable.txt"), "");
    CHECK(!lc_portable_on());
    CHECK(lc_portable_set(0, msg, (int)sizeof msg) != 0);
    CHECK(lt_exists(lt_path(HERE "/portable.txt")));
    restarted();
    CHECK_AT(gdl_config_path(), "elsewhere/gdl.ini");
}

static int full_disk(const char *step, const char *path)
{
    return !strcmp(step, "write") && strstr(path, "hero.sav") ? ENOSPC : 0;
}

/* The game is where nothing can be written (a file in user-data's place does
 * as that), or the copy fails part of the way: the player is told, and goes
 * on with the folder they had. */
static void portable_that_cannot_be(void)
{
    played();
    lt_write(lt_path(DATA), "in the way");
    CHECK(lc_portable_set(1, msg, (int)sizeof msg) != 0);
    CHECK_HAS(msg, "can't be written to, so nothing was changed");
    CHECK_HAS(msg, "Move the game to a folder you own");
    CHECK_STR(lt_read(lt_path(DATA)), "in the way");
    still_the_user_folder();

    played();
    lc_copy_hook = full_disk;
    CHECK(lc_portable_set(1, msg, (int)sizeof msg) != 0);
    lc_copy_hook = NULL;
    CHECK_HAS(msg, "nothing was switched");
    CHECK_HAS(msg, "ree some space");
    CHECK(!lt_exists(lt_path(DATA SAVE)));
    still_the_user_folder();
}

int main(int argc, char **argv)
{
    lt_begin(argc, argv, "launcher_core");
    knows_where_it_is();
    image_of_any_name();
    noticed_while_open();
    order_they_are_taken_in();
    pick_is_kept();
    wrong_pick_is_refused();
    pick_that_cannot_be_kept();
    picked_image_goes_away();
    only_the_video_part();
    play_refuses();
    which_game_program();
    vsync_rates();
    portable_brings_everything();
    portable_and_back();
    portable_off_on_a_new_computer();
    portable_keeps_a_save_already_there();
    portable_locked_by_the_environment();
    portable_that_cannot_be();
    return lt_end("launcher_core");
}
