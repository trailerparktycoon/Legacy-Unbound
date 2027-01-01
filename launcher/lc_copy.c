/* The user folder's copy for portable mode (lc_copy.h). */
#include "lc_copy.h"

#include "gdl_replace.h"

#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#ifdef _WIN32
#include <sys/utime.h>
#define SEP "\\"
#define RENAME(a, b) (MoveFileExA(a, b, 0) ? 0 : -1)
typedef struct _stat64 file_stat;
#define STAT _stat64
#define UTIME _utime
#define UTIMBUF struct _utimbuf
#else
#include <dirent.h>
#include <unistd.h>
#include <utime.h>
#define SEP "/"
#define RENAME(a, b) rename(a, b)
typedef struct stat file_stat;
#define STAT stat
#define UTIME utime
#define UTIMBUF struct utimbuf
#endif

#define STAGE ".copying"
#define PATH_MAX_HERE 1100
#define DEPTH_MAX 32

int (*lc_copy_hook)(const char *step, const char *path);

static int step(const char *name, const char *path)
{
    int e = lc_copy_hook ? lc_copy_hook(name, path) : 0;

    if (e)
        errno = e;
    return e != 0;
}

/* Stops at path: why from errno where the disk said it. */
static int stop(LcCopy *c, int why, const char *path)
{
    if (c->why)
        return -1;
    if (why == LC_COPY_WRITE && errno == ENOSPC)
        why = LC_COPY_FULL;
#ifdef EDQUOT
    if (why == LC_COPY_WRITE && errno == EDQUOT)
        why = LC_COPY_FULL;
#endif
    if (why == LC_COPY_WRITE && errno == EFBIG)
        why = LC_COPY_BIG;
    c->why = why;
    snprintf(c->bad, sizeof c->bad, "%s", path);
    return -1;
}

static int join(char out[PATH_MAX_HERE], const char *dir, const char *name)
{
    int n = snprintf(out, PATH_MAX_HERE, "%s" SEP "%s", dir, name);
    return n > 0 && n < PATH_MAX_HERE ? 0 : -1;
}

/* ---- folders ---- */

static int is_dir(const char *p)
{
    file_stat s;
    return STAT(p, &s) == 0 && (s.st_mode & S_IFMT) == S_IFDIR;
}

/* There at all, a dangling link too. */
static int is_there(const char *p)
{
#ifdef _WIN32
    return GetFileAttributesA(p) != INVALID_FILE_ATTRIBUTES;
#else
    struct stat s;
    return lstat(p, &s) == 0;
#endif
}

static int make_dir(const char *p)
{
#ifdef _WIN32
    return CreateDirectoryA(p, NULL) || is_dir(p) ? 0 : -1;
#else
    return mkdir(p, 0755) == 0 || is_dir(p) ? 0 : -1;
#endif
}

/* The same folder, by whatever path. */
static int same_folder(const char *a, const char *b)
{
#ifdef _WIN32
    char x[MAX_PATH * 4], y[MAX_PATH * 4];
    DWORD n = GetFullPathNameA(a, sizeof x, x, NULL), m = GetFullPathNameA(b, sizeof y, y, NULL);
    while (n > 0 && n < sizeof x && (x[n - 1] == '\\' || x[n - 1] == '/'))
        x[--n] = 0;
    while (m > 0 && m < sizeof y && (y[m - 1] == '\\' || y[m - 1] == '/'))
        y[--m] = 0;
    return n > 0 && n < sizeof x && n == m && _stricmp(x, y) == 0;
#else
    struct stat x, y;
    return stat(a, &x) == 0 && stat(b, &y) == 0 && x.st_dev == y.st_dev && x.st_ino == y.st_ino;
#endif
}

/* Calls fn for each entry; -1 when the folder can't be read to its end, or
 * fn's first nonzero. */
static int each(const char *dir, int (*fn)(const char *name, void *ctx), void *ctx)
{
    int rc = 0;
#ifdef _WIN32
    char pat[PATH_MAX_HERE];
    WIN32_FIND_DATAA fd;
    HANDLE h;

    if (join(pat, dir, "*") != 0 || (h = FindFirstFileA(pat, &fd)) == INVALID_HANDLE_VALUE)
        return -1;
    do {
        if (strcmp(fd.cFileName, ".") && strcmp(fd.cFileName, ".."))
            rc = fn(fd.cFileName, ctx);
    } while (rc == 0 && FindNextFileA(h, &fd));
    if (rc == 0 && GetLastError() != ERROR_NO_MORE_FILES)
        rc = -1;
    FindClose(h);
#else
    DIR *d = opendir(dir);
    struct dirent *e;

    if (!d)
        return -1;
    while (rc == 0) {
        errno = 0;
        if (!(e = readdir(d))) {
            rc = errno ? -1 : 0;
            break;
        }
        if (strcmp(e->d_name, ".") && strcmp(e->d_name, ".."))
            rc = fn(e->d_name, ctx);
    }
    closedir(d);
#endif
    return rc;
}

typedef struct Rm {
    const char *dir;
    int depth;
} Rm;

static int remove_tree(const char *path, int depth);

static int rm_visit(const char *name, void *ctx)
{
    const Rm *r = (const Rm *)ctx;
    char p[PATH_MAX_HERE];

    if (join(p, r->dir, name) == 0)
        remove_tree(p, r->depth + 1);
    return 0;
}

/* Only ever the staging folder. Links are removed, never followed. */
static int remove_tree(const char *path, int depth)
{
    Rm r;
    int dir;

#ifdef _WIN32
    DWORD a = GetFileAttributesA(path);
    if (a == INVALID_FILE_ATTRIBUTES)
        return 0;
    dir = (a & FILE_ATTRIBUTE_DIRECTORY) != 0;
#else
    struct stat s;
    if (lstat(path, &s) != 0)
        return 0;
    dir = S_ISDIR(s.st_mode);
#endif
    if (!dir)
        return remove(path);
    r.dir = path;
    r.depth = depth;
    /* Again when some are left: a folder that changes while it is read may
     * not name them all. */
    for (int i = 0; i < 3; i++) {
        if (depth < DEPTH_MAX + 2)
            each(path, rm_visit, &r);
#ifdef _WIN32
        if (RemoveDirectoryA(path))
#else
        if (rmdir(path) == 0)
#endif
            return 0;
    }
    return -1;
}

/* ---- the copy ---- */

typedef struct Ctx {
    LcCopy *c;
    const char *from, *to; /* folders */
    const char *stop_at[2]; /* never copied: to, and the game's own */
    const char *const *only;
    int depth;
} Ctx;

static int has_name(const char *const *list, const char *name)
{
    for (; list && *list; list++)
        if (!strcmp(*list, name))
            return 1;
    return 0;
}

static int ends(const char *s, const char *end)
{
    size_t a = strlen(s), b = strlen(end);

    if (a < b)
        return 0;
    for (size_t i = 0; i < b; i++)
        if (tolower((unsigned char)s[a - b + i]) != end[i])
            return 0;
    return 1;
}

/* Left out: big and made again when needed (docs/hd-textures.md), or this
 * copy's own. */
static int skipped(const char *name)
{
    return !strcmp(name, "hd-textures-work") || !strcmp(name, "upscaler") || !strcmp(name, STAGE);
}

/* A log another program has open isn't worth stopping for. */
static int may_miss(const char *name)
{
    return ends(name, ".log") || ends(name, ".tmp");
}

/* from as to, whole and on the disk. 0, -1, or 1 when it may be missed. */
static int copy_file(LcCopy *c, const char *from, const char *to)
{
    static char buf[65536];
    unsigned long long total = 0;
    FILE *in, *out;
    UTIMBUF times;
    file_stat s;
    size_t n;
    int bad = 0;

    errno = 0;
    if (step("read", from) || STAT(from, &s) != 0 || !(in = fopen(from, "rb")))
        return may_miss(from) ? 1 : stop(c, LC_COPY_READ, from);
    errno = 0;
    if (!(out = fopen(to, "wb"))) {
        fclose(in);
        return stop(c, LC_COPY_WRITE, to);
    }
    while (!bad && (n = fread(buf, 1, sizeof buf, in)) > 0) {
        errno = 0;
        if (step("write", to) || fwrite(buf, 1, n, out) != n)
            bad = LC_COPY_WRITE;
        total += n;
    }
    if (!bad && ferror(in))
        bad = LC_COPY_READ;
    fclose(in);
    if (bad == LC_COPY_WRITE)
        stop(c, bad, to); /* while errno is the write's */
    if (!bad)
        errno = 0;
    /* The test copies some 20000 files: not each waits for the disk. */
    if ((lc_copy_hook ? fclose(out) : gdl_replace_close(out)) != 0 && !bad)
        bad = LC_COPY_WRITE;
    if (!bad && step("close", to))
        bad = LC_COPY_WRITE;
    if (bad) {
        if (bad == LC_COPY_READ && may_miss(from)) {
            remove(to);
            return 1;
        }
        return stop(c, bad, bad == LC_COPY_READ ? from : to);
    }
    if (STAT(to, &s) != 0 || (unsigned long long)s.st_size != total)
        return stop(c, LC_COPY_WRITE, to);
    /* The time a save was made is shown to the player: keep it. */
    if (STAT(from, &s) == 0) {
        times.actime = s.st_mtime;
        times.modtime = s.st_mtime;
        UTIME(to, &times);
    }
    c->files++;
    return 0;
}

static int copy_entry(const char *name, void *ctx)
{
    Ctx *x = (Ctx *)ctx, sub;
    char a[PATH_MAX_HERE], b[PATH_MAX_HERE];
    file_stat s;
    int rc;

    if (skipped(name) || (x->only && !has_name(x->only, name)))
        return 0;
    if (join(a, x->from, name) != 0 || join(b, x->to, name) != 0 || strlen(name) >= sizeof x->c->put->name ||
        x->depth >= DEPTH_MAX) {
        snprintf(x->c->bad, sizeof x->c->bad, "%.500s" SEP "%.255s", x->from, name);
        x->c->why = LC_COPY_PATH;
        return -1;
    }
    if (is_dir(a)) {
        if (same_folder(a, x->stop_at[0]) || (x->stop_at[1] && same_folder(a, x->stop_at[1])))
            return 0;
        errno = 0;
        if (make_dir(b) != 0)
            return stop(x->c, LC_COPY_WRITE, b);
        sub = *x;
        sub.from = a;
        sub.to = b;
        sub.only = NULL;
        sub.depth++;
        rc = step("read", a) ? -1 : each(a, copy_entry, &sub);
        return rc != 0 && !x->c->why ? stop(x->c, LC_COPY_READ, a) : rc;
    }
    /* A pipe or a socket never ends: not a file of ours. */
    if (STAT(a, &s) == 0 && (s.st_mode & S_IFMT) != S_IFREG)
        return 0;
    return copy_file(x->c, a, b) < 0 ? -1 : 0;
}

/* ---- into place ---- */

static LcCopyPut *add_put(LcCopy *c)
{
    LcCopyPut *p;

    if (c->nput == c->cap) {
        int cap = c->cap ? c->cap * 2 : 16;
        p = (LcCopyPut *)realloc(c->put, (size_t)cap * sizeof *p);
        if (!p)
            return NULL;
        c->put = p;
        c->cap = cap;
    }
    p = &c->put[c->nput];
    memset(p, 0, sizeof *p);
    return p;
}

/* What is at name in c->to out of the way, then the copy there (unless
 * only_aside). */
static int place(LcCopy *c, const char *name, int only_aside)
{
    char stage[PATH_MAX_HERE], from[PATH_MAX_HERE], to[PATH_MAX_HERE], before[PATH_MAX_HERE];
    LcCopyPut *p = add_put(c);

    if (!p || join(stage, c->to, STAGE) != 0 || join(from, stage, name) != 0 || join(to, c->to, name) != 0)
        return stop(c, LC_COPY_WRITE, name);
    snprintf(p->name, sizeof p->name, "%s", name);
    errno = 0;
    if (step("place", to))
        return stop(c, LC_COPY_WRITE, to);
    if (is_there(to)) {
        for (int i = 1; i < 1000; i++) {
            if (i == 1)
                snprintf(p->before, sizeof p->before, "%s.before", name);
            else
                snprintf(p->before, sizeof p->before, "%s.before%d", name, i);
            if (join(before, c->to, p->before) != 0)
                return stop(c, LC_COPY_PATH, to);
            if (!is_there(before))
                break;
        }
        if (is_there(before) || RENAME(to, before) != 0) {
            p->before[0] = 0;
            return stop(c, LC_COPY_WRITE, to);
        }
        c->nput++;
    }
    if (only_aside)
        return 0;
    if (RENAME(from, to) != 0) {
        if (!p->before[0])
            return stop(c, LC_COPY_WRITE, to);
        stop(c, LC_COPY_WRITE, to);
        return -1; /* lc_copy_undo puts what was there back */
    }
    p->placed = 1;
    if (!p->before[0])
        c->nput++;
    return 0;
}

typedef struct Order {
    LcCopy *c;
    int pass; /* 0: all but the settings and the saves */
} Order;

static int place_visit(const char *name, void *ctx)
{
    Order *o = (Order *)ctx;
    int pass = !strcmp(name, "U") ? 2 : !strcmp(name, "gdl.ini") ? 1 : 0;

    return pass == o->pass ? place(o->c, name, 0) : 0;
}

int lc_copy_undo(LcCopy *c)
{
    char stage[PATH_MAX_HERE], a[PATH_MAX_HERE], b[PATH_MAX_HERE];
    int rc = 0;

    if (join(stage, c->to, STAGE) != 0)
        return -1;
    make_dir(stage);
    for (int i = c->nput - 1; i >= 0; i--) {
        const LcCopyPut *p = &c->put[i];
        if (join(a, c->to, p->name) != 0 || join(b, stage, p->name) != 0)
            continue;
        if (p->placed && RENAME(a, b) != 0) {
            rc = -1;
            continue;
        }
        if (p->before[0] && (join(b, c->to, p->before) != 0 || RENAME(b, a) != 0))
            rc = -1;
    }
    c->nput = 0;
    remove_tree(stage, 0);
    return rc;
}

void lc_copy_free(LcCopy *c)
{
    free(c->put);
    c->put = NULL;
    c->nput = c->cap = 0;
}

int lc_copy(const char *from, const char *to, const char *const *only, const char *const *aside, const char *avoid,
            LcCopy *c)
{
    char stage[PATH_MAX_HERE], p[PATH_MAX_HERE];
    Order o;
    Ctx x;
    int n;

    memset(c, 0, sizeof *c);
    snprintf(c->to, sizeof c->to, "%s", to);
    if (strlen(to) >= sizeof c->to || join(stage, to, STAGE) != 0)
        return stop(c, LC_COPY_PATH, to);
    remove_tree(stage, 0); /* a copy closed half way */
    errno = 0;
    if (make_dir(stage) != 0)
        return stop(c, LC_COPY_WRITE, stage);
    memset(&x, 0, sizeof x);
    x.c = c;
    x.from = from;
    x.to = stage;
    x.stop_at[0] = to;
    x.stop_at[1] = avoid && *avoid && !same_folder(avoid, from) ? avoid : NULL;
    x.only = only;
    if (each(from, copy_entry, &x) != 0) {
        stop(c, LC_COPY_READ, from);
        remove_tree(stage, 0);
        return -1;
    }
    for (; aside && *aside; aside++)
        if (join(p, to, *aside) == 0 && is_there(p) && place(c, *aside, 1) != 0) {
            lc_copy_undo(c);
            return -1;
        }
    o.c = c;
    for (o.pass = 0; o.pass < 3; o.pass++)
        do { /* until none is left: as in remove_tree */
            n = c->nput;
            if (each(stage, place_visit, &o) != 0) {
                stop(c, LC_COPY_WRITE, to);
                lc_copy_undo(c);
                return -1;
            }
        } while (c->nput != n);
    remove_tree(stage, 0);
    return 0;
}
