/* The user folder's copy for portable mode (lc_copy.c): stopped at every
 * step by an error or by the app closing, the folder it goes to is as it
 * was, and the next try copies everything. Made-up files only.
 *
 *     test_lc_copy <scratch folder> */
#include "lc_copy.h"

#include <errno.h>
#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <direct.h>
#define MKDIR(p) _mkdir(p)
#define RMDIR(p) _rmdir(p)
#else
#include <fcntl.h>
#include <unistd.h>
#define MKDIR(p) mkdir(p, 0755)
#define RMDIR(p) rmdir(p)
#endif

static int failures;
#define CHECK(c)                                                                                                     \
    do {                                                                                                             \
        if (!(c)) {                                                                                                  \
            printf("%s:%d: CHECK failed (step %d): %s\n", __FILE__, __LINE__, at, #c);                               \
            failures++;                                                                                              \
        }                                                                                                            \
    } while (0)

static int at;             /* the step that goes wrong, -1 none */
static int steps, err_no;  /* steps so far; the error to give, 0: the app closes */
static const char *only_step;
static jmp_buf closed;

static int hook(const char *step, const char *path)
{
    (void)path;
    if (only_step && strcmp(step, only_step) != 0)
        return 0;
    if (steps++ != at)
        return 0;
    if (!err_no)
        longjmp(closed, 1);
    return err_no;
}

static char base[700];

static const char *in(const char *dir, const char *name)
{
    static char p[4][1000];
    static int i;
    char *out = p[i++ & 3];
    snprintf(out, sizeof p[0], "%s/%s%s%s", base, dir, name ? "/" : "", name ? name : "");
    return out;
}

static void put(const char *path, const char *text, size_t n)
{
    FILE *f = fopen(path, "wb");
    CHECK(f != NULL);
    if (f) {
        CHECK(fwrite(text, 1, n, f) == n);
        CHECK(fclose(f) == 0);
    }
}

/* 1 when path holds exactly these bytes. */
static int holds(const char *path, const char *text, size_t n)
{
    static char buf[200001];
    FILE *f = fopen(path, "rb");
    size_t got;

    if (!f)
        return 0;
    got = fread(buf, 1, sizeof buf, f);
    fclose(f);
    return got == n && memcmp(buf, text, n) == 0;
}

static int there(const char *path)
{
    struct stat s;
    return stat(path, &s) == 0;
}

/* The made-up user folder: settings, eight saves, a big file, a log. */
static char big[200000];
static const char *const files[] = {"gdl.ini", "sync-state.txt", "last-run.log", "hd.gtp",
                                    "U/000000000030/Game.xsv", "U/000000000031/Game.xsv", "U/000000000032/Game.xsv",
                                    "U/000000000033/Game.xsv", "U/000000000034/Game.xsv", "U/000000000035/Game.xsv",
                                    "U/000000000036/Game.xsv", "U/000000000037/Game.xsv", "backups/saves-1.lus",
                                    "T/empty"};
#define NFILES (sizeof files / sizeof files[0])

static size_t text_of(size_t i, char *out)
{
    if (!strcmp(files[i], "hd.gtp")) {
        memcpy(out, big, sizeof big);
        return sizeof big;
    }
    if (!strcmp(files[i], "T/empty"))
        return 0;
    return (size_t)sprintf(out, "[%s]\nkey = value %d\n", files[i], (int)i);
}

static void folders(const char *dir)
{
    MKDIR(in(dir, NULL));
    MKDIR(in(dir, "U"));
    MKDIR(in(dir, "T"));
    MKDIR(in(dir, "backups"));
    for (int s = 0; s < 8; s++) {
        char d[32];
        snprintf(d, sizeof d, "U/0000000000%02X", '0' + s);
        MKDIR(in(dir, d));
    }
}

static int whole(const char *dir, size_t i)
{
    static char text[200000];
    size_t n = text_of(i, text);
    return holds(in(dir, files[i]), text, n);
}

/* Everything a run leaves in a folder of the test's, gone. */
static void clear(const char *dir)
{
    static const char *const suffix[] = {"", ".before", ".before2"};
    char p[1000];

    for (int k = 0; k < 6; k++) { /* also in the staging folder, and moved aside */
        char d[100];
        snprintf(d, sizeof d, "%s%s", dir, k & 1 ? "/.copying" : "");
        for (size_t i = 0; i < NFILES; i++) {
            const char *slash = strchr(files[i], '/');
            snprintf(p, sizeof p, "%.*s%s%s", slash ? (int)(slash - files[i]) : 200, files[i], suffix[k / 2],
                     slash ? slash : "");
            remove(in(d, p));
        }
        for (int s = 0; s < 8; s++) {
            snprintf(p, sizeof p, "U%s/0000000000%02X", suffix[k / 2], '0' + s);
            RMDIR(in(d, p));
        }
        snprintf(p, sizeof p, "U%s", suffix[k / 2]);
        RMDIR(in(d, p));
        snprintf(p, sizeof p, "T%s", suffix[k / 2]);
        RMDIR(in(d, p));
        snprintf(p, sizeof p, "backups%s", suffix[k / 2]);
        RMDIR(in(d, p));
    }
    RMDIR(in(dir, ".copying"));
    RMDIR(in(dir, NULL));
}

static LcCopy c;

/* The system closes a program's files with it, and Windows can't remove one
 * that is still open. Here the program goes on after each stop: left open,
 * they reach the Mac's limit of 256. */
#ifdef _WIN32
#define files_mark() ((void)0)
#define files_close() ((void)_fcloseall())
#else
#define MAX_FD 256
static char was_open[MAX_FD]; /* before the first try: not the copy's */

static void files_mark(void)
{
    for (int fd = 0; fd < MAX_FD; fd++)
        was_open[fd] = fcntl(fd, F_GETFD) != -1;
}

static void files_close(void)
{
    for (int fd = 0; fd < MAX_FD; fd++)
        if (!was_open[fd])
            close(fd);
}
#endif

/* One try with step `at` going wrong: lc_copy's answer, or -2 when closed. */
static int try_copy(const char *const *only, const char *const *aside)
{
    volatile int rc = -2;

    steps = 0;
    if (setjmp(closed) == 0)
        rc = lc_copy(in("from", NULL), in("to", NULL), only, aside, NULL, &c);
    else
        files_close();
    return rc;
}

static void fresh_to(int with_old)
{
    clear("to");
    MKDIR(in("to", NULL));
    if (with_old) { /* a cut gdl.ini and a save that isn't whole */
        put(in("to", "gdl.ini"), "", 0);
        put(in("to", "own.txt"), "mine", 4);
        MKDIR(in("to", "U"));
        MKDIR(in("to", "U/000000000030"));
        put(in("to", "U/000000000030/Game.xsv"), "", 0);
    }
}

int main(int argc, char **argv)
{
    static const char *const saves[] = {"U", NULL}, *const state[] = {"sync-state.txt", NULL};
    char text[300];
    int total = 0;

    snprintf(base, sizeof base, "%s", argc > 1 ? argv[1] : ".");
    files_mark();
    at = -1;
    for (size_t i = 0; i < sizeof big; i++)
        big[i] = (char)(i * 7 + i / 251);
    remove(in("to", "own.txt"));
    clear("to");
    clear("from");
    folders("from");
    for (size_t i = 0; i < NFILES; i++) {
        static char t[200000];
        size_t n = text_of(i, t);
        put(in("from", files[i]), t, n);
    }
    lc_copy_hook = hook;

    /* Every step, stopped by each error and by the app closing, into an
     * empty folder and into one with what an older version's cut copy left. */
    for (int old = 0; old < 2; old++)
        for (int e = 0; e < 3; e++) {
            err_no = e == 0 ? 0 : e == 1 ? ENOSPC : EACCES;
            for (at = 0;; at++) {
                int rc;
                if (at == 1000) {
                    printf("lc_copy: CHECK failed: the copy never goes through\n");
                    return 1;
                }
                fresh_to(old);
                rc = try_copy(NULL, NULL);
                if (rc == 0 && steps <= at)
                    break;
                total++;
                if (rc == 0) { /* only a log may be missing */
                    CHECK(!there(in("to", "last-run.log")) && c.files == (int)NFILES - 1);
                    fresh_to(old);
                } else if (e == 0) {
                    CHECK(rc == -2);
                    /* What is in place is whole, and the saves come last. */
                    CHECK(!there(in("to", "U/000000000037")) || whole("to", 0));
                    for (size_t i = 0; i < NFILES && !old; i++)
                        CHECK(!there(in("to", files[i])) || whole("to", i));
                } else {
                    CHECK(rc == -1 && c.why != LC_COPY_OK && c.bad[0]);
                    CHECK(e != 1 || c.why == LC_COPY_FULL || c.why == LC_COPY_READ);
                    CHECK(!there(in("to", ".copying")));
                    for (size_t i = 0; i < NFILES; i++) {
                        int left = old && (i == 0 || i == 4);
                        CHECK(left ? holds(in("to", files[i]), "", 0) : !there(in("to", files[i])));
                    }
                    CHECK(!there(in("to", "gdl.ini.before")) && !there(in("to", "U.before")));
                }
                /* The next try goes through. */
                {
                    int was = at;
                    lc_copy_free(&c);
                    at = -1;
                    CHECK(try_copy(NULL, NULL) == 0);
                    at = was;
                }
                for (size_t i = 0; i < NFILES; i++)
                    CHECK(whole("to", i) && whole("from", i));
                CHECK(!there(in("to", ".copying")));
                CHECK(!old || holds(in("to", "own.txt"), "mine", 4));
                lc_copy_free(&c);
            }
            CHECK(c.files == (int)NFILES);
            CHECK(!old || holds(in("to", "gdl.ini.before"), "", 0));
            /* Taken out again (portable.txt couldn't be written). */
            CHECK(lc_copy_undo(&c) == 0);
            CHECK(!there(in("to", "hd.gtp")) && !there(in("to", ".copying")));
            CHECK(old ? holds(in("to", "gdl.ini"), "", 0) && there(in("to", "U/000000000030"))
                      : !there(in("to", "gdl.ini")) && !there(in("to", "U")));
            lc_copy_free(&c);
        }
    at = -1;

    /* Only the saves, into a folder with settings: those stay, and what its
     * last sync said about other saves goes. */
    remove(in("to", "own.txt"));
    fresh_to(0);
    put(in("to", "gdl.ini"), "[own]\na = 1\n", 12);
    put(in("to", "sync-state.txt"), "revision 9\n", 11);
    CHECK(try_copy(saves, state) == 0 && c.files == 8);
    CHECK(holds(in("to", "gdl.ini"), "[own]\na = 1\n", 12));
    CHECK(whole("to", 4) && whole("to", 11) && !there(in("to", "hd.gtp")));
    CHECK(!there(in("to", "sync-state.txt")) && holds(in("to", "sync-state.txt.before"), "revision 9\n", 11));
    lc_copy_free(&c);
    /* No space for one: nothing moved. */
    fresh_to(0);
    put(in("to", "sync-state.txt"), "revision 9\n", 11);
    at = 3;
    err_no = ENOSPC;
    only_step = "write";
    CHECK(try_copy(saves, state) == -1 && c.why == LC_COPY_FULL && strstr(c.bad, "Game.xsv"));
    CHECK(there(in("to", "sync-state.txt")) && !there(in("to", "U")));
    lc_copy_free(&c);
    err_no = EFBIG;
    CHECK(try_copy(saves, state) == -1 && c.why == LC_COPY_BIG);
    lc_copy_free(&c);
    /* A log that can't be read is left out; a save that can't be isn't. */
    only_step = "read";
    err_no = EACCES;
    for (at = 0; at < 40; at++) {
        int rc;
        fresh_to(0);
        rc = try_copy(NULL, NULL);
        CHECK(rc == 0 || c.why == LC_COPY_READ);
        CHECK(rc != 0 || steps <= at || !there(in("to", "last-run.log")));
        CHECK(rc != 0 || whole("to", 5));
        lc_copy_free(&c);
        if (rc == 0 && steps <= at)
            break;
    }
    CHECK(at < 40);
    only_step = NULL;
    at = -1;

    /* The folder it goes to inside the one it comes from (the game kept in
     * the user folder): it isn't copied into itself. */
    clear("to");
    MKDIR(in("from", "game"));
    MKDIR(in("from", "game/user-data"));
    put(in("from", "game/gdl"), "program", 7);
    snprintf(text, sizeof text, "%.250s", "game");
    CHECK(lc_copy(in("from", NULL), in("from", "game/user-data"), NULL, NULL, in("from", "game"), &c) == 0);
    CHECK(c.files == (int)NFILES);
    CHECK(there(in("from", "game/user-data/U/000000000037/Game.xsv")) && !there(in("from", "game/user-data/game")));
    CHECK(lc_copy_undo(&c) == 0);
    lc_copy_free(&c);
    /* ... with no word of the game's folder either. */
    CHECK(lc_copy(in("from", NULL), in("from", "game/user-data"), NULL, NULL, NULL, &c) == 0);
    CHECK(there(in("from", "game/user-data/game/gdl")) && !there(in("from", "game/user-data/game/user-data")));
    CHECK(lc_copy_undo(&c) == 0);
    lc_copy_free(&c);
    remove(in("from", "game/gdl"));
    RMDIR(in("from", "game/user-data"));
    RMDIR(in("from", "game"));

#ifndef _WIN32
    /* A link round in a circle stops the copy, not the machine; one that
     * leads nowhere is a file that can't be read; a pipe isn't a file. */
    fresh_to(0);
    CHECK(symlink(".", in("from", "round")) == 0);
    CHECK(try_copy(NULL, NULL) == -1 && c.why == LC_COPY_PATH && !there(in("to", ".copying")));
    lc_copy_free(&c);
    remove(in("from", "round"));
    CHECK(symlink("nowhere", in("from", "gone.gtp")) == 0);
    CHECK(try_copy(NULL, NULL) == -1 && c.why == LC_COPY_READ && strstr(c.bad, "gone.gtp"));
    lc_copy_free(&c);
    remove(in("from", "gone.gtp"));
    CHECK(mkfifo(in("from", "pipe"), 0600) == 0);
    CHECK(try_copy(NULL, NULL) == 0 && c.files == (int)NFILES && !there(in("to", "pipe")));
    lc_copy_free(&c);
    remove(in("from", "pipe"));
#endif
    /* Nothing there to copy from is an error, not an empty copy. */
    fresh_to(0);
    CHECK(lc_copy(in("nowhere", NULL), in("to", NULL), NULL, NULL, NULL, &c) == -1 && c.why == LC_COPY_READ);
    lc_copy_free(&c);
    clear("to");
    clear("from");

    if (failures) {
        printf("lc_copy: %d check(s) failed\n", failures);
        return 1;
    }
    printf("lc_copy: ok (%d stops)\n", total);
    return 0;
}
