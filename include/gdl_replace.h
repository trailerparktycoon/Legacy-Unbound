/* Putting a finished temporary file in place of another (docs/cross-save.md,
 * "Which way"). POSIX rename() replaces the old file and Windows'
 * MoveFileEx does with MOVEFILE_REPLACE_EXISTING, but the Switch's SD card
 * (newlib over FAT) refuses a rename onto a file that exists (EEXIST): there
 * the old file goes first. Between the two steps the path is missing, so a
 * reader must take a missing file as "none yet".
 *
 * Header-only so the platform layer (gdl.ini) and the report library
 * (sync-state.txt) share it without a link between them. Writers that must
 * never leave the path missing keep the old copy aside instead
 * (gdl_host_commit, savebundle.c's write_file, gdl_update_replace). */
#ifndef GDL_REPLACE_H
#define GDL_REPLACE_H

#include <stdio.h>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

typedef int (*GdlRenameFn)(const char *from, const char *to);

/* tmp in place of path with ren: 0, or -1 with tmp left as it was. ren is
 * rename() for every caller but the tests, which hand one that refuses to
 * replace, as the Switch's does. */
static inline int gdl_replace_with(const char *tmp, const char *path, GdlRenameFn ren)
{
    FILE *f;

    if (ren(tmp, path) == 0)
        return 0;
    if (!(f = fopen(tmp, "rb")))
        return -1; /* no tmp: never remove path for nothing */
    fclose(f);
    if (!(f = fopen(path, "rb")))
        return -1; /* nothing in the way: the rename failed for another reason */
    fclose(f);
    if (remove(path) != 0)
        return -1;
    return ren(tmp, path) == 0 ? 0 : -1;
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

#endif
