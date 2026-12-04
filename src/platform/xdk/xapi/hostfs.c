/* Host file system helpers for the file and save modules, on the C
 * library plus the POSIX or MSVC directory calls. No <windows.h>. */
#define _FILE_OFFSET_BITS 64
#include "gdl_loadstats.h"
#include "xapi_internal.h"

#include <ctype.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>

#ifdef _WIN32
#include <direct.h>
#include <io.h>
typedef struct _stat64 host_stat_t;
#define host_stat _stat64
#else
#include <dirent.h>
#include <unistd.h>
typedef struct stat host_stat_t;
#define host_stat stat
#endif

int gdl_host_is_dir(const char *path)
{
    host_stat_t st;
    return host_stat(path, &st) == 0 && (st.st_mode & S_IFMT) == S_IFDIR;
}

int gdl_host_is_file(const char *path)
{
    host_stat_t st;
    return host_stat(path, &st) == 0 && (st.st_mode & S_IFMT) == S_IFREG;
}

int64_t gdl_host_mtime(const char *path)
{
    host_stat_t st;
    return host_stat(path, &st) == 0 ? (int64_t)st.st_mtime : 0;
}

int gdl_host_mkdir(const char *path)
{
#ifdef _WIN32
    int r = _mkdir(path);
#else
    int r = mkdir(path, 0777);
#endif
    return (r == 0 || gdl_host_is_dir(path)) ? 0 : -1;
}

int gdl_host_mkdirs(const char *path)
{
    char buf[GDL_PATH_MAX];
    size_t n = strlen(path);

    if (n >= sizeof(buf))
        return -1;
    memcpy(buf, path, n + 1);
    for (size_t i = 1; i < n; i++) {
        if (buf[i] == '/' || buf[i] == '\\') {
            char c = buf[i];
            /* Skip drive roots like C:/ */
            if (i == 2 && buf[1] == ':')
                continue;
            buf[i] = 0;
            if (!gdl_host_is_dir(buf) && gdl_host_mkdir(buf) != 0)
                return -1;
            buf[i] = c;
        }
    }
    return gdl_host_mkdir(buf);
}

int gdl_host_list(const char *dir, int (*fn)(const char *name, int is_dir, void *ctx), void *ctx)
{
    char full[GDL_PATH_MAX];
#ifdef _WIN32
    struct _finddata_t fd;
    intptr_t h;

    snprintf(full, sizeof(full), "%s/*", dir);
    h = _findfirst(full, &fd);
    if (h == -1)
        return -1;
    do {
        if (strcmp(fd.name, ".") == 0 || strcmp(fd.name, "..") == 0)
            continue;
        if (fn(fd.name, (fd.attrib & _A_SUBDIR) != 0, ctx))
            break;
    } while (_findnext(h, &fd) == 0);
    _findclose(h);
    return 0;
#else
    DIR *d = opendir(dir);
    struct dirent *e;

    if (!d)
        return -1;
    while ((e = readdir(d)) != NULL) {
        if (strcmp(e->d_name, ".") == 0 || strcmp(e->d_name, "..") == 0)
            continue;
        snprintf(full, sizeof(full), "%s/%s", dir, e->d_name);
        if (fn(e->d_name, gdl_host_is_dir(full), ctx))
            break;
    }
    closedir(d);
    return 0;
#endif
}

static int ci_equal(const char *a, const char *b)
{
    while (*a && *b) {
        if (toupper((unsigned char)*a) != toupper((unsigned char)*b))
            return 0;
        a++;
        b++;
    }
    return *a == *b;
}

typedef struct CiFind {
    const char *want;
    char found[260];
    int hit;
} CiFind;

static int ci_visit(const char *name, int is_dir, void *ctx)
{
    CiFind *f = ctx;
    (void)is_dir;
    if (ci_equal(name, f->want) && strlen(name) < sizeof(f->found)) {
        strcpy(f->found, name);
        f->hit = 1;
        return 1;
    }
    return 0;
}

int gdl_host_join_ci(char *out, size_t n, const char *dir, const char *name)
{
    host_stat_t st;
    CiFind f;

    snprintf(out, n, "%s/%s", dir, name);
    if (host_stat(out, &st) == 0)
        return 1;
    memset(&f, 0, sizeof(f));
    f.want = name;
    {
        uint64_t t0 = gdl_ls_t0();
        gdl_host_list(dir, ci_visit, &f);
        gdl_ls_add(GDL_LS_LIST, t0, 0);
    }
    if (!f.hit)
        return 0;
    snprintf(out, n, "%s/%s", dir, f.found);
    return 1;
}

/* Read-only folders, listed once (gdl_host_join_ro). */
typedef struct RoDir {
    struct RoDir *next;
    char *path;
    char **names;
    int n, cap;
} RoDir;

#define RO_BUCKETS 256
static RoDir *ro_dirs[RO_BUCKETS];

static unsigned ro_hash(const char *s)
{
    unsigned h = 2166136261u;
    for (; *s; s++)
        h = (h ^ (unsigned char)*s) * 16777619u;
    return h;
}

static int ro_add(const char *name, int is_dir, void *ctx)
{
    RoDir *d = ctx;
    size_t len = strlen(name) + 1;
    char *copy;

    (void)is_dir;
    if (d->n == d->cap) {
        int cap = d->cap ? d->cap * 2 : 16;
        char **nn = realloc(d->names, (size_t)cap * sizeof(*nn));
        if (!nn)
            return 1;
        d->names = nn;
        d->cap = cap;
    }
    if (!(copy = malloc(len)))
        return 1;
    memcpy(copy, name, len);
    d->names[d->n++] = copy;
    return 0;
}

/* The names in dir: no stat per entry, which gdl_host_list does off
 * Windows for is_dir. */
static void ro_list(RoDir *d)
{
#ifdef _WIN32
    gdl_host_list(d->path, ro_add, d);
#else
    DIR *dd = opendir(d->path);
    struct dirent *e;

    if (!dd)
        return;
    while ((e = readdir(dd)) != NULL)
        if (strcmp(e->d_name, ".") != 0 && strcmp(e->d_name, "..") != 0 && ro_add(e->d_name, 0, d))
            break;
    closedir(dd);
#endif
}

static RoDir *ro_dir(const char *path)
{
    unsigned b = ro_hash(path) % RO_BUCKETS;
    RoDir *d;
    size_t len;

    for (d = ro_dirs[b]; d; d = d->next)
        if (strcmp(d->path, path) == 0)
            return d;
    d = calloc(1, sizeof(*d));
    len = strlen(path) + 1;
    if (!d || !(d->path = malloc(len))) {
        free(d);
        return NULL;
    }
    memcpy(d->path, path, len);
    {
        uint64_t t0 = gdl_ls_t0();
        ro_list(d); /* a folder that isn't there lists as empty */
        gdl_ls_add(GDL_LS_LIST, t0, 0);
    }
    d->next = ro_dirs[b];
    ro_dirs[b] = d;
    return d;
}

int gdl_host_join_ro(char *out, size_t n, const char *dir, const char *name)
{
    RoDir *d = ro_dir(dir);
    const char *hit = NULL;

    if (!d)
        return gdl_host_join_ci(out, n, dir, name);
    /* The name as written, else one that differs only in case, as
     * gdl_host_join_ci's stat and listing find them. */
    for (int i = 0; i < d->n && !hit; i++)
        if (strcmp(d->names[i], name) == 0)
            hit = d->names[i];
    for (int i = 0; i < d->n && !hit; i++)
        if (ci_equal(d->names[i], name))
            hit = d->names[i];
    snprintf(out, n, "%s/%s", dir, hit ? hit : name);
    return hit != NULL;
}

typedef struct RmCtx {
    const char *dir;
    int failed;
} RmCtx;

static int rm_visit(const char *name, int is_dir, void *ctx)
{
    RmCtx *r = ctx;
    char full[GDL_PATH_MAX];

    snprintf(full, sizeof(full), "%s/%s", r->dir, name);
    if (is_dir ? gdl_host_remove_tree(full) : remove(full))
        r->failed = 1;
    return 0;
}

int gdl_host_remove_tree(const char *path)
{
    RmCtx r = {path, 0};

    if (!gdl_host_is_dir(path))
        return (remove(path) == 0 || errno == ENOENT) ? 0 : -1;
    gdl_host_list(path, rm_visit, &r);
#ifdef _WIN32
    if (_rmdir(path) != 0)
#else
    if (rmdir(path) != 0)
#endif
        return -1;
    return r.failed ? -1 : 0;
}

int gdl_host_copy(const char *from, const char *to)
{
    FILE *in = fopen(from, "rb"), *out;
    char buf[16384];
    size_t n;
    int bad = 0;

    if (!in)
        return -1;
    out = fopen(to, "wb");
    if (!out) {
        fclose(in);
        return -1;
    }
    while ((n = fread(buf, 1, sizeof(buf), in)) > 0)
        if (fwrite(buf, 1, n, out) != n) {
            bad = 1;
            break;
        }
    if (ferror(in))
        bad = 1;
    fclose(in);
    gdl_host_sync(out);
    if (fclose(out) != 0)
        bad = 1;
    if (bad)
        remove(to);
    return bad ? -1 : 0;
}

void gdl_host_sync(FILE *f)
{
    if (!f || fflush(f) != 0)
        return;
#ifdef _WIN32
    _commit(_fileno(f));
#else
    fsync(fileno(f));
#endif
}

int gdl_host_commit(const char *tmp, const char *path, const char *bak)
{
    /* The Switch's SD card refuses a rename over an existing file
     * (EEXIST), so each target is removed first. While path is missing
     * between the two renames, bak holds the last whole save, and the
     * file module takes it back on the next open. */
    remove(bak);
    if (gdl_host_is_file(path) && rename(path, bak) != 0)
        return -1;
    return rename(tmp, path);
}

int gdl_host_seek(FILE *f, int64_t pos)
{
#ifdef _MSC_VER
    return _fseeki64(f, pos, SEEK_SET);
#else
    return fseeko(f, (off_t)pos, SEEK_SET);
#endif
}

int64_t gdl_host_size(FILE *f)
{
    int64_t size;
#ifdef _MSC_VER
    if (_fseeki64(f, 0, SEEK_END) != 0)
        return -1;
    size = _ftelli64(f);
#else
    if (fseeko(f, 0, SEEK_END) != 0)
        return -1;
    size = (int64_t)ftello(f);
#endif
    return size;
}
