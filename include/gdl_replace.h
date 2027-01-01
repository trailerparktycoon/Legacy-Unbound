/* A small file written whole or not at all: finished beside its path, then
 * put in its place (gdl.ini, cross-save's sync-state.txt, portable.txt;
 * docs/pc-settings.md, docs/cross-save.md).
 *
 * POSIX rename() replaces the old file and Windows' MoveFileEx does with
 * MOVEFILE_REPLACE_EXISTING, but the Switch's SD card (newlib over FAT)
 * refuses a rename onto a file that exists (EEXIST): there the old file
 * waits as <path>.old while the new one goes in. The game closed between
 * those two steps leaves only <path>.old, so whoever reads the file calls
 * gdl_replace_recover first.
 *
 * Header-only so the platform layer (gdl.ini) and the report library
 * (sync-state.txt) share it without a link between them. Saves have their
 * own (gdl_save_commit, savebundle.c) and so has the updater
 * (gdl_update_replace). */
#ifndef GDL_REPLACE_H
#define GDL_REPLACE_H

#include <stdio.h>
#include <string.h>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <io.h>
#else
#include <unistd.h>
#endif

#define GDL_REPLACE_PATH 1200 /* the longest path these take */

typedef int (*GdlRenameFn)(const char *from, const char *to);

static inline int gdl_replace_there(const char *path)
{
    FILE *f = fopen(path, "rb");

    if (f)
        fclose(f);
    return f != NULL;
}

/* tmp in place of path with ren: 0, or -1 with path as it was and tmp left.
 * ren is rename() for every caller but the tests, which hand one that
 * refuses to replace, as the Switch's does. */
static inline int gdl_replace_with(const char *tmp, const char *path, GdlRenameFn ren)
{
    char old[GDL_REPLACE_PATH + 8];

    if (ren(tmp, path) == 0)
        return 0;
    /* No tmp, or nothing in the way: the rename failed for another reason. */
    if (!gdl_replace_there(tmp) || !gdl_replace_there(path) || strlen(path) >= GDL_REPLACE_PATH)
        return -1;
    snprintf(old, sizeof old, "%s.old", path);
    remove(old); /* path is there, so an .old left behind is older */
    if (ren(path, old) != 0)
        return -1;
    if (ren(tmp, path) != 0) {
        ren(old, path);
        return -1;
    }
    remove(old);
    return 0;
}

/* tmp in place of path, on every platform. */
static inline int gdl_replace_file(const char *tmp, const char *path)
{
#ifdef _WIN32
    return MoveFileExA(tmp, path, MOVEFILE_REPLACE_EXISTING) ? 0 : -1;
#else
    return gdl_replace_with(tmp, path, rename);
#endif
}

/* The file a replace was closed in the middle of, back at path. Call it
 * before reading path. */
static inline void gdl_replace_recover(const char *path)
{
    char old[GDL_REPLACE_PATH + 8];

    if (strlen(path) >= GDL_REPLACE_PATH || gdl_replace_there(path))
        return;
    snprintf(old, sizeof old, "%s.old", path);
    if (gdl_replace_there(old))
        rename(old, path);
}

/* f's bytes on the disk itself, then closed: 0, or -1 when any of it
 * failed (a full disk may only say so here). */
static inline int gdl_replace_close(FILE *f)
{
    int ok = !ferror(f) && fflush(f) == 0;

#ifdef _WIN32
    ok = _commit(_fileno(f)) == 0 && ok;
#else
    ok = fsync(fileno(f)) == 0 && ok;
#endif
    return fclose(f) == 0 && ok ? 0 : -1;
}

/* n bytes as path: 0, or -1 with the file there before as it was. ren may
 * be NULL (the platform's own). */
static inline int gdl_replace_write(const char *path, const void *data, size_t n, GdlRenameFn ren)
{
    char tmp[GDL_REPLACE_PATH + 8];
    FILE *f;
    int ok;

    if (strlen(path) >= GDL_REPLACE_PATH)
        return -1;
    snprintf(tmp, sizeof tmp, "%s.tmp", path);
    if (!(f = fopen(tmp, "wb")))
        return -1;
    ok = !n || fwrite(data, 1, n, f) == n;
    ok = gdl_replace_close(f) == 0 && ok;
    if (ok && (ren ? gdl_replace_with(tmp, path, ren) : gdl_replace_file(tmp, path)) == 0)
        return 0;
    remove(tmp);
    return -1;
}

#endif
