/* Where a run's files go (src/game/run_dir.c, gdl_run.h): the crash reports,
 * missing.txt and the log of the run before. The problem report looks for them
 * in the settings folder (docs/report.md), so they have to land there; and the
 * player's saves and gdl.ini are in that folder too, so the clean-up at each
 * start may remove old crash and desync reports and nothing else.
 *
 * run_dir.c is included whole: it finds its folder once in a run, and the test
 * has to make it look again. Run as test_run_dir <folder>, a folder of its own
 * that CMake names; everything is under it, the player's home included. */
#include "../run_dir.c"

#ifdef _WIN32
#include <sys/utime.h>
#define chdir _chdir
#define rmdir _rmdir
#define utime _utime
#define utimbuf _utimbuf
#else
#include <utime.h>
#endif

static int failures;
#define CHECK(c)                                                                                                     \
    do {                                                                                                             \
        if (!(c)) {                                                                                                  \
            printf("%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #c);                                            \
            failures++;                                                                                              \
        }                                                                                                            \
    } while (0)

static int says(const char *got, const char *want)
{
    if (strcmp(got, want) == 0)
        return 1;
    printf("  got  \"%s\"\n  want \"%s\"\n", got, want);
    return 0;
}

/* ---- files ------------------------------------------------------------ */

static char base[600], root[700]; /* the test's folder, and the one of the check that runs now */

/* root/leaf, in one of eight buffers. */
static const char *at(const char *leaf)
{
    static char buf[8][1100];
    static int k;
    char *b = buf[k++ & 7];

    snprintf(b, sizeof buf[0], "%s/%s", root, leaf);
    return b;
}

typedef struct Names {
    int n;
    char name[64][80];
} Names;

static void add_name(Names *l, const char *name)
{
    if (strcmp(name, ".") != 0 && strcmp(name, "..") != 0 && l->n < 64)
        snprintf(l->name[l->n++], sizeof l->name[0], "%s", name);
}

static void look(const char *in, Names *l)
{
#ifdef _WIN32
    char all[1200];
    WIN32_FIND_DATAA fd;
    HANDLE h;

    l->n = 0;
    snprintf(all, sizeof all, "%s/*", in);
    if ((h = FindFirstFileA(all, &fd)) == INVALID_HANDLE_VALUE)
        return;
    do
        add_name(l, fd.cFileName);
    while (FindNextFileA(h, &fd));
    FindClose(h);
#else
    DIR *d = opendir(in);
    struct dirent *e;

    l->n = 0;
    if (!d)
        return;
    while ((e = readdir(d)) != NULL)
        add_name(l, e->d_name);
    closedir(d);
#endif
}

static void wipe(const char *path)
{
    if (portable_is_dir(path)) {
        Names l;
        look(path, &l);
        for (int i = 0; i < l.n; i++) {
            char p[1200];
            snprintf(p, sizeof p, "%s/%s", path, l.name[i]);
            wipe(p);
        }
        rmdir(path);
    } else {
        remove(path);
    }
}

static void put(const char *path, const char *text)
{
    FILE *f = fopen(path, "wb");

    CHECK(f != NULL);
    if (f) {
        CHECK(fputs(text, f) >= 0);
        fclose(f);
    }
}

/* put, last written at (seconds after a fixed day). */
static void put_at(const char *path, int seconds)
{
    struct utimbuf t;

    put(path, "a report\n");
    t.actime = t.modtime = (time_t)1700000000 + seconds;
    CHECK(utime(path, &t) == 0);
}

static int there(const char *path)
{
    struct stat st;
    return stat(path, &st) == 0;
}

static const char *text_of(const char *path)
{
    static char b[200];
    FILE *f = fopen(path, "rb");
    size_t n = f ? fread(b, 1, sizeof b - 1, f) : 0;

    b[n] = 0;
    if (f)
        fclose(f);
    return b;
}

static void env(const char *name, const char *value)
{
#ifdef _WIN32
    char b[1200];
    snprintf(b, sizeof b, "%s=%s", name, value);
    _putenv(b);
#else
    setenv(name, value, 1);
#endif
}

/* An empty folder, and an environment with nothing in it but a home there and
 * a game folder without portable.txt. A new one each time: on Windows a file a
 * virus scanner still has open can outlast its removal. */
static void start(void)
{
    static int turn;

    snprintf(root, sizeof root, "%s/%d", base, ++turn);
    make_dirs(root);
    CHECK(chdir(root) == 0);
    snprintf(dir, sizeof dir, "%s", at("game"));
    make_dirs(dir);
    env("GDL_USER_DIR", "");
    env("GDL_HEADLESS", "");
    env("GDL_RESTARTED", "");
    env("GDL_GAME_DIR", at("game"));
    env("APPDATA", at("home"));
    env("HOME", at("home"));
    env("XDG_DATA_HOME", "");
    dir[0] = 0;
}

/* The folder a fresh run picks. */
static const char *picked(void)
{
    dir[0] = 0;
    return gdl_run_dir();
}

/* ---- the checks ------------------------------------------------------- */

#if defined(_WIN32)
#define PER_USER "home/gdl-port/gdl"
#elif defined(__APPLE__)
#define PER_USER "home/Library/Application Support/gdl-port/gdl"
#else
#define PER_USER "home/.local/share/gdl-port/gdl"
#endif

/* The settings folder, found in the same order as src/platform/sdl/config.c
 * finds gdl.ini's: GDL_USER_DIR, user-data next to a portable game, SDL's
 * folder. Always made, so a crash can write there. */
static void test_folder(void)
{
    start();
    CHECK(says(picked(), at(PER_USER)));
    CHECK(portable_is_dir(at(PER_USER)));
#if !defined(_WIN32) && !defined(__APPLE__)
    env("XDG_DATA_HOME", at("xdg"));
    CHECK(says(picked(), at("xdg/gdl-port/gdl")));
    CHECK(portable_is_dir(at("xdg/gdl-port/gdl")));
#endif
    /* A portable game takes everything with it on its USB stick. */
    put(at("game/portable.txt"), "");
    CHECK(says(picked(), at("game/user-data")));
    CHECK(portable_is_dir(at("game/user-data")));
    /* Headless runs write in the working folder, not in a player's; 0 is not
     * headless. */
    env("GDL_HEADLESS", "0");
    CHECK(says(picked(), at("game/user-data")));
    env("GDL_HEADLESS", "1");
    CHECK(says(picked(), "gdl-user"));
    CHECK(portable_is_dir(at("gdl-user")));
    /* The folder that was asked for wins over them all. */
    env("GDL_USER_DIR", at("asked"));
    CHECK(says(picked(), at("asked")));
    CHECK(portable_is_dir(at("asked")));
}

/* No home at all (a service, a stripped environment): the working folder. */
static void test_no_home(void)
{
    start();
    env("APPDATA", "");
    env("HOME", "");
    CHECK(says(picked(), "gdl-user"));
    CHECK(portable_is_dir(at("gdl-user")));
}

/* Folder names players have: spaces, signs that mean something to printf or a
 * shell, a slash at the end, folders that aren't there yet. */
static void test_odd_names(void)
{
    static const char *const odd[] = {
        "My Games/Gauntlet (old PC)", "100% done/%s%d", "R&D; it's $HOME", "a.b/.hidden",
#ifndef _WIN32
        "Zo\xc3\xab/\xe3\x81\x9f\xe3\x82\x8d\xe3\x81\x86", /* Windows reads these in its own code page */
#endif
    };
    char b[1200];

    for (size_t i = 0; i < sizeof odd / sizeof odd[0]; i++) {
        start();
        snprintf(b, sizeof b, "%s//", at(odd[i]));
        env("GDL_USER_DIR", b);
        CHECK(says(picked(), at(odd[i])));
        CHECK(portable_is_dir(at(odd[i])));
        snprintf(b, sizeof b, "%s/crash-1.txt", at(odd[i]));
        CHECK(says(gdl_run_path("crash-1.txt"), b));
        put(gdl_run_path("crash-1.txt"), "x");
        gdl_run_prune();
        CHECK(there(b));
    }
#ifdef _WIN32
    start();
    snprintf(b, sizeof b, "%s\\", at("from\\Explorer"));
    env("GDL_USER_DIR", b);
    CHECK(says(picked(), at("from/Explorer")));
#endif
}

/* The folder is found once in a run. A game that starts itself again after an
 * online session sets GDL_USER_DIR for the next run first (net_title.c), and a
 * crash until then still belongs with this run's files. */
static void test_stays(void)
{
    start();
    env("GDL_USER_DIR", at("settings"));
    CHECK(says(picked(), at("settings")));
    env("GDL_USER_DIR", at("next-run"));
    CHECK(says(gdl_run_dir(), at("settings")));
    CHECK(says(gdl_run_path("fatal.txt"), at("settings/fatal.txt")));
    CHECK(!there(at("next-run")));
}

/* A call can use several paths at once (gdl_run.h). */
static void test_paths(void)
{
    const char *p[4];

    start();
    env("GDL_USER_DIR", at("u"));
    picked();
    p[0] = gdl_run_path("a.txt");
    p[1] = gdl_run_path("b.txt");
    p[2] = gdl_run_path("c.txt");
    p[3] = gdl_run_path("d.txt");
    CHECK(says(p[0], at("u/a.txt")));
    CHECK(says(p[1], at("u/b.txt")));
    CHECK(says(p[2], at("u/c.txt")));
    CHECK(says(p[3], at("u/d.txt")));
}

/* The clean-up at each start: the five newest of each kind stay, by when they
 * were written, and everything else in the player's folder does. */
static void test_prune(void)
{
    static const char *const others[] = {
        "gdl.ini", "last-run.log", "previous-run.log", "exit-state.txt", "missing.txt", "fatal.txt", "crash.txt",
        "crash-seen", "crash-20230101-000000.log", "old-crash-20230101-000000.txt", "my notes.txt",
        "problem-report.lur", "saves/crash-20230101-000000.txt", "saves/profile.bin",
    };
    Names left;
    char name[80];

    start();
    env("GDL_USER_DIR", at("u"));
    picked();
    make_dirs((char *)at("u/saves"));
    for (size_t i = 0; i < sizeof others / sizeof others[0]; i++) {
        snprintf(name, sizeof name, "u/%s", others[i]);
        put_at(at(name), -100000); /* older than every report */
    }
    /* Nine crashes, the newest with the lowest name (a clock put right in
     * between), and six desyncs. */
    for (int i = 0; i < 9; i++) {
        snprintf(name, sizeof name, "u/crash-2023010%d-120000.txt", 9 - i);
        put_at(at(name), 100 * i);
    }
    for (int i = 0; i < 6; i++) {
        snprintf(name, sizeof name, "u/desync-%d-host.txt", 1000 + i);
        put_at(at(name), 100 * i);
    }
    gdl_run_prune();
    for (int i = 0; i < 9; i++) {
        snprintf(name, sizeof name, "u/crash-2023010%d-120000.txt", 9 - i);
        CHECK(there(at(name)) == (i >= 4));
    }
    for (int i = 0; i < 6; i++) {
        snprintf(name, sizeof name, "u/desync-%d-host.txt", 1000 + i);
        CHECK(there(at(name)) == (i >= 1));
    }
    for (size_t i = 0; i < sizeof others / sizeof others[0]; i++) {
        snprintf(name, sizeof name, "u/%s", others[i]);
        if (!there(at(name)))
            printf("  gone: %s\n", others[i]);
        CHECK(there(at(name)));
    }
    look(at("u"), &left);
    CHECK(left.n == 5 + 5 + 12 + 1); /* the reports, the other files, saves */
    /* Again, with five of each: nothing more goes. */
    gdl_run_prune();
    look(at("u"), &left);
    CHECK(left.n == 5 + 5 + 12 + 1);
}

/* A folder copied from another PC can have one time on every file: the dates
 * in the names say which are the newest then. */
static void test_prune_same_time(void)
{
    char name[80];

    start();
    env("GDL_USER_DIR", at("u"));
    picked();
    for (int i = 0; i < 8; i++) {
        snprintf(name, sizeof name, "u/crash-2023010%d-120000.txt", 1 + (i * 3) % 8);
        put_at(at(name), 0);
    }
    gdl_run_prune();
    for (int d = 1; d <= 8; d++) {
        snprintf(name, sizeof name, "u/crash-2023010%d-120000.txt", d);
        CHECK(there(at(name)) == (d >= 4));
    }
}

/* After a crash the next start opens its own log, so the crashed run's is put
 * aside first: that is the one a report needs. */
static void test_keep_log(void)
{
    static const char *const as_is[] = {"GDL_RESTARTED", "GDL_HEADLESS"};

    start();
    env("GDL_USER_DIR", at("u"));
    picked();
    put(at("u/last-run.log"), "the run that crashed");
    put(at("u/previous-run.log"), "one before it");
    gdl_run_keep_log(at("u/last-run.log"));
    CHECK(says(text_of(at("u/previous-run.log")), "the run that crashed"));
    CHECK(!there(at("u/last-run.log")));

    /* A game started again after an online session goes on in the same log, and
     * a headless run's log stays where it was asked for. */
    for (int i = 0; i < 2; i++) {
        put(at("u/last-run.log"), "still being written");
        env(as_is[i], "1");
        gdl_run_keep_log(at("u/last-run.log"));
        CHECK(says(text_of(at("u/last-run.log")), "still being written"));
        CHECK(says(text_of(at("u/previous-run.log")), "the run that crashed"));
        env(as_is[i], "");
    }
    gdl_run_keep_log(NULL); /* no log: the older one stays */
    gdl_run_keep_log("");
    CHECK(says(text_of(at("u/previous-run.log")), "the run that crashed"));
}

int main(int argc, char **argv)
{
    if (argc < 2) {
        fprintf(stderr, "usage: test_run_dir <folder>\n");
        return 2;
    }
    snprintf(base, sizeof base, "%s", argv[1]);
    wipe(base); /* a run cut short leaves its files */
    test_folder();
    test_no_home();
    test_odd_names();
    test_stays();
    test_paths();
    test_prune();
    test_prune_same_time();
    test_keep_log();
    CHECK(chdir(base) == 0 && chdir("..") == 0);
    wipe(base);
    if (failures) {
        printf("run_dir: %d check(s) failed\n", failures);
        return 1;
    }
    printf("run_dir: ok\n");
    return 0;
}
