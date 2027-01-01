/* A user folder's files copied whole or not at all (portable mode,
 * lc_portable_set; docs/saves.md): everything goes into <to>/.copying
 * first, each file read, written, flushed to the disk and measured, and
 * only when all of it is there do the entries move into place, the saves
 * last. A copy that fails, or is closed half way, leaves <to> as it was
 * but for .copying, which the next one clears.
 *
 * What is in the way in <to> is never deleted: it stays as
 * <name>.before. */
#ifndef LC_COPY_H
#define LC_COPY_H

#include <stddef.h>

enum {
    LC_COPY_OK,
    LC_COPY_READ,  /* bad couldn't be read */
    LC_COPY_WRITE, /* bad couldn't be written */
    LC_COPY_FULL,  /* no space left for bad */
    LC_COPY_BIG,   /* bad is too big for that drive */
    LC_COPY_PATH   /* bad's path is too long, or its folders too deep */
};

typedef struct LcCopyPut {
    char name[256];
    char before[272]; /* what was there is this now; "" for nothing */
    int placed;       /* 0: only moved aside */
} LcCopyPut;

typedef struct LcCopy {
    int why;         /* LC_COPY_* */
    char bad[1100];  /* the file or folder it stopped at */
    int files;       /* files copied */
    char to[1024];
    LcCopyPut *put;  /* what moved into place, for lc_copy_undo */
    int nput, cap;
} LcCopy;

/* Copies from's entries into to, which is there. only: a NULL-ended list of
 * the top names to copy, or NULL for all. aside: names to move out of the
 * way in to first (may be NULL). avoid: a folder never copied (the game's
 * own; may be NULL), as to itself never is. 0, or -1 with why and bad. */
int lc_copy(const char *from, const char *to, const char *const *only, const char *const *aside, const char *avoid,
            LcCopy *c);
/* Takes what lc_copy put in place out again, and what was there before
 * back. 0 on success. */
int lc_copy_undo(LcCopy *c);
/* Frees what c holds. */
void lc_copy_free(LcCopy *c);

/* Tests: called before each step ("read", "write", "close", "place") with
 * its path; an errno makes that step fail with it. */
extern int (*lc_copy_hook)(const char *step, const char *path);

#endif
