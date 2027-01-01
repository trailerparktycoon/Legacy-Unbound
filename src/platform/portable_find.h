/* Portable mode (gdl_portable.h), as static functions: run_dir.c finds
 * the run files' folder before main and links no platform layer, so it
 * includes this as portable.c does. Plain C and the system's own calls;
 * no SDL. On a Windows build include <windows.h> first. */
#ifndef GDL_PORTABLE_FIND_H
#define GDL_PORTABLE_FIND_H

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#if defined(__APPLE__)
#include <limits.h>
#include <mach-o/dyld.h>
#elif defined(__linux__) && !defined(__ANDROID__)
#include <unistd.h>
#endif
#ifdef _WIN32
#include <direct.h>
#endif

#define GDL_PORTABLE_MARKER "portable.txt"
#define GDL_PORTABLE_FOLDER "user-data"

#if defined(__SWITCH__) || defined(__ANDROID__) || !(defined(_WIN32) || defined(__APPLE__) || defined(__linux__))
#define GDL_PORTABLE_NONE 1
#endif

static void portable_trim(char *s)
{
    size_t n;

    for (char *p = s; *p; p++)
        if (*p == '\\')
            *p = '/';
    n = strlen(s);
    while (n > 1 && s[n - 1] == '/')
        s[--n] = 0;
}

#ifdef _WIN32
/* The running program's path as fopen takes it: in the code page's letters,
 * or by its short name where that lacks one, as gdl_own_path.h has it, which
 * run_dir.c can't link. 0 when there is no such name. */
static int portable_exe(char *out, int n)
{
    wchar_t path[1024], other[1024];
    DWORD got = GetModuleFileNameW(NULL, path, 1024);
    int utf8 = GetACP() == CP_UTF8, tries;

    if (got == 0 || got >= 1024)
        return 0;
    got = GetShortPathNameW(path, other, 1024);
    tries = got > 0 && got < 1024 ? 2 : 1;
    for (int i = 0; i < tries; i++) {
        const wchar_t *w = i ? other : path;
        BOOL lost = FALSE;
        int ends = 0;
        if (WideCharToMultiByte(CP_ACP, utf8 ? 0 : WC_NO_BEST_FIT_CHARS, w, -1, out, n, NULL,
                                utf8 ? NULL : &lost) <= 0 || lost)
            continue;
        /* A '\\' that is a letter's second byte (Japanese) would end a folder. */
        while (*w)
            ends += *w++ == L'\\';
        for (const char *p = out; *p; p++)
            ends -= *p == '\\';
        if (ends == 0)
            return 1;
    }
    return 0;
}
#endif

/* The game's own folder: GDL_GAME_DIR, else the running program's folder,
 * or on a Mac the folder the app is in when the program is inside
 * <name>.app/Contents/MacOS (nothing is written inside a signed bundle).
 * Forward slashes, no trailing one. 0 when it can't be told. */
static int portable_game_dir(char *out, size_t n)
{
    const char *env = getenv("GDL_GAME_DIR");
    char path[1024];
    size_t len;

    if (env && *env) {
        snprintf(out, n, "%s", env);
        portable_trim(out);
        return 1;
    }
    path[0] = 0;
#if defined(GDL_PORTABLE_NONE)
    (void)len;
    return 0;
#else
#if defined(_WIN32)
    if (!portable_exe(path, (int)sizeof path))
        return 0;
#elif defined(__APPLE__)
    {
        char raw[PATH_MAX];
        uint32_t sz = sizeof raw;
        if (_NSGetExecutablePath(raw, &sz) != 0 || !realpath(raw, path))
            return 0;
    }
#else
    {
        ssize_t got = readlink("/proc/self/exe", path, sizeof path - 1);
        if (got <= 0)
            return 0;
        path[got] = 0;
    }
#endif
    portable_trim(path);
    len = strlen(path);
    while (len > 0 && path[len - 1] != '/')
        len--;
    if (len <= 1)
        return 0;
    path[len - 1] = 0; /* the program's folder */
    len = strlen(path);
    if (len > 19 && strcmp(path + len - 15, "/Contents/MacOS") == 0 &&
        strncmp(path + len - 19, ".app", 4) == 0) {
        len -= 15; /* <name>.app */
        while (len > 0 && path[len - 1] != '/')
            len--;
        if (len <= 1)
            return 0;
        path[len - 1] = 0;
    }
    snprintf(out, n, "%s", path);
    return 1;
#endif
}

static int portable_is_dir(const char *p)
{
    struct stat s;
    return stat(p, &s) == 0 && (s.st_mode & S_IFMT) == S_IFDIR;
}

/* 1 with <game folder>/user-data in out when portable.txt is in the game's
 * folder and that folder is there or could be made; 0 otherwise (the
 * per-user folder then, with a line on stderr when the marker is there and
 * the folder couldn't be made). */
static int portable_find(char *out, size_t n)
{
    char dir[1024], probe[1100];
    FILE *f;
    static int warned;

    if (!portable_game_dir(dir, sizeof dir))
        return 0;
    snprintf(probe, sizeof probe, "%s/" GDL_PORTABLE_MARKER, dir);
    f = fopen(probe, "rb");
    if (!f)
        return 0;
    fclose(f);
    snprintf(probe, sizeof probe, "%s/" GDL_PORTABLE_FOLDER, dir);
    if (!portable_is_dir(probe)) {
#ifdef _WIN32
        _mkdir(probe);
#else
        mkdir(probe, 0777);
#endif
    }
    if (!portable_is_dir(probe)) {
        if (!warned++)
            fprintf(stderr, "gdl: portable mode: can't make %s; using the per-user folder\n", probe);
        return 0;
    }
    snprintf(out, n, "%s", probe);
    return 1;
}

#endif
