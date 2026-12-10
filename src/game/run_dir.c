/* Where a game build's run files go (gdl_run.h): gdl.log's neighbours
 * exit-state.txt, missing.txt, fatal.txt and crash-*.txt, and the log of
 * the run before (previous-run.log).
 *
 * - The Switch: sdmc:/switch/gdl/, next to gdl.log (nx_init.c).
 * - The PC, Linux and the Mac: the settings folder, where gdl.ini,
 *   last-run.log and the desync reports are (GDL_USER_DIR, else user-data
 *   next to the game in portable mode (gdl_portable.h), else SDL's pref path, found here as SDL finds it; gdl-user in the working folder for headless runs, as
 *   src/platform/xdk/xapi/file.c picks it for the saves), so a player and
 *   the problem report (src/report) find them in one place.
 *
 * It is known before main (win_crash.c and linux_crash.c start there),
 * before the settings are read, so it reads the same environment the
 * settings would. At start the folder keeps only the newest GDL_RUN_KEEP
 * crash and desync reports. */
#include "gdl_run.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <direct.h>
#include <windows.h>
#else
#include <dirent.h>
#include <unistd.h>
#endif
#ifndef __SWITCH__
/* Portable mode, found here as gdl_portable.h finds it (no platform layer). */
#include "../platform/portable_find.h"
#endif

#ifdef __SWITCH__
extern const char gdl_nx_dir[]; /* src/platform/switch/nx_init.c */
#endif

static char dir[1024];

static void make_dirs(char *p)
{
    for (char *s = p + 1; *s; s++) {
        if (*s != '/')
            continue;
        *s = 0;
#ifdef _WIN32
        _mkdir(p);
#else
        mkdir(p, 0777);
#endif
        *s = '/';
    }
#ifdef _WIN32
    _mkdir(p);
#else
    mkdir(p, 0777);
#endif
}

#ifndef __SWITCH__
/* SDL_GetPrefPath("gdl-port", "gdl")'s folder, found the way SDL 2 finds
 * it, without SDL: the link check (gdl_game_link) has no platform layer. */
static int pref_path(char *out, size_t n)
{
#ifdef _WIN32
    const char *base = getenv("APPDATA");
    if (!base || !*base)
        return -1;
    snprintf(out, n, "%s/gdl-port/gdl", base);
#elif defined(__ANDROID__)
    /* The app's internal files folder, SDL's pref path there: main.c makes
     * it the working folder before anything here runs. */
    snprintf(out, n, ".");
#elif defined(__APPLE__)
    const char *home = getenv("HOME");
    if (!home || !*home)
        return -1;
    snprintf(out, n, "%s/Library/Application Support/gdl-port/gdl", home);
#else
    const char *xdg = getenv("XDG_DATA_HOME"), *home = getenv("HOME");
    if (xdg && *xdg)
        snprintf(out, n, "%s/gdl-port/gdl", xdg);
    else if (home && *home)
        snprintf(out, n, "%s/.local/share/gdl-port/gdl", home);
    else
        return -1;
#endif
    return 0;
}
#endif

const char *gdl_run_exit_state = "clean";

const char *gdl_run_dir(void)
{
    if (!dir[0]) {
#ifdef __SWITCH__
        snprintf(dir, sizeof dir, "%s", gdl_nx_dir);
#else
        const char *env = getenv("GDL_USER_DIR"), *headless = getenv("GDL_HEADLESS");
        size_t n;

        if (env && *env)
            snprintf(dir, sizeof dir, "%s", env);
        else if (headless && *headless && atoi(headless) != 0)
            snprintf(dir, sizeof dir, "gdl-user");
        else if (portable_find(dir, sizeof dir))
            ; /* portable.txt next to the game: user-data there */
        else if (pref_path(dir, sizeof dir) != 0)
            snprintf(dir, sizeof dir, "gdl-user");
        for (char *s = dir; *s; s++)
            if (*s == '\\')
                *s = '/';
        n = strlen(dir);
        while (n > 1 && dir[n - 1] == '/')
            dir[--n] = 0;
        make_dirs(dir);
#endif
    }
    return dir;
}

const char *gdl_run_path(const char *leaf)
{
    static char buf[4][1100];
    static int k;
    char *b = buf[k++ & 3];

    snprintf(b, sizeof buf[0], "%s/%s", gdl_run_dir(), leaf);
    return b;
}

typedef struct Old {
    char name[64];
    time_t t;
} Old;

static int newer_first(const void *a, const void *b)
{
    const Old *x = (const Old *)a, *y = (const Old *)b;
    return x->t < y->t ? 1 : x->t > y->t ? -1 : strcmp(y->name, x->name);
}

/* dir's files named prefix*.txt past the newest keep, removed. */
static void prune(const char *in, const char *prefix, int keep)
{
    Old found[256];
    int n = 0;
    char path[1200];
    struct stat st;
#ifdef _WIN32
    WIN32_FIND_DATAA fd;
    HANDLE h;

    snprintf(path, sizeof path, "%s/%s*.txt", in, prefix);
    if ((h = FindFirstFileA(path, &fd)) == INVALID_HANDLE_VALUE)
        return;
    do {
        snprintf(path, sizeof path, "%s/%s", in, fd.cFileName);
        if (n < 256 && strlen(fd.cFileName) < sizeof found[0].name && stat(path, &st) == 0) {
            snprintf(found[n].name, sizeof found[n].name, "%s", fd.cFileName);
            found[n++].t = st.st_mtime;
        }
    } while (FindNextFileA(h, &fd));
    FindClose(h);
#else
    DIR *d = opendir(in);
    struct dirent *e;
    size_t pl = strlen(prefix);

    if (!d)
        return;
    while ((e = readdir(d)) != NULL) {
        size_t l = strlen(e->d_name);
        if (strncmp(e->d_name, prefix, pl) != 0 || l < pl + 4 || strcmp(e->d_name + l - 4, ".txt") != 0)
            continue;
        snprintf(path, sizeof path, "%s/%s", in, e->d_name);
        if (n < 256 && l < sizeof found[0].name && stat(path, &st) == 0) {
            snprintf(found[n].name, sizeof found[n].name, "%s", e->d_name);
            found[n++].t = st.st_mtime;
        }
    }
    closedir(d);
#endif
    qsort(found, (size_t)n, sizeof found[0], newer_first);
    for (int i = keep; i < n; i++) {
        snprintf(path, sizeof path, "%s/%s", in, found[i].name);
        remove(path);
    }
}

void gdl_run_prune(void)
{
    prune(gdl_run_dir(), "crash-", GDL_RUN_KEEP);
    prune(gdl_run_dir(), "desync-", GDL_RUN_KEEP);
#ifdef __SWITCH__
    /* The Switch's desync reports are in user/, with gdl.ini. */
    {
        char user[1100];
        snprintf(user, sizeof user, "%s/user", gdl_run_dir());
        prune(user, "desync-", GDL_RUN_KEEP);
    }
#endif
}

void gdl_run_keep_log(const char *log)
{
    const char *again = getenv("GDL_RESTARTED"), *headless = getenv("GDL_HEADLESS");
    const char *prev;

    /* A run started again after a netplay session goes on in the same log;
     * tests and reference runs keep their logs where they put them. */
    if (!log || !*log || (again && *again) || (headless && *headless && atoi(headless) != 0))
        return;
    prev = gdl_run_path("previous-run.log");
    remove(prev);
    rename(log, prev);
}
