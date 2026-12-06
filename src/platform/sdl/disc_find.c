/* The player's game files next to the game or the launcher
 * (gdl_disc_find.h). On Windows the paths and the check are those the game
 * and the launcher always made; elsewhere a name not found as written is
 * looked for in any case among the folder's entries. */
#include "gdl_disc_find.h"

#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

#ifndef _WIN32
#include <dirent.h>
#include <strings.h>
#endif

#ifdef _WIN32
#define SEP "\\"
#else
#define SEP "/"
#endif

static int opens(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (f)
        fclose(f);
    return f != NULL;
}

static void join(char *out, size_t n, const char *dir, const char *name)
{
    size_t len = strlen(dir);
    int sep = len && (dir[len - 1] == '/' || dir[len - 1] == '\\');
    snprintf(out, n, "%s%s%s", dir, sep ? "" : SEP, name);
}

int gdl_find_ci(char *out, size_t n, const char *dir, const char *name)
{
    join(out, n, dir, name);
    if (opens(out))
        return 1;
#ifndef _WIN32
    {
        DIR *d = opendir(dir);
        struct dirent *e;
        int found = 0;

        if (!d)
            return 0;
        while (!found && (e = readdir(d)) != NULL) {
            if (strcasecmp(e->d_name, name) == 0) {
                join(out, n, dir, e->d_name);
                found = opens(out);
            }
        }
        closedir(d);
        if (found)
            return 1;
        join(out, n, dir, name);
    }
#endif
    return 0;
}

int gdl_disc_probe(const char *base, char *dir, size_t dir_n, char *image, size_t image_n)
{
    char probe[1200];

    snprintf(dir, dir_n, "%sdisc", base);
    if (gdl_find_ci(probe, sizeof probe, dir, "default.xbe"))
        return 1;
    if (gdl_find_ci(image, image_n, base, "gdl.iso"))
        return 2;
    return 0;
}

static int is_dir(const char *path)
{
#ifdef _WIN32
    struct _stat s;
    return _stat(path, &s) == 0 && (s.st_mode & _S_IFDIR);
#else
    struct stat s;
    return stat(path, &s) == 0 && S_ISDIR(s.st_mode);
#endif
}

int gdl_disc_video_only(const char *dir)
{
    char path[1200];

    if (gdl_find_ci(path, sizeof path, dir, "default.xbe"))
        return 0;
    join(path, sizeof path, dir, "VIDEO_TS");
    if (is_dir(path))
        return 1;
#ifndef _WIN32
    {
        DIR *d = opendir(dir);
        struct dirent *e;
        int found = 0;

        if (!d)
            return 0;
        while (!found && (e = readdir(d)) != NULL)
            if (strcasecmp(e->d_name, "video_ts") == 0) {
                join(path, sizeof path, dir, e->d_name);
                found = is_dir(path);
            }
        closedir(d);
        return found;
    }
#else
    return 0;
#endif
}

int gdl_app_folder(char *out, size_t n, const char *dir)
{
    const char *tail = "/Contents/MacOS";
    size_t len = strlen(dir), t;

    while (len > 0 && (dir[len - 1] == '/' || dir[len - 1] == '\\'))
        len--;
#ifdef __APPLE__
    /* SDL's base path in an app bundle is Contents/Resources. */
    if (len >= 19 && strncmp(dir + len - 19, "/Contents/Resources", 19) == 0)
        tail = "/Contents/Resources";
#endif
    t = strlen(tail);
    if (len < t + 4 || strncmp(dir + len - t, tail, t) != 0)
        return 0;
    len -= t; /* <name>.app */
    if (strncmp(dir + len - 4, ".app", 4) != 0)
        return 0;
    while (len > 0 && dir[len - 1] != '/')
        len--;
    if (len == 0 || len >= n)
        return 0;
    memcpy(out, dir, len);
    out[len] = 0;
    return 1;
}
