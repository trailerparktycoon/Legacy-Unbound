/* An update that is cut off while it puts its files in place (a power cut,
 * the window closed), and what the launcher's next start makes of it
 * (lc_update.c, docs/updater.md): the player still has every program file,
 * and a launcher that matches the game or offers the update again. The .old
 * files of an update that went in are removed, never put over a newer file,
 * and one that is the only copy is kept until it can be put back.
 * Also: a release without the game is refused, and a read-only file doesn't
 * stop the next update.
 *
 * The download (gdl_http_*), the zip (lc_zip_unpack), the settings and the
 * folders are the test's own; argv[1] is a scratch folder, made and removed
 * here. On Windows this target renames MoveFileExA to test_MoveFileExA, so
 * that any move can be the update's last, and Sleep to test_Sleep. The Mac's
 * and Linux's updates run ditto and tar: there only the next start is
 * checked, and on Linux what an update by 0.9.8 left. */
#include "gdl_platform.h"
#include "launcher_core.h"
#include "lc_update.h"
#include "lc_zip.h"

#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#ifdef _WIN32
#include <direct.h>
#include <io.h>
#define make_dir(p) _mkdir(p)
#define remove_dir(p) _rmdir(p)
#define GAME "gdl.exe"
#define LAUNCHER "gdl-launcher.exe"
#else
#include <unistd.h>
#define make_dir(p) mkdir(p, 0755)
#define remove_dir(p) rmdir(p)
#define GAME "gdl"
#define LAUNCHER "gdl-launcher"
#endif

static int failures;
static const char *when = ""; /* what is being checked */
static int at;                /* the move the update was cut off at */

#define CHECK(c)                                                                                        \
    do {                                                                                                \
        if (!(c)) {                                                                                     \
            fprintf(stderr, "%s:%d: CHECK failed: %s (%s, %d)\n", __FILE__, __LINE__, #c, when, at);    \
            failures++;                                                                                 \
        }                                                                                               \
    } while (0)

/* ---- the install ---- */

static char dir[800];

/* A name in the install; good until 4 more calls. */
static const char *in_dir(const char *name)
{
    static char ring[4][1000];
    static int k;

    k = (k + 1) % 4;
    snprintf(ring[k], sizeof ring[k], "%s/%s", dir, name);
    return ring[k];
}

static void write_text(const char *path, const char *text)
{
    FILE *f = fopen(path, "wb");

    if (!f || fputs(text, f) < 0) {
        fprintf(stderr, "CHECK failed: the test can't write %s\n", path);
        exit(1);
    }
    fclose(f);
}

static int there(const char *name)
{
    struct stat st;
    return stat(in_dir(name), &st) == 0;
}

static int holds(const char *name, const char *text)
{
    char got[64];
    FILE *f = fopen(in_dir(name), "rb");
    size_t n;

    if (!f)
        return 0;
    n = fread(got, 1, sizeof got - 1, f);
    fclose(f);
    got[n] = 0;
    return !strcmp(got, text);
}

const char *lc_exe_dir(void)
{
    return dir;
}

const char *lc_user_dir(void)
{
    return dir;
}

const char *lc_app_bundle(void)
{
#ifdef __APPLE__
    static char app[1000];
    snprintf(app, sizeof app, "%s/" LC_MAC_APP, dir);
    return app;
#else
    return "";
#endif
}

const char *gdl_setting(const char *env)
{
    return getenv(env);
}

/* ---- the release ---- */

static const char zip[] = "stands in for the release's zip";
static char sums[200];                          /* its SHA256SUMS */
static const char *release = "new";             /* what each of its files holds */
static const char *without;                     /* a file it lacks */

int gdl_http_available(void)
{
    return 1;
}

int gdl_http_token_allowed(const char *url)
{
    (void)url;
    return 0;
}

int gdl_http_get(const char *url, const char *accept, const char *token, const char *save_path, char **body,
                 size_t *len, GdlHttpProgress progress, void *user, char *err, int errsz)
{
    (void)url, (void)accept, (void)token, (void)progress, (void)user, (void)err, (void)errsz;
    if (save_path) {
        write_text(save_path, zip);
        return 0;
    }
    *body = (char *)malloc(sizeof sums);
    if (!*body)
        return -1;
    memcpy(*body, sums, sizeof sums);
    *len = strlen(sums);
    return 0;
}

/* The install has the first four; every release has them all. */
static const char *const names[] = {"gdl-launcher.exe", "gdl.exe", "SDL2.dll", "LICENSE.txt", "NOTICE.md"};
enum { FIRST = 4, ALL = 5 };

int lc_zip_unpack(const char *path, const char *top, const char *const allowed[], int present[], const char *to,
                  char *err, int errsz)
{
    char p[1000];
    int i, k;

    (void)path, (void)top, (void)err, (void)errsz;
    for (i = 0; allowed[i]; i++) {
        present[i] = 0;
        for (k = 0; k < ALL; k++)
            if (!strcmp(allowed[i], names[k]) && (!without || strcmp(without, names[k]) != 0))
                present[i] = 1;
        if (present[i]) {
            snprintf(p, sizeof p, "%s/%s", to, allowed[i]);
            write_text(p, release);
        }
    }
    return 0;
}

#ifdef _WIN32

/* ---- Windows: the whole update ---- */

static LcUpdate u;
static jmp_buf cut;
static int moves, last = -1; /* cut off instead of move number last; -1: never */
static int soft;             /* that move only fails, and the update goes on */

/* Renamed by the target, as lc_update.c's calls are. */
int __stdcall MoveFileExA(const char *from, const char *to, unsigned long flags)
{
    if (moves++ == last) {
        if (soft)
            return 0;
        longjmp(cut, 1);
    }
    if ((flags & 1) && _access(from, 0) == 0) /* MOVEFILE_REPLACE_EXISTING */
        remove(to);
    return rename(from, to) == 0;
}

static FILE *held; /* open in another program: Windows won't move or remove it */

/* Renamed too: the other program lets go while the launcher waits. */
void __stdcall Sleep(unsigned long ms)
{
    (void)ms;
    if (held)
        fclose(held);
    held = NULL;
}

static void make_release(void)
{
    GdlSha256 h;
    unsigned char d[32];
    char hex[65];

    gdl_sha256_init(&h);
    gdl_sha256_update(&h, zip, sizeof zip - 1);
    gdl_sha256_final(&h, d);
    gdl_sha256_hex(d, hex);
    snprintf(sums, sizeof sums, "%s  %s\n", hex, LC_WIN_ASSET);
    snprintf(u.rel.assets[0].name, sizeof u.rel.assets[0].name, "%s", LC_WIN_ASSET);
    snprintf(u.rel.assets[1].name, sizeof u.rel.assets[1].name, "SHA256SUMS");
    u.rel.nassets = 2;
}

static void old_install(void)
{
    int i;

    for (i = 0; i < FIRST; i++)
        write_text(in_dir(names[i]), "old");
    remove(in_dir(names[FIRST]));
}

/* The first n files hold text, and nothing of the update's own is left. */
static int all_hold(int n, const char *text)
{
    char old[64];
    int i, ok = !there("update");

    for (i = 0; i < ALL; i++) {
        snprintf(old, sizeof old, "%s.old", names[i]);
        ok = ok && !there(old) && (i < n ? holds(names[i], text) : !there(names[i]));
    }
    return ok;
}

/* Cut off at each move in turn, then the launcher started again. */
static void cut_off(void)
{
    int i;

    when = "cut off at move";
    for (at = 0;; at++) {
        old_install();
        moves = 0;
        last = at;
        if (setjmp(cut) == 0) {
            CHECK(lc_update_apply(&u) == 0);
            break; /* it ended before move number at: every move was cut off once */
        }
        last = -1;
        if (!there(LAUNCHER)) { /* in its own two moves: nothing starts, but it isn't lost */
            CHECK(holds(LAUNCHER ".old", "old"));
            rename(in_dir(LAUNCHER ".old"), in_dir(LAUNCHER));
        }
        lc_update_cleanup();
        for (i = 0; i < FIRST; i++)
            CHECK(there(names[i]));
        /* A new launcher never offers this release again. */
        CHECK(holds(LAUNCHER, "old") || all_hold(ALL, "new"));
        CHECK(!there(GAME ".old") && !there("update"));
        CHECK(lc_update_apply(&u) == 0);
        lc_update_cleanup();
        CHECK(all_hold(ALL, "new"));
    }
    last = -1;
    CHECK(at > 0);
    CHECK(all_hold(ALL, "new"));
    at = 0;
}

/* A virus scanner has the only copy of the game open at the next start: it
 * is kept, and put back at the start after that. */
static void held_open(void)
{
    when = "the only copy open in another program";
    old_install();
    rename(in_dir(GAME), in_dir(GAME ".old"));
    held = fopen(in_dir(GAME ".old"), "rb");
    CHECK(held != NULL);
    lc_update_cleanup();
    CHECK(holds(GAME ".old", "old"));
    Sleep(0);
    lc_update_cleanup();
    CHECK(all_hold(FIRST, "old"));
}

/* An update taken while gdl.exe.old is still the only copy of the game: put
 * back if a file fails, replaced if none does. */
static void only_old(void)
{
    when = "an update fails while the .old is the only copy, at move";
    soft = 1;
    for (at = 0; at < 2; at++) { /* the game's one move, then the next file's first */
        old_install();
        rename(in_dir(GAME), in_dir(GAME ".old"));
        moves = 0;
        last = at;
        CHECK(lc_update_apply(&u) == -1 && u.state == LU_FAILED);
        CHECK(all_hold(FIRST, "old"));
    }
    at = 0;
    last = -1;
    soft = 0;
    when = "an update goes in while the .old is the only copy";
    old_install();
    rename(in_dir(GAME), in_dir(GAME ".old"));
    CHECK(lc_update_apply(&u) == 0);
    CHECK(all_hold(ALL, "new"));
}

/* A launcher and a game that don't match are never installed. */
static void half_a_release(void)
{
    when = "a zip without the game";
    old_install();
    without = GAME;
    CHECK(lc_update_apply(&u) == -1 && u.state == LU_FAILED);
    CHECK(strstr(u.err, "has no " GAME "; nothing was changed") != NULL);
    CHECK(all_hold(FIRST, "old"));
    when = "a zip without the launcher";
    old_install();
    without = LAUNCHER;
    CHECK(lc_update_apply(&u) == -1 && u.state == LU_FAILED);
    CHECK(strstr(u.err, "has no " LAUNCHER "; nothing was changed") != NULL);
    CHECK(all_hold(FIRST, "old"));
    without = NULL;
}

/* A read-only file is replaced like any other, now and the next time, and
 * its .old goes at the next start. */
static void read_only(void)
{
    when = "a read-only file";
    old_install();
    _chmod(in_dir("LICENSE.txt"), _S_IREAD);
    CHECK(lc_update_apply(&u) == 0);
    CHECK(all_hold(ALL, "new"));
    release = "newer";
    CHECK(lc_update_apply(&u) == 0);
    CHECK(all_hold(ALL, "newer"));
    release = "new";
    when = "a start with a read-only .old";
    _chmod(in_dir("LICENSE.txt.old"), _S_IREAD | _S_IWRITE);
    write_text(in_dir("LICENSE.txt.old"), "old");
    _chmod(in_dir("LICENSE.txt.old"), _S_IREAD);
    lc_update_cleanup();
    CHECK(!there("LICENSE.txt.old"));
    _chmod(in_dir("LICENSE.txt.old"), _S_IREAD | _S_IWRITE);
    remove(in_dir("LICENSE.txt.old"));
}

#endif

/* ---- the next start, on every system ---- */

#ifndef __APPLE__
/* The next start. On Linux only 0.9.8 and older made .old names, and their
 * update/stage/ says they are an update's and not the player's. */
static void next_start(void)
{
#ifdef __linux__
    make_dir(in_dir("update"));
    make_dir(in_dir("update/stage"));
#endif
    lc_update_cleanup();
    CHECK(!there("update"));
}
#endif

/* An update that went in leaves the .old of a program that was running. */
static void after_a_good_update(void)
{
    when = "a start after a good update";
#ifdef __APPLE__
    make_dir(in_dir(LC_MAC_APP));
    write_text(in_dir(LC_MAC_APP "/new"), "new");
    make_dir(in_dir(LC_MAC_APP ".old"));
    write_text(in_dir(LC_MAC_APP ".old/old"), "old");
    lc_update_cleanup();
    CHECK(holds(LC_MAC_APP "/new", "new"));
    CHECK(!there(LC_MAC_APP ".old"));
    remove(in_dir(LC_MAC_APP "/new"));
    remove_dir(in_dir(LC_MAC_APP));
#else
    write_text(in_dir(LAUNCHER), "new");
    write_text(in_dir(GAME), "new");
    write_text(in_dir(LAUNCHER ".old"), "old");
    write_text(in_dir(GAME ".old"), "old");
    next_start();
    CHECK(holds(LAUNCHER, "new") && holds(GAME, "new"));
    CHECK(!there(LAUNCHER ".old") && !there(GAME ".old"));
    /* The game's alone: it still ran when the launcher's went. */
    write_text(in_dir(GAME ".old"), "old");
    next_start();
    CHECK(holds(LAUNCHER, "new") && holds(GAME, "new"));
    CHECK(!there(GAME ".old"));
#endif
}

#ifndef __APPLE__
/* The .old is the only copy left: it is put back. */
static void after_a_cut_off_one(void)
{
    when = "a start with the game missing";
    write_text(in_dir(LAUNCHER), "old");
    remove(in_dir(GAME));
    write_text(in_dir(GAME ".old"), "old");
    next_start();
    CHECK(holds(LAUNCHER, "old") && holds(GAME, "old"));
    CHECK(!there(GAME ".old"));
}
#endif

int main(int argc, char **argv)
{
    int i;

    snprintf(dir, sizeof dir, "%s", argc > 1 ? argv[1] : "update_cut_off-scratch");
    make_dir(dir);
#ifdef _WIN32
    _putenv("GDL_UPDATE_MODE=apply");
    make_release();
    cut_off();
    held_open();
    only_old();
    half_a_release();
    read_only();
#endif
    after_a_good_update();
#ifndef __APPLE__
    after_a_cut_off_one();
#endif
    remove(in_dir(LAUNCHER));
    remove(in_dir(GAME));
    for (i = 0; i < ALL; i++)
        remove(in_dir(names[i]));
    remove_dir(dir);
    if (failures) {
        fprintf(stderr, "update_cut_off: %d failed\n", failures);
        return 1;
    }
    printf("update_cut_off: ok\n");
    return 0;
}
