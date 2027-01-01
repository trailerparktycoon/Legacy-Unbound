/* XAPI file: CreateFileA and friends on Xbox paths (docs/xapi.md).
 *
 * D:\ is the player's game files: an extracted folder (GDL_DISC_DIR) or
 * their own disc image (GDL_DISC_IMAGE), read-only either way. Every other
 * drive (T:\ title data, U:\ user data, Z:\ cache, ...) is a folder named
 * after its letter in the user folder (GDL_USER_DIR, else user-data next
 * to the game in portable mode (gdl_portable.h), else SDL's pref path, or
 * gdl-user in the working directory for a headless run). Names
 * match case-insensitively, as on the Xbox. */
#define _FILE_OFFSET_BITS 64
#include "gdl_button_words.h"
#include "gdl_loadstats.h"
#include "gdl_own_path.h"
#include "gdl_platform.h"
#include "gdl_portable.h"
#include "xdk/xapi.h"
#include "xapi_internal.h"
#include "gdl_savebundle.h"
#include "savestore.h"

#include <SDL.h>
#include <ctype.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#ifdef __ANDROID__
#include <unistd.h>
#endif

#define FILE_MAGIC 0x46646C47u /* "GldF" */
#define MAX_COMPONENTS 64
#define MAX_HANDLES 256
/* stdio's buffer for a disc file read through ReadFile: newlib's is 1 KB,
 * so every read of a few kilobytes was several SD card reads on the
 * Switch. (gdl_fopen's disc files are unbuffered: open_disc_file.) */
#define DISC_BUF (64 * 1024)

typedef struct GdlFile {
    uint32_t magic;
    FILE *fp;
    int image;          /* fp is the disc image; data starts at base */
    uint64_t base, size; /* image files only */
    uint64_t pos;
    int can_read, can_write;
    /* A disc folder's file: its size, fixed, and where fp is now (UINT64_MAX
     * when not known), so a read needs no seek to the end for the size and
     * no seek at all when it carries on from the last one. */
    int disc;
    uint64_t disc_size, fp_pos;
    char *save_path;    /* a save written through a copy: put in place on close */
    /* A save opened with write access and not written yet: fp reads the
     * file itself, and the copy is made at the first write. */
    int save_unwritten;
    int save_failed; /* a write to the copy failed: it never replaces the save */
    int save_bad;    /* a damaged Game.xsv with no whole copy: reads fail */
    /* A save read from memory (save_cache): fp is NULL until a write. */
    unsigned char *mem;
    uint64_t mem_size;
    /* A netplay session's T:\ or U:\ file (savestore.c), in memory: not
     * written yet (its first write is rollback's barrier), and written. */
    GdlMemFile *store;
    int store_unwritten, wrote;
    char *log_name;     /* GDL_READ_LOG: the Xbox path opened */
} GdlFile;

/* GDL_READ_LOG=<file>: one line per read the game makes, "R <path> <offset>
 * <length> <destination> <fnv1a32 of the bytes>", so a level load on two
 * builds can be compared read by read (docs/livecopy.md, the Switch's level
 * load). gdl_read_log_note adds a line of its own (canon.c: the pool's
 * base, so destinations become pool offsets). */
static FILE *read_log;
static int read_log_state; /* 0 not looked at, 1 on, -1 off */
static SDL_SpinLock read_log_lock;

static int read_log_on(void)
{
    if (!read_log_state) {
        const char *path = getenv("GDL_READ_LOG");
        read_log = path && *path ? fopen(path, "w") : NULL;
        read_log_state = read_log ? 1 : -1;
    }
    return read_log_state > 0;
}

void gdl_read_log_note(const char *line)
{
    if (!read_log_on())
        return;
    SDL_AtomicLock(&read_log_lock);
    fprintf(read_log, "%s\n", line);
    fflush(read_log);
    SDL_AtomicUnlock(&read_log_lock);
}

/* GDL_READ_WATCH's words (canon.c sets them once the pool is there): each
 * check point notes a change since the one before, with both names, so a
 * write the frame check can't place is narrowed to the calls between. */
uintptr_t gdl_watch_addr[16];
static uint32_t watch_val[16];
int gdl_watch_n;
static const char *watch_last = "start";

void gdl_watch_check(const char *where)
{
    if (!gdl_watch_n || !read_log_on())
        return;
    for (int i = 0; i < gdl_watch_n; i++) {
        uint32_t v;
        memcpy(&v, (const void *)gdl_watch_addr[i], 4);
        if (v != watch_val[i]) {
            char line[160];
            snprintf(line, sizeof(line), "C %llx %08x -> %08x between %s and %s",
                     (unsigned long long)gdl_watch_addr[i], (unsigned)watch_val[i], (unsigned)v, watch_last, where);
            watch_val[i] = v;
            gdl_read_log_note(line);
        }
    }
    watch_last = where;
}

/* The help text's swappable words where the game has read them
 * (docs/livecopy.md, "The help text"): button_words.c shows START as PLUS
 * on some consoles, so those bytes of the game's memory differ per console
 * and stay each console's own in a live copy (canon.c). The places are the
 * same on every console, swapped or not: a text file's swappable words are
 * found by swapping a copy at open. A place stops being one when the game
 * reads over it or frees it. */
#define MAX_WORD_HOLES 256
static uintptr_t word_hole_p[MAX_WORD_HOLES];
static uint32_t word_hole_n[MAX_WORD_HOLES];
static int nword_holes;
static SDL_SpinLock word_lock;

typedef struct {
    FILE *fp;
    int n;
    uint32_t at[32], len[32]; /* offsets in the file */
} WordFile;
static WordFile word_files[8];

/* Under word_lock: forget every hole that overlaps [p, p + n). */
static void word_holes_drop(uintptr_t p, size_t n)
{
    for (int i = 0; i < nword_holes;)
        if (word_hole_p[i] < p + n && p < word_hole_p[i] + word_hole_n[i]) {
            if (read_log_on()) {
                char line[80];
                snprintf(line, sizeof line, "W drop %llx (%llx +%llx)", (unsigned long long)word_hole_p[i],
                         (unsigned long long)p, (unsigned long long)n);
                gdl_read_log_note(line);
            }
            word_hole_p[i] = word_hole_p[nword_holes - 1];
            word_hole_n[i] = word_hole_n[nword_holes - 1];
            nword_holes--;
        } else {
            i++;
        }
}

void gdl_word_holes_written(const void *p, size_t n)
{
    if (!nword_holes || !n)
        return;
    SDL_AtomicLock(&word_lock);
    word_holes_drop((uintptr_t)p, n);
    SDL_AtomicUnlock(&word_lock);
}

/* canon.c: the holes now, up to max. */
int gdl_word_holes(uintptr_t *p, size_t *n, int max)
{
    int k;
    SDL_AtomicLock(&word_lock);
    k = nword_holes < max ? nword_holes : max;
    for (int i = 0; i < k; i++) {
        p[i] = word_hole_p[i];
        n[i] = word_hole_n[i];
    }
    SDL_AtomicUnlock(&word_lock);
    return k;
}

/* f, a text file at its start: note its swappable words' places (f is
 * left at its start). */
static void word_file_scan(FILE *f, FILE *as)
{
    long n;
    char *a, *b;
    WordFile w = {as, 0, {0}, {0}};

    if (fseek(f, 0, SEEK_END) != 0 || (n = ftell(f)) <= 0 || fseek(f, 0, SEEK_SET) != 0)
        return;
    a = (char *)malloc((size_t)n * 2);
    if (!a)
        return;
    b = a + n;
    if (fread(a, 1, (size_t)n, f) == (size_t)n) {
        memcpy(b, a, (size_t)n);
        if (gdl_button_words_text(b, (size_t)n))
            for (long i = 0; i < n && w.n < 32;) {
                long j = i;
                if (a[i] == b[i]) {
                    i++;
                    continue;
                }
                while (j < n && a[j] != b[j])
                    j++;
                w.at[w.n] = (uint32_t)i;
                w.len[w.n++] = (uint32_t)(j - i);
                i = j;
            }
    }
    free(a);
    fseek(f, 0, SEEK_SET);
    if (read_log_on()) {
        char line[64];
        snprintf(line, sizeof line, "W scan %d places", w.n);
        gdl_read_log_note(line);
    }
    if (!w.n)
        return;
    SDL_AtomicLock(&word_lock);
    for (int i = 0; i < 8; i++)
        if (!word_files[i].fp || word_files[i].fp == as) {
            word_files[i] = w;
            break;
        }
    SDL_AtomicUnlock(&word_lock);
}

/* A read of n bytes at pos into buf from fp: its words become holes. */
static void word_file_read(FILE *fp, long pos, const void *buf, size_t n)
{
    SDL_AtomicLock(&word_lock);
    word_holes_drop((uintptr_t)buf, n);
    for (int i = 0; i < 8; i++)
        if (word_files[i].fp == fp && pos >= 0) {
            for (int k = 0; k < word_files[i].n; k++) {
                long lo = (long)word_files[i].at[k], hi = lo + (long)word_files[i].len[k];
                if (lo < pos)
                    lo = pos;
                if (hi > pos + (long)n)
                    hi = pos + (long)n;
                if (lo < hi && nword_holes < MAX_WORD_HOLES) {
                    if (read_log_on()) {
                        char line[64];
                        snprintf(line, sizeof line, "W hole %llx +%ld", (unsigned long long)((uintptr_t)buf + (uintptr_t)(lo - pos)), hi - lo);
                        gdl_read_log_note(line);
                    }
                    word_hole_p[nword_holes] = (uintptr_t)buf + (uintptr_t)(lo - pos);
                    word_hole_n[nword_holes++] = (uint32_t)(hi - lo);
                }
            }
            break;
        }
    SDL_AtomicUnlock(&word_lock);
}

static void word_file_close(FILE *fp)
{
    SDL_AtomicLock(&word_lock);
    for (int i = 0; i < 8; i++)
        if (word_files[i].fp == fp)
            memset(&word_files[i], 0, sizeof(word_files[i]));
    SDL_AtomicUnlock(&word_lock);
}

/* ml_mem.c's AllocMem, AllocHiMem and FreeUnlockedMem (src/game/patches.txt):
 * a free's holes are gone; with GDL_READ_LOG a line each, then
 * GDL_READ_WATCH's check. */
void gdl_alloc_note(const char *kind, long amount, const void *at)
{
    char line[96];
    /* The game reads a file into the pool's top and then allocates it, so
     * an allocation keeps the holes; a free gives the memory above its mark
     * back, and the holes there go. */
    if (kind[0] == 'F' && nword_holes)
        gdl_word_holes_written(at, (size_t)(UINTPTR_MAX - (uintptr_t)at));
    if (!read_log_on())
        return;
    snprintf(line, sizeof(line), "A %s %ld %llx", kind, amount, (unsigned long long)(uintptr_t)at);
    gdl_read_log_note(line);
    gdl_watch_check(kind);
}

static void read_log_line(const char *name, uint64_t pos, const void *buf, size_t n)
{
    const unsigned char *b = buf;
    uint32_t h = 2166136261u;

    for (size_t i = 0; i < n; i++)
        h = (h ^ b[i]) * 16777619u;
    SDL_AtomicLock(&read_log_lock);
    fprintf(read_log, "R %s %llu %llu %llx %08x\n", name ? name : "?", (unsigned long long)pos,
            (unsigned long long)n, (unsigned long long)(uintptr_t)buf, (unsigned)h);
    fflush(read_log);
    SDL_AtomicUnlock(&read_log_lock);
}

static GdlFile *handles[MAX_HANDLES];
static SDL_SpinLock handle_lock;

static char user_dir[GDL_PATH_MAX];
static GdlXiso disc_image;
static int disc_image_tried, disc_image_ok;
static int warned_no_disc;

static void slashes(char *s)
{
    for (; *s; s++)
        if (*s == '\\')
            *s = '/';
}

const char *gdl_xapi_user_dir(void)
{
    if (!user_dir[0]) {
        const char *env = getenv("GDL_USER_DIR");
        char *pref = NULL;
        size_t n;

        if (env && *env) {
            snprintf(user_dir, sizeof(user_dir), "%s", env);
        } else if (gdl_config.headless) {
            /* Tests and reference runs never touch the player's saves;
             * their output goes in the working directory, like GDL_SHOT's. */
            snprintf(user_dir, sizeof(user_dir), "gdl-user");
        } else if (gdl_portable_dir(user_dir, sizeof(user_dir))) {
            /* portable.txt next to the game (gdl_portable.h). */
        } else if ((pref = gdl_pref_path()) != NULL) {
            snprintf(user_dir, sizeof(user_dir), "%s", pref);
            SDL_free(pref);
        } else {
            snprintf(user_dir, sizeof(user_dir), "gdl-user");
        }
        slashes(user_dir);
        n = strlen(user_dir);
        while (n > 1 && user_dir[n - 1] == '/')
            user_dir[--n] = 0;
        gdl_host_mkdirs(user_dir);
    }
    return user_dir;
}

/* Netplay moves a joiner to its session folder before the game starts
 * (net.c): the next call reads GDL_USER_DIR again. */
void gdl_xapi_user_dir_reset(void)
{
    user_dir[0] = 0;
    gdl_xapi_saves_changed();
}

static SDL_atomic_t saves_generation;

unsigned gdl_xapi_saves_generation(void)
{
    return (unsigned)SDL_AtomicGet(&saves_generation);
}

void gdl_xapi_saves_changed(void)
{
    SDL_AtomicIncRef(&saves_generation);
}

GdlXiso *gdl_xapi_disc_image(void)
{
    const char *path = getenv("GDL_DISC_IMAGE");

    if (!path || !*path)
        return NULL;
    if (!disc_image_tried) {
        disc_image_tried = 1;
        disc_image_ok = gdl_xiso_open(&disc_image, path) == 0;
        if (!disc_image_ok)
            fprintf(stderr, "gdl: GDL_DISC_IMAGE %s is not an Xbox disc image\n", path);
    }
    return disc_image_ok ? &disc_image : NULL;
}

/* GDL_DISC_IMAGE or GDL_DISC_DIR now name other game files (the start
 * screen's Game files page): the next look opens them. Only before the
 * game has files of the old ones open. */
void gdl_xapi_disc_changed(void)
{
    if (disc_image_ok)
        gdl_xiso_close(&disc_image);
    disc_image_tried = disc_image_ok = 0;
}

/* Disc paths, resolved once (docs/load-speed.md). The disc folder is
 * read-only, so an Xbox path always lands on the same host path; finding
 * it took a stat per folder on the way (and a folder listing for a name in
 * another case), a few milliseconds a file on the Switch's SD card, and the
 * game opens most files two or three times. Keyed by the path exactly as
 * the game wrote it and the disc folder it was resolved in. */
#define PATH_CACHE_SLOTS 4096 /* a power of two; the disc has 2,479 files */

typedef struct PathEntry {
    uint64_t hash;
    char *xbox, *host;
} PathEntry;

static PathEntry path_cache[PATH_CACHE_SLOTS];
static unsigned path_cache_used;
static char path_cache_dir[GDL_PATH_MAX];
static SDL_SpinLock path_lock;
static SDL_SpinLock resolve_lock; /* gdl_host_join_ro's folder lists */

static uint64_t path_hash(const char *s)
{
    uint64_t h = 1469598103934665603ull;
    for (; *s; s++)
        h = (h ^ (unsigned char)*s) * 1099511628211ull;
    return h;
}

/* The host path for xbox_path into out (GDL_PATH_MAX), 1 if known. */
static int path_cache_get(const char *dir, const char *xbox_path, char *out)
{
    uint64_t h = path_hash(xbox_path);
    int hit = 0;

    SDL_AtomicLock(&path_lock);
    if (strcmp(path_cache_dir, dir) == 0) {
        for (unsigned i = (unsigned)h & (PATH_CACHE_SLOTS - 1);; i = (i + 1) & (PATH_CACHE_SLOTS - 1)) {
            PathEntry *e = &path_cache[i];
            if (!e->xbox)
                break;
            if (e->hash == h && strcmp(e->xbox, xbox_path) == 0) {
                snprintf(out, GDL_PATH_MAX, "%s", e->host);
                hit = 1;
                break;
            }
        }
    }
    SDL_AtomicUnlock(&path_lock);
    return hit;
}

static char *dup_str(const char *s)
{
    size_t n = strlen(s) + 1;
    char *d = malloc(n);

    if (d)
        memcpy(d, s, n);
    return d;
}

static void path_cache_put(const char *dir, const char *xbox_path, const char *host)
{
    uint64_t h = path_hash(xbox_path);

    SDL_AtomicLock(&path_lock);
    if (strcmp(path_cache_dir, dir) != 0) {
        /* Another disc folder: start over. */
        for (unsigned i = 0; i < PATH_CACHE_SLOTS; i++) {
            free(path_cache[i].xbox);
            free(path_cache[i].host);
        }
        memset(path_cache, 0, sizeof(path_cache));
        path_cache_used = 0;
        snprintf(path_cache_dir, sizeof(path_cache_dir), "%s", dir);
    }
    /* Three quarters full at most, so a probe always ends. */
    if (path_cache_used < PATH_CACHE_SLOTS / 4 * 3 && strlen(dir) < sizeof(path_cache_dir)) {
        unsigned i = (unsigned)h & (PATH_CACHE_SLOTS - 1);
        while (path_cache[i].xbox && !(path_cache[i].hash == h && strcmp(path_cache[i].xbox, xbox_path) == 0))
            i = (i + 1) & (PATH_CACHE_SLOTS - 1);
        if (!path_cache[i].xbox) {
            char *x = dup_str(xbox_path), *p = dup_str(host);
            if (x && p) {
                path_cache[i].hash = h;
                path_cache[i].xbox = x;
                path_cache[i].host = p;
                path_cache_used++;
            } else {
                free(x);
                free(p);
            }
        }
    }
    SDL_AtomicUnlock(&path_lock);
}

int gdl_xapi_resolve(const char *xbox_path, GdlPath *out)
{
    const char *whole = xbox_path;
    char buf[GDL_PATH_MAX], *comp[MAX_COMPONENTS], *p;
    int n = 0;

    memset(out, 0, sizeof(*out));
    if (!xbox_path || strlen(xbox_path) >= sizeof(buf)) {
        SetLastError(ERROR_INVALID_PARAMETER);
        return -1;
    }
    /* A path with no drive is relative to the title's own folder, D:\. */
    if (isalpha((unsigned char)xbox_path[0]) && xbox_path[1] == ':') {
        out->drive = (char)toupper((unsigned char)xbox_path[0]);
        xbox_path += 2;
    } else {
        out->drive = 'D';
    }
    snprintf(buf, sizeof(buf), "%s", xbox_path);
    for (p = buf; *p;) {
        char *start;
        while (*p == '\\' || *p == '/')
            p++;
        if (!*p)
            break;
        start = p;
        while (*p && *p != '\\' && *p != '/')
            p++;
        if (*p)
            *p++ = 0;
        if (strcmp(start, ".") == 0)
            continue;
        if (strcmp(start, "..") == 0) {
            if (n)
                n--;
            continue;
        }
        if (n == MAX_COMPONENTS) {
            SetLastError(ERROR_PATH_NOT_FOUND);
            return -1;
        }
        comp[n++] = start;
    }

    out->disc = out->drive == 'D';
    if (out->disc && gdl_xapi_disc_image()) {
        size_t len = 0;
        out->kind = GDL_PATH_IMAGE;
        for (int i = 0; i < n; i++)
            len += (size_t)snprintf(out->image_path + len, sizeof(out->image_path) - len, "%s%s",
                                    i ? "\\" : "", comp[i]);
        return 0;
    }

    out->kind = GDL_PATH_HOST;
    if (out->disc) {
        const char *dir = getenv("GDL_DISC_DIR");
        if (!dir || !*dir) {
            if (!warned_no_disc++)
                fprintf(stderr, "gdl: no game files: choose your disc image under Game files (the "
                                "launcher or the start screen), or set GDL_DISC_DIR or "
                                "GDL_DISC_IMAGE\n");
            SetLastError(ERROR_PATH_NOT_FOUND);
            return -1;
        }
        if (path_cache_get(dir, whole, out->host_path))
            return 0;
        snprintf(out->host_path, sizeof(out->host_path), "%s", dir);
        slashes(out->host_path);
        /* The disc's folders are listed once (gdl_host_join_ro): a new
         * file costs no stat on the way. */
        SDL_AtomicLock(&resolve_lock);
        for (int i = 0; i < n; i++) {
            char next[GDL_PATH_MAX];
            gdl_host_join_ro(next, sizeof(next), out->host_path, comp[i]);
            snprintf(out->host_path, sizeof(out->host_path), "%s", next);
        }
        SDL_AtomicUnlock(&resolve_lock);
        path_cache_put(dir, whole, out->host_path);
        return 0;
    } else {
        snprintf(out->host_path, sizeof(out->host_path), "%s/%c", gdl_xapi_user_dir(), out->drive);
        /* The Xbox's drives are always there. */
        gdl_host_mkdir(out->host_path);
    }
    for (int i = 0; i < n; i++) {
        char next[GDL_PATH_MAX];
        gdl_host_join_ci(next, sizeof(next), out->host_path, comp[i]);
        snprintf(out->host_path, sizeof(out->host_path), "%s", next);
    }
    return 0;
}

/* Handles --------------------------------------------------------------- */

static HANDLE add_handle(GdlFile *f)
{
    HANDLE h = INVALID_HANDLE_VALUE;

    SDL_AtomicLock(&handle_lock);
    for (int i = 0; i < MAX_HANDLES; i++)
        if (!handles[i]) {
            handles[i] = f;
            h = f;
            break;
        }
    SDL_AtomicUnlock(&handle_lock);
    return h;
}

static GdlFile *find_handle(HANDLE h, int remove_it)
{
    GdlFile *f = NULL;

    SDL_AtomicLock(&handle_lock);
    for (int i = 0; i < MAX_HANDLES; i++)
        if (handles[i] && handles[i] == h) {
            f = handles[i];
            if (remove_it)
                handles[i] = NULL;
            break;
        }
    SDL_AtomicUnlock(&handle_lock);
    if (!f)
        SetLastError(ERROR_INVALID_HANDLE);
    return f;
}

static HANDLE fail(DWORD err)
{
    SetLastError(err);
    return INVALID_HANDLE_VALUE;
}

/* Saves and options (T:\ and U:\) are written crash-safe: a handle with
 * write access works on <name>.tmp, a copy of the file, and CloseHandle
 * (for a slot's Game.xsv, the write of its last byte) puts it in place,
 * keeping the version before as <name>.bak. A crash, a power loss or a
 * full disk mid-save leaves the last whole save, never half of one; a file
 * lost between the two renames comes back when it is next opened.
 * docs/xapi.md, "Saves". */
static int is_save_file(const GdlPath *p)
{
    return p->kind == GDL_PATH_HOST && !p->disc && (p->drive == 'T' || p->drive == 'U');
}

static void side_path(char *out, size_t n, const char *path, const char *ext)
{
    snprintf(out, n, "%s%s", path, ext);
}

/* A save file that is missing: the newest whole copy moved back
 * (gdl_savebundle.h, gdl_save_newest: a save cut off between its two
 * renames, or in 0.9.8 and before with its folder moved away). */
static void recover_save(const char *path)
{
    char from[GDL_PATH_MAX + 16];

    if (gdl_host_is_file(path) || !gdl_save_recover(path, from, sizeof(from)))
        return;
    gdl_xapi_saves_changed();
    fprintf(stderr, "gdl: save %s was missing; taken back from %s\n", path, from);
}

/* The save's working copy, opened in `mode` ("r+b" starts from the file,
 * "w+b" from nothing). */
static FILE *open_save_copy(const char *path, const char *mode, int exists)
{
    char tmp[GDL_PATH_MAX + 8];

    side_path(tmp, sizeof(tmp), path, ".tmp");
    gdl_xapi_saves_changed();
    remove(tmp);
    if (gdl_save_fresh(path)) /* the slot deleted and made again (save.c) */
        exists = 0;
    if (mode[0] == 'r' && exists && gdl_host_copy(path, tmp) != 0)
        return NULL;
    return fopen(tmp, mode[0] == 'r' && !exists ? "w+b" : mode);
}

/* The working copy in the save's place: 0, or -1 with the save before it
 * kept. A write that failed (a full disk) never gets there. */
static int commit_save(GdlFile *f)
{
    char tmp[GDL_PATH_MAX + 8];
    int r;

    side_path(tmp, sizeof(tmp), f->save_path, ".tmp");
    r = gdl_save_close(f->fp) != 0 || f->save_failed ? -1 : 0;
    f->fp = NULL;
    if (r != 0)
        remove(tmp);
    else
        r = gdl_save_commit(tmp, f->save_path);
    if (r != 0)
        fprintf(stderr, "gdl: save %s not written (is the storage full?); the one before it is kept\n", f->save_path);
    f->save_failed = 0;
    gdl_xapi_saves_changed();
    return r;
}

/* A slot's Game.xsv with its last byte written goes in place now, not at
 * CloseHandle: the game only looks at what WriteFile says, so its "save
 * failed" is the one place a player learns that it did. The handle then
 * reads the save itself, as one just opened. */
static int commit_whole_save(GdlFile *f)
{
    int r = commit_save(f);

    f->save_unwritten = 1;
    f->fp = fopen(f->save_path, "rb");
    f->fp_pos = UINT64_MAX;
    return r;
}

/* Saves read again and again: the menus load every save each frame
 * (create_file, above), and each open was a path walk, three file checks
 * and an SD card open. A save file's bytes, read once, are kept by its Xbox
 * path until the port next changes a save or the user folder
 * (gdl_xapi_saves_generation); an open that would change nothing reads
 * them from memory. */
#define SAVE_CACHE 16
#define SAVE_CACHE_MAX (64 * 1024)

typedef struct SaveCached {
    char key[MAX_PATH];
    char *host;
    unsigned generation;
    unsigned char *data;
    size_t size;
    int bad;
    unsigned used;
} SaveCached;

static SaveCached save_cache[SAVE_CACHE];
static unsigned save_cache_clock;
static SDL_SpinLock save_cache_lock;

/* The Xbox path as a key: upper case, one kind of slash. 0 when it is not
 * on T:\ or U:\ or is too long. */
static int save_key(const char *xbox, char *key)
{
    size_t i;
    char d = xbox ? (char)toupper((unsigned char)xbox[0]) : 0;

    if ((d != 'T' && d != 'U') || xbox[1] != ':')
        return 0;
    for (i = 0; xbox[i]; i++) {
        if (i + 1 >= MAX_PATH)
            return 0;
        key[i] = xbox[i] == '/' ? '\\' : (char)toupper((unsigned char)xbox[i]);
    }
    key[i] = 0;
    return 1;
}

/* Opens that only read (or have write access and have not written):
 * OPEN_EXISTING, or OPEN_ALWAYS of a file that is there. */
static int save_read_open(DWORD disposition)
{
    return disposition == OPEN_EXISTING || disposition == OPEN_ALWAYS;
}

static HANDLE add_handle(GdlFile *f);

static HANDLE save_cache_open(const char *key, DWORD access, DWORD disposition)
{
    unsigned gen = gdl_xapi_saves_generation();
    GdlFile *f = NULL;
    int hit = 0;

    SDL_AtomicLock(&save_cache_lock);
    for (int i = 0; i < SAVE_CACHE; i++) {
        SaveCached *c = &save_cache[i];
        if (!c->data || c->generation != gen || strcmp(c->key, key) != 0)
            continue;
        hit = 1;
        if ((f = calloc(1, sizeof(*f))) != NULL &&
            (f->mem = malloc(c->size ? c->size : 1)) != NULL &&
            (!(access & GENERIC_WRITE) || (f->save_path = dup_str(c->host)) != NULL)) {
            memcpy(f->mem, c->data, c->size);
            f->mem_size = c->size;
            f->save_bad = c->bad;
            c->used = ++save_cache_clock;
        } else if (f) {
            free(f->mem);
            free(f);
            f = NULL;
        }
        break;
    }
    SDL_AtomicUnlock(&save_cache_lock);
    if (!hit)
        return NULL;
    if (!f)
        return fail(ERROR_NOT_ENOUGH_MEMORY);
    f->magic = FILE_MAGIC;
    f->can_read = (access & GENERIC_READ) != 0;
    f->can_write = (access & GENERIC_WRITE) != 0;
    f->save_unwritten = f->can_write;
    f->fp_pos = UINT64_MAX;
    SetLastError(disposition == OPEN_ALWAYS ? ERROR_ALREADY_EXISTS : ERROR_SUCCESS);
    {
        HANDLE h = add_handle(f);
        if (h == INVALID_HANDLE_VALUE) {
            free(f->save_path);
            free(f->mem);
            free(f);
        }
        return h;
    }
}

/* A save just opened to read (fp, "rb"): its bytes into memory for the
 * handle, and kept for the next open if nothing changed since `gen`. */
static void save_cache_fill(GdlFile *f, const char *key, const char *host, unsigned gen)
{
    int64_t size = gdl_host_size(f->fp);
    unsigned char *data, *whole;
    char from[GDL_PATH_MAX + 16];
    SaveCached *c;

    int xsv = gdl_save_is_xsv(host), bad = 0;

    if (xsv && size > SAVE_CACHE_MAX)
        size = 0; /* damaged: far too long */
    if (size < 0 || size > SAVE_CACHE_MAX || gdl_host_seek(f->fp, 0) != 0)
        return;
    if (!(data = malloc(size ? (size_t)size : 1)))
        return;
    if (fread(data, 1, (size_t)size, f->fp) != (size_t)size) {
        free(data);
        gdl_host_seek(f->fp, 0);
        return;
    }
    /* A damaged save: the newest whole one in its place, which the game
     * would otherwise show as an empty slot. The file stays as it is until
     * the slot is saved again. With none, reads fail: the game doesn't look
     * at how much it got, and a file cut to nothing would leave it the
     * character of the slot it loaded before. */
    if (xsv && !gdl_save_whole(data, (size_t)size)) {
        whole = malloc(GDL_XSV_SIZE + 1);
        bad = 1;
        if (whole && gdl_save_newest(host, from, sizeof(from), whole) != GDL_SAVE_NONE) {
            fprintf(stderr, "gdl: save %s is damaged; using %s\n", host, from);
            free(data);
            data = whole;
            size = GDL_XSV_SIZE;
            bad = 0;
        } else {
            free(whole);
        }
    }
    fclose(f->fp);
    f->fp = NULL;
    f->mem = data;
    f->mem_size = (uint64_t)size;
    f->save_bad = bad;

    SDL_AtomicLock(&save_cache_lock);
    if (gdl_xapi_saves_generation() == gen) {
        c = &save_cache[0];
        for (int i = 0; i < SAVE_CACHE; i++) {
            if (!save_cache[i].data || save_cache[i].generation != gen) {
                c = &save_cache[i];
                break;
            }
            if (save_cache[i].used < c->used)
                c = &save_cache[i];
        }
        free(c->data);
        free(c->host);
        c->data = malloc(size ? (size_t)size : 1);
        c->host = dup_str(host);
        if (c->data && c->host) {
            memcpy(c->data, data, (size_t)size);
            c->size = (size_t)size;
            c->bad = bad;
            c->generation = gen;
            c->used = ++save_cache_clock;
            snprintf(c->key, sizeof(c->key), "%s", key);
        } else {
            free(c->data);
            free(c->host);
            c->data = NULL;
            c->host = NULL;
        }
    }
    SDL_AtomicUnlock(&save_cache_lock);
}

static HANDLE open_image_file(const GdlPath *path, DWORD access, DWORD disposition)
{
    GdlXiso *iso = gdl_xapi_disc_image();
    GdlXisoEntry e;
    GdlFile *f;

    if (gdl_xiso_lookup(iso, path->image_path, &e) != 0)
        return fail(disposition == OPEN_EXISTING || disposition == TRUNCATE_EXISTING
                        ? ERROR_FILE_NOT_FOUND
                        : ERROR_ACCESS_DENIED);
    if ((access & GENERIC_WRITE) || (e.attributes & GDL_XISO_ATTR_DIRECTORY) ||
        disposition == CREATE_NEW || disposition == CREATE_ALWAYS ||
        disposition == TRUNCATE_EXISTING)
        return fail(ERROR_ACCESS_DENIED);
    f = calloc(1, sizeof(*f));
    if (!f)
        return fail(ERROR_NOT_ENOUGH_MEMORY);
    /* Each handle reads through its own FILE, so threads don't share a
     * file position. */
    f->fp = gdl_xiso_fopen(getenv("GDL_DISC_IMAGE"));
    if (!f->fp) {
        free(f);
        return fail(ERROR_FILE_NOT_FOUND);
    }
    f->magic = FILE_MAGIC;
    f->image = 1;
    f->fp_pos = UINT64_MAX;
    f->base = iso->base + (uint64_t)e.sector * GDL_XISO_SECTOR;
    f->size = e.size;
    f->can_read = (access & GENERIC_READ) != 0;
    if (disposition == OPEN_ALWAYS)
        SetLastError(ERROR_ALREADY_EXISTS);
    else
        SetLastError(ERROR_SUCCESS);
    return add_handle(f);
}

static HANDLE create_file(LPCSTR lpFileName, DWORD dwDesiredAccess, DWORD dwCreationDisposition);

/* Rollback (src/game/rollback.c): a file opened for writing (a save) is a
 * barrier, as a load is: the frame waits for the real pads first and, if
 * they differ from the predicted ones, goes back and runs again, so no
 * predicted frame writes what a replay wouldn't. save.c's too. */
void (*gdl_file_write_barrier_hook)(void);

/* Every write barrier goes through here (save.c's too). The barrier can go
 * back to the frame's start and not return; the game's character select
 * sets whose U:\ it sees around a save (savestore.h gdl_store_view), and
 * the frame run again starts from the default, as the first run did. */
void gdl_xapi_write_barrier(void)
{
    int v;

    if (!gdl_file_write_barrier_hook)
        return;
    v = gdl_store_viewer();
    gdl_store_view(-1);
    gdl_file_write_barrier_hook();
    gdl_store_view(v);
}

HANDLE WINAPI CreateFileA(LPCSTR lpFileName, DWORD dwDesiredAccess, DWORD dwShareMode,
                          LPSECURITY_ATTRIBUTES lpSecurityAttributes,
                          DWORD dwCreationDisposition, DWORD dwFlagsAndAttributes,
                          HANDLE hTemplateFile)
{
    uint64_t t0 = gdl_ls_t0();
    HANDLE h;

    (void)dwShareMode;
    (void)lpSecurityAttributes;
    (void)dwFlagsAndAttributes;
    (void)hTemplateFile;
    h = create_file(lpFileName, dwDesiredAccess, dwCreationDisposition);
    gdl_ls_add(GDL_LS_OPEN, t0, 0);
    if (h != INVALID_HANDLE_VALUE && read_log_on()) {
        GdlFile *f = find_handle(h, 0);
        if (f)
            f->log_name = strdup(lpFileName);
    }
    return h;
}

/* In a netplay session T:\ and U:\ are the session's saves, in memory:
 * nothing another console sent is written to this one's disk. As on the
 * disk, an open that would change nothing waits for its first write to be
 * rollback's barrier; any other open with write access is one now. */
static HANDLE open_store_file(LPCSTR lpFileName, DWORD access, DWORD disposition)
{
    unsigned err;
    int write = (access & GENERIC_WRITE) != 0;
    int exists = gdl_store_file(lpFileName, NULL, 0) >= 0;
    int keeps = exists && (disposition == OPEN_EXISTING || disposition == OPEN_ALWAYS);
    GdlMemFile *m;
    GdlFile *f;

    if (write && !keeps)
        gdl_xapi_write_barrier();
    if (!(m = gdl_store_open(lpFileName, write, disposition, &err)))
        return fail(err);
    f = calloc(1, sizeof(*f));
    if (!f)
        return fail(ERROR_NOT_ENOUGH_MEMORY);
    f->magic = FILE_MAGIC;
    f->store = m;
    f->can_read = (access & GENERIC_READ) != 0;
    f->can_write = write;
    f->store_unwritten = write && keeps;
    f->wrote = write && !keeps;
    SetLastError(err);
    return add_handle(f);
}

static HANDLE create_file(LPCSTR lpFileName, DWORD dwDesiredAccess, DWORD dwCreationDisposition)
{
    GdlPath path;
    const char *mode;
    int exists, unwritten, write = (dwDesiredAccess & GENERIC_WRITE) != 0;
    DWORD err = ERROR_SUCCESS;
    GdlFile *f;
    FILE *fp;
    char key[MAX_PATH];
    int keyed;
    unsigned gen = gdl_xapi_saves_generation();

    if (dwCreationDisposition < CREATE_NEW || dwCreationDisposition > TRUNCATE_EXISTING)
        return fail(ERROR_INVALID_PARAMETER);
    if (gdl_store_claims(lpFileName))
        return open_store_file(lpFileName, dwDesiredAccess, dwCreationDisposition);
    keyed = save_read_open(dwCreationDisposition) && save_key(lpFileName, key);
    if (keyed) {
        HANDLE h = save_cache_open(key, dwDesiredAccess, dwCreationDisposition);
        if (h)
            return h;
    }
    if (gdl_xapi_resolve(lpFileName, &path) != 0)
        return INVALID_HANDLE_VALUE;
    if (path.kind == GDL_PATH_IMAGE)
        return open_image_file(&path, dwDesiredAccess, dwCreationDisposition);

    if (gdl_host_is_dir(path.host_path))
        return fail(ERROR_ACCESS_DENIED);
    if (is_save_file(&path))
        recover_save(path.host_path);
    exists = gdl_host_is_file(path.host_path);
    if (path.disc && !exists)
        return fail(dwCreationDisposition == OPEN_EXISTING || dwCreationDisposition == TRUNCATE_EXISTING
                        ? ERROR_FILE_NOT_FOUND
                        : ERROR_ACCESS_DENIED);
    if (path.disc && (write || dwCreationDisposition == CREATE_ALWAYS ||
                      dwCreationDisposition == CREATE_NEW || dwCreationDisposition == TRUNCATE_EXISTING))
        return fail(ERROR_ACCESS_DENIED);
    switch (dwCreationDisposition) {
    case CREATE_NEW:
        if (exists)
            return fail(ERROR_FILE_EXISTS);
        mode = "w+b";
        break;
    case CREATE_ALWAYS:
        mode = "w+b";
        err = exists ? ERROR_ALREADY_EXISTS : ERROR_SUCCESS;
        break;
    case OPEN_EXISTING:
        if (!exists)
            return fail(ERROR_FILE_NOT_FOUND);
        mode = write ? "r+b" : "rb";
        break;
    case OPEN_ALWAYS:
        mode = exists ? (write ? "r+b" : "rb") : "w+b";
        err = exists ? ERROR_ALREADY_EXISTS : ERROR_SUCCESS;
        break;
    default: /* TRUNCATE_EXISTING */
        if (!exists)
            return fail(ERROR_FILE_NOT_FOUND);
        mode = "w+b";
        break;
    }
    /* The game's load opens a save with write access and only reads it,
     * and its load and save menus load every save each frame they are up
     * (XBOX_LoadSaveGameList): a copy made and synced at the open was most
     * of every SD card frame. An open that would change nothing reads the
     * file itself until its first write (WriteFile, save_copy_now). */
    unwritten = write && is_save_file(&path) && mode[0] == 'r';
    if (write && !unwritten)
        gdl_xapi_write_barrier();
    if (unwritten)
        fp = fopen(path.host_path, "rb");
    else if (write && is_save_file(&path))
        fp = open_save_copy(path.host_path, mode, exists);
    else
        fp = fopen(path.host_path, mode);
    if (!fp)
        /* A missing folder on the way; the Xbox says path not found. */
        return fail(ERROR_PATH_NOT_FOUND);
    f = calloc(1, sizeof(*f));
    if (!f) {
        fclose(fp);
        return fail(ERROR_NOT_ENOUGH_MEMORY);
    }
    if (write && is_save_file(&path) && !(f->save_path = dup_str(path.host_path))) {
        fclose(fp);
        free(f);
        return fail(ERROR_NOT_ENOUGH_MEMORY);
    }
    f->magic = FILE_MAGIC;
    f->fp = fp;
    f->can_read = (dwDesiredAccess & GENERIC_READ) != 0;
    f->can_write = write;
    f->save_unwritten = unwritten;
    f->fp_pos = UINT64_MAX;
    if (keyed && exists && is_save_file(&path) && (!write || unwritten))
        save_cache_fill(f, key, path.host_path, gen);
    if (path.disc) {
        int64_t s;
        setvbuf(fp, NULL, _IOFBF, DISC_BUF); /* before any other use of fp */
        s = gdl_host_size(fp);
        f->disc = 1;
        f->disc_size = s < 0 ? 0 : (uint64_t)s;
    }
    SetLastError(err);
    return add_handle(f);
}

static uint64_t file_size(GdlFile *f)
{
    int64_t s;

    if (f->store)
        return gdl_store_size(f->store);
    if (f->image)
        return f->size;
    if (f->disc)
        return f->disc_size;
    if (f->mem)
        return f->mem_size;
    f->fp_pos = UINT64_MAX;
    s = f->fp ? gdl_host_size(f->fp) : -1;
    return s < 0 ? 0 : (uint64_t)s;
}

/* Rollback's write tracker (src/game/netstate_track.c): reads land in the
 * game's memory without a store the tracker sees. The pre-read hook (the
 * write census, GDL_WT_CENSUS; the page protection, netstate_wp.c, where the
 * kernel's write into a read-only page would fail the read) runs before. */
void (*gdl_disc_fread_hook)(void *buf, size_t n);
void (*gdl_disc_fread_pre_hook)(void *buf, size_t n);

BOOL WINAPI ReadFile(HANDLE hFile, LPVOID lpBuffer, DWORD nNumberOfBytesToRead,
                     LPDWORD lpNumberOfBytesRead, LPOVERLAPPED lpOverlapped)
{
    GdlFile *f = find_handle(hFile, 0);
    uint64_t size, n = nNumberOfBytesToRead;
    size_t got;

    if (lpNumberOfBytesRead)
        *lpNumberOfBytesRead = 0;
    if (!f)
        return FALSE;
    if (lpOverlapped || !f->can_read || (!lpBuffer && n)) {
        SetLastError(lpOverlapped ? ERROR_NOT_SUPPORTED : ERROR_ACCESS_DENIED);
        return FALSE;
    }
    if (f->save_bad) {
        SetLastError(ERROR_FILE_CORRUPT);
        return FALSE;
    }
    size = file_size(f);
    if (f->pos >= size)
        return TRUE; /* end of file: success, nothing read */
    if (n > size - f->pos)
        n = size - f->pos;
    if (f->store) {
        if (gdl_disc_fread_pre_hook)
            gdl_disc_fread_pre_hook(lpBuffer, (size_t)n);
        got = gdl_store_read(f->store, f->pos, lpBuffer, (size_t)n);
        if (gdl_disc_fread_hook && got)
            gdl_disc_fread_hook(lpBuffer, got);
    } else if (f->mem) {
        if (gdl_disc_fread_pre_hook)
            gdl_disc_fread_pre_hook(lpBuffer, (size_t)n);
        memcpy(lpBuffer, f->mem + f->pos, (size_t)n);
        if (gdl_disc_fread_hook && n)
            gdl_disc_fread_hook(lpBuffer, (size_t)n);
        got = (size_t)n;
    } else {
        uint64_t t0 = gdl_ls_t0();
        if (!f->fp) { /* a save whose copy couldn't be made or put in place */
            SetLastError(ERROR_ACCESS_DENIED);
            return FALSE;
        }
        if (f->fp_pos != f->base + f->pos && gdl_host_seek(f->fp, (int64_t)(f->base + f->pos)) != 0)
            return FALSE;
        /* The write tracker's hooks, as for gdl_disc_fread (below): the C
         * library may read straight into the game's buffer. */
        if (gdl_disc_fread_pre_hook)
            gdl_disc_fread_pre_hook(lpBuffer, (size_t)n);
        got = fread(lpBuffer, 1, (size_t)n, f->fp);
        if (gdl_disc_fread_hook && got)
            gdl_disc_fread_hook(lpBuffer, got);
        /* A short read leaves the FILE at end of file: seek next time. */
        f->fp_pos = got == n ? f->base + f->pos + got : UINT64_MAX;
        gdl_ls_add(GDL_LS_READ, t0, got);
    }
    gdl_word_holes_written(lpBuffer, got);
    if (got && read_log_on()) {
        read_log_line(f->log_name, f->pos, lpBuffer, got);
        gdl_watch_check("ReadFile");
    }
    f->pos += got;
    if (lpNumberOfBytesRead)
        *lpNumberOfBytesRead = (DWORD)got;
    return TRUE;
}

/* A save's first write: rollback's barrier, then the working copy. The
 * barrier can go back to the frame's start and not return, so the handle
 * holds nothing open across it and is out of the table; the frame run
 * again opens the file again. */
static int save_copy_now(GdlFile *f)
{
    if (f->fp)
        fclose(f->fp);
    f->fp = NULL;
    free(f->mem);
    f->mem = NULL;
    find_handle(f, 1);
    gdl_xapi_write_barrier();
    if (add_handle(f) == INVALID_HANDLE_VALUE) {
        SetLastError(ERROR_NOT_ENOUGH_MEMORY);
        return -1;
    }
    f->save_unwritten = f->save_bad = 0;
    f->fp_pos = UINT64_MAX;
    f->fp = open_save_copy(f->save_path, "r+b", 1);
    if (!f->fp) {
        SetLastError(ERROR_ACCESS_DENIED);
        return -1;
    }
    return 0;
}

BOOL WINAPI WriteFile(HANDLE hFile, LPCVOID lpBuffer, DWORD nNumberOfBytesToWrite,
                      LPDWORD lpNumberOfBytesWritten, LPOVERLAPPED lpOverlapped)
{
    GdlFile *f = find_handle(hFile, 0);
    size_t put;

    if (lpNumberOfBytesWritten)
        *lpNumberOfBytesWritten = 0;
    if (!f)
        return FALSE;
    if (lpOverlapped || !f->can_write || (!lpBuffer && nNumberOfBytesToWrite)) {
        SetLastError(lpOverlapped ? ERROR_NOT_SUPPORTED : ERROR_ACCESS_DENIED);
        return FALSE;
    }
    if (f->store) {
        if (f->store_unwritten) {
            /* As save_copy_now: out of the table across the barrier. */
            find_handle(f, 1);
            gdl_xapi_write_barrier();
            if (add_handle(f) == INVALID_HANDLE_VALUE) {
                SetLastError(ERROR_NOT_ENOUGH_MEMORY);
                return FALSE;
            }
            f->store_unwritten = 0;
        }
        /* The store fills a gap past the end with zeros, as Win32 does. */
        put = nNumberOfBytesToWrite ? gdl_store_write(f->store, f->pos, lpBuffer, nNumberOfBytesToWrite) : 0;
        f->wrote = 1;
        f->pos += put;
        if (lpNumberOfBytesWritten)
            *lpNumberOfBytesWritten = (DWORD)put;
        return put == nNumberOfBytesToWrite;
    }
    if (f->save_unwritten && save_copy_now(f) != 0)
        return FALSE;
    if (!f->fp) {
        SetLastError(ERROR_ACCESS_DENIED);
        return FALSE;
    }
    /* Writing past the end fills the gap with zeros, as Win32 does. */
    {
        uint64_t size = file_size(f);
        if (f->pos > size) {
            static const char zeros[512];
            gdl_host_seek(f->fp, (int64_t)size);
            while (size < f->pos) {
                size_t k = f->pos - size > sizeof(zeros) ? sizeof(zeros) : (size_t)(f->pos - size);
                if (fwrite(zeros, 1, k, f->fp) != k)
                    f->save_failed = 1;
                size += k;
            }
        }
    }
    f->fp_pos = UINT64_MAX;
    if (gdl_host_seek(f->fp, (int64_t)f->pos) != 0) {
        f->save_failed = 1;
        return FALSE;
    }
    put = fwrite(lpBuffer, 1, nNumberOfBytesToWrite, f->fp);
    /* A full disk may only say so when the C library's buffer goes out. */
    if (put != nNumberOfBytesToWrite || fflush(f->fp) != 0)
        f->save_failed = 1;
    f->pos += put;
    if (f->save_path && f->pos == GDL_XSV_SIZE && gdl_save_is_xsv(f->save_path)) {
        if (commit_whole_save(f) != 0) {
            SetLastError(ERROR_DISK_FULL);
            return FALSE;
        }
    } else if (f->save_failed) {
        SetLastError(ERROR_DISK_FULL);
        return FALSE;
    }
    if (lpNumberOfBytesWritten)
        *lpNumberOfBytesWritten = (DWORD)put;
    return TRUE;
}

BOOL WINAPI CloseHandle(HANDLE hObject)
{
    GdlFile *f = find_handle(hObject, 1);

    if (!f)
        return FALSE;
    if (f->store)
        gdl_store_close(f->store, f->wrote);
    else if (f->save_path && !f->save_unwritten && f->fp)
        commit_save(f);
    else if (f->fp)
        fclose(f->fp);
    free(f->mem);
    f->magic = 0;
    free(f->save_path);
    free(f->log_name);
    free(f);
    return TRUE;
}

DWORD WINAPI SetFilePointer(HANDLE hFile, LONG lDistanceToMove, LONG *lpDistanceToMoveHigh,
                            DWORD dwMoveMethod)
{
    GdlFile *f = find_handle(hFile, 0);
    int64_t dist, from, to;

    if (!f)
        return INVALID_SET_FILE_POINTER;
    dist = lpDistanceToMoveHigh
               ? (int64_t)(((uint64_t)(uint32_t)*lpDistanceToMoveHigh << 32) | (uint32_t)lDistanceToMove)
               : (int64_t)lDistanceToMove;
    switch (dwMoveMethod) {
    case FILE_BEGIN:
        from = 0;
        break;
    case FILE_CURRENT:
        from = (int64_t)f->pos;
        break;
    case FILE_END:
        from = (int64_t)file_size(f);
        break;
    default:
        SetLastError(ERROR_INVALID_PARAMETER);
        return INVALID_SET_FILE_POINTER;
    }
    to = from + dist;
    if (to < 0) {
        SetLastError(ERROR_NEGATIVE_SEEK);
        return INVALID_SET_FILE_POINTER;
    }
    f->pos = (uint64_t)to;
    if (lpDistanceToMoveHigh)
        *lpDistanceToMoveHigh = (LONG)(f->pos >> 32);
    SetLastError(ERROR_SUCCESS);
    return (DWORD)f->pos;
}

DWORD WINAPI GetFileSize(HANDLE hFile, LPDWORD lpFileSizeHigh)
{
    GdlFile *f = find_handle(hFile, 0);
    uint64_t size;

    if (!f)
        return INVALID_FILE_SIZE;
    size = file_size(f);
    if (lpFileSizeHigh)
        *lpFileSizeHigh = (DWORD)(size >> 32);
    SetLastError(ERROR_SUCCESS);
    return (DWORD)size;
}

/* A failed gdl_fopen on stderr, for the first few: the game's own error
 * paths often say nothing about the file (sceOpen loops on
 * EmergencyMessageBox; hardware run 19 stopped there with no name). */
static void open_failed(const char *xbox_path, const char *mode, const char *why)
{
    static int logged;

    if (logged < 32) {
        logged++;
        fprintf(stderr, "gdl: fopen(\"%s\", \"%s\") failed: %s\n", xbox_path ? xbox_path : "(null)",
                mode, why);
        fflush(stderr);
    }
}

#ifndef _WIN32
/* A byte more than the copy: glibc ends what is written with a zero, in place
 * of the last byte when there is no room after it. */
static FILE *memory_file(size_t size)
{
    return fmemopen(NULL, size + 1, "w+b");
}
#endif

/* An empty file for a copy of size bytes, gone when it is closed: tmpfile().
 * Android's (bionic before API 34) only tries /data/local/tmp, which an app
 * can't write: there a file in TMPDIR (the app's cache folder,
 * GameActivity.java), removed at once. The Switch's (newlib) only tries
 * /tmp on the SD card: without that folder no file of a disc image opened,
 * and with it the copies may stay there, since newlib deletes them while
 * they are open and doesn't look whether that worked. So there the copy is
 * in memory, and wherever else tmpfile() fails. */
static FILE *temp_file(size_t size)
{
    static int said;
    const char *e = getenv("GDL_TEMP_FILE"); /* 0 (tests): as if tmpfile() failed */
    FILE *tmp = NULL;
#ifdef __ANDROID__
    const char *dir = getenv("TMPDIR");
    char path[1100];
    int fd;
    FILE *f;

    if (dir && *dir) {
        snprintf(path, sizeof path, "%s/gdl-XXXXXX", dir);
        fd = mkstemp(path);
        if (fd >= 0) {
            unlink(path);
            f = fdopen(fd, "w+b");
            if (f)
                return f;
            close(fd);
        }
    }
#endif
#ifdef __SWITCH__
    tmp = memory_file(size);
#endif
    errno = 0;
    if (!tmp && !(e && strcmp(e, "0") == 0))
        tmp = tmpfile();
    if (!tmp && !said++) {
        fprintf(stderr, "gdl: no temporary file: tmpfile() failed (%s)\n", strerror(errno));
        fflush(stderr);
    }
#if !defined(_WIN32) && !defined(__SWITCH__)
    if (!tmp)
        tmp = memory_file(size);
#endif
    (void)size; /* Windows */
    return tmp;
}

/* A game text file (*.ROM) with START named as the Switch's + button
 * (gdl_button_words.h): the whole file, rewritten, in a temporary file.
 * On any failure the original is returned as it is. */
static FILE *switch_words(FILE *f, const char *xbox_path)
{
    static int logged;
    FILE *tmp;
    char *buf;
    long n;
    int changed;

    if (fseek(f, 0, SEEK_END) != 0 || (n = ftell(f)) <= 0 || fseek(f, 0, SEEK_SET) != 0)
        return f;
    buf = (char *)malloc((size_t)n);
    if (!buf)
        return f;
    if (fread(buf, 1, (size_t)n, f) != (size_t)n || (changed = gdl_button_words_text(buf, (size_t)n)) == 0 ||
        !(tmp = temp_file((size_t)n))) {
        free(buf);
        fseek(f, 0, SEEK_SET);
        return f;
    }
    if (fwrite(buf, 1, (size_t)n, tmp) != (size_t)n) {
        free(buf);
        fclose(tmp);
        fseek(f, 0, SEEK_SET);
        return f;
    }
    free(buf);
    fclose(f);
    rewind(tmp);
    if (logged < 8) {
        logged++;
        fprintf(stderr, "gdl: words: START shown as PLUS %d time(s) in %s\n", changed, xbox_path);
    }
    return tmp;
}

/* Disc files the game closed, kept open for its next open of the same
 * file (docs/load-speed.md). The game opens most files two or three times
 * in a row: sceFileSize opens one for its size, StartFileRead opens it,
 * closes it and opens it again. A disc file is read-only, so the next open
 * gets the same FILE back from its start, as a new open would be. Only the
 * closes of fakeps2/fakelib.c (gdl_disc_fclose, src/game/patches.txt) put
 * a file here; every other caller's fclose closes it as before. */
#define KEPT_MAX 16
#define HANDED_MAX 64

typedef struct DiscFile {
    FILE *fp;
    char *host;
    char mode[8];
    uint64_t used;
} DiscFile;

static DiscFile kept[KEPT_MAX];      /* closed by the game, still open */
static DiscFile handed[HANDED_MAX];  /* open disc files the game holds */
static uint64_t kept_tick;
static SDL_SpinLock kept_lock;

/* Under kept_lock. */
static void handed_drop(FILE *fp)
{
    for (int i = 0; i < HANDED_MAX; i++)
        if (handed[i].fp == fp) {
            free(handed[i].host);
            memset(&handed[i], 0, sizeof(handed[i]));
        }
}

/* fp, a disc file at host, is the game's now; host is taken (freed if it
 * can't be noted, so the file just closes as usual later). */
static void handed_add(FILE *fp, char *host, const char *mode)
{
    SDL_AtomicLock(&kept_lock);
    handed_drop(fp);
    for (int i = 0; i < HANDED_MAX; i++)
        if (!handed[i].fp) {
            handed[i].fp = fp;
            handed[i].host = host;
            snprintf(handed[i].mode, sizeof(handed[i].mode), "%s", mode);
            host = NULL;
            break;
        }
    SDL_AtomicUnlock(&kept_lock);
    free(host);
}

/* A kept FILE for host in mode, from its start, or NULL. */
static FILE *kept_take(const char *host, const char *mode)
{
    FILE *fp = NULL;

    SDL_AtomicLock(&kept_lock);
    for (int i = 0; i < KEPT_MAX; i++)
        if (kept[i].fp && strcmp(kept[i].host, host) == 0 && strcmp(kept[i].mode, mode) == 0) {
            fp = kept[i].fp;
            free(kept[i].host);
            memset(&kept[i], 0, sizeof(kept[i]));
            break;
        }
    SDL_AtomicUnlock(&kept_lock);
    if (fp)
        rewind(fp); /* position 0, end-of-file and error cleared */
    return fp;
}

/* The game's fclose of a FILE from gdl_fopen: a disc file is kept for the
 * next open, the least recently kept one closing to make room. */
static int disc_close(FILE *fp)
{
    FILE *evict = NULL;
    int found = 0;

    SDL_AtomicLock(&kept_lock);
    for (int i = 0; i < HANDED_MAX && !found; i++)
        if (handed[i].fp == fp) {
            int slot = 0;
            for (int k = 0; k < KEPT_MAX; k++) {
                if (!kept[k].fp) {
                    slot = k;
                    break;
                }
                if (kept[k].used < kept[slot].used)
                    slot = k;
            }
            if (kept[slot].fp) {
                evict = kept[slot].fp;
                free(kept[slot].host);
            }
            kept[slot] = handed[i];
            kept[slot].used = ++kept_tick;
            memset(&handed[i], 0, sizeof(handed[i]));
            found = 1;
        }
    SDL_AtomicUnlock(&kept_lock);
    if (evict)
        fclose(evict);
    return found ? 0 : fclose(fp);
}

static FILE *open_disc_file(const char *xbox_path, const char *mode, char **disc_host);

/* Rollback (src/game/rollback.c): the game's own file opens, reads, seeks
 * and closes (fakeps2/fakelib.c, through gdl_fopen and the three below) are
 * barriers, as a save's write is. The open FILEs, their positions and the
 * fd table are host state no snapshot holds, while the game's side of a
 * read (a fileinfo's bytes_read, the buffer) is in the snapshots. A level
 * load that serve_io reads 32 KB a frame while play goes on (the world a
 * secret level's timer loads) let a misprediction found at the load's end
 * go back into frames before reads and the close: the replay read on from
 * the wrong offset (a model of garbage: MBSetRomTexture's fault) or read a
 * closed file (fread_s's fail-fast, 0xC0000409). At a barrier every pad up
 * to the frame running is the real one first, so no rollback goes back
 * across a read made. Outside rollback's predicted frames it does
 * nothing. */
static void io_barrier(void)
{
    gdl_xapi_write_barrier();
}

FILE *gdl_fopen(const char *xbox_path, const char *mode)
{
    uint64_t t0;
    char *host = NULL;
    FILE *f, *words;

    io_barrier();
    t0 = gdl_ls_t0();
    f = open_disc_file(xbox_path, mode, &host);

    if (f && !strpbrk(mode, "wa+") && gdl_button_words_is_text_file(xbox_path)) {
        FILE *orig = f;
        word_file_scan(f, f);
        words = gdl_button_words_on() ? switch_words(f, xbox_path) : f;
        if (words != orig) { /* the noted places are the copy's now */
            SDL_AtomicLock(&word_lock);
            for (int i = 0; i < 8; i++)
                if (word_files[i].fp == orig)
                    word_files[i].fp = words;
            SDL_AtomicUnlock(&word_lock);
        }
        if (words != f) {
            /* switch_words closed f: the copy is a file of its own. */
            free(host);
            host = NULL;
            f = words;
        }
    }
    if (f && host) {
        handed_add(f, host, mode);
    } else if (f) {
        /* Not a disc file: a FILE at an address a closed disc file had
         * must close for real. */
        SDL_AtomicLock(&kept_lock);
        handed_drop(f);
        SDL_AtomicUnlock(&kept_lock);
    }
    gdl_ls_add(GDL_LS_OPEN, t0, 0);
    return f;
}

/* fakeps2/fakelib.c's reads, seeks and closes on the files gdl_fopen
 * opened (src/game/patches.txt): the closes keep disc files for their next
 * open, and all three are timed for GDL_LOAD_STATS. Each is rollback's
 * barrier first (io_barrier, above gdl_fopen). */
size_t gdl_disc_fread(void *buf, size_t size, size_t n, FILE *fp)
{
    uint64_t t0;
    long pos0;
    size_t got;

    io_barrier();
    t0 = gdl_ls_t0();
    pos0 = ftell(fp);
    if (gdl_disc_fread_pre_hook)
        gdl_disc_fread_pre_hook(buf, size * n);
    got = fread(buf, size, n, fp);
    /* The game asks for a file's length rounded up to 16 (ml_mem.c's
     * xReadFileSection, do_threaded_io), so its reads end past the end of
     * the file. What fread leaves in those bytes differs: Windows' and
     * glibc's leave the buffer as it was (the last level's bytes), the
     * Switch's newlib writes its own (zeros, or what its buffer held). Zero
     * on every console, so the pool is the same on each (docs/livecopy.md,
     * "Reads past the end of a file"). */
    if (got < n && size && feof(fp)) {
        /* GDL_READ_TAIL_FILL=<byte> (tests): fill with that byte instead, to
         * show whether any game code reads these bytes (a state hash that
         * changes with it would). */
        static int fill = -1;
        if (fill < 0) {
            const char *e = getenv("GDL_READ_TAIL_FILL");
            fill = e && *e ? (int)(strtoul(e, NULL, 0) & 0xFF) : 0;
        }
        memset((unsigned char *)buf + got * size, fill, (n - got) * size);
    }

    if (gdl_disc_fread_hook && got < n && size)
        gdl_disc_fread_hook(buf, n * size);
    else if (gdl_disc_fread_hook && got)
        gdl_disc_fread_hook(buf, got * size);

    gdl_ls_add(GDL_LS_READ, t0, (uint64_t)got * size);
    word_file_read(fp, pos0, buf, n * size);
    if (got && read_log_on()) {
        char name[160] = "?";
        SDL_AtomicLock(&kept_lock);
        for (int i = 0; i < HANDED_MAX; i++)
            if (handed[i].fp == fp && handed[i].host) {
                /* The disc folder differs per machine: its last two parts. */
                const char *h = handed[i].host, *p = h + strlen(h);
                int seps = 0;
                while (p > h && seps < 2)
                    if (*--p == '/' || *p == '\\')
                        seps++;
                if (seps == 2)
                    h = p + 1;
                snprintf(name, sizeof(name), "%s", h);
                break;
            }
        SDL_AtomicUnlock(&kept_lock);
        read_log_line(name, (uint64_t)pos0, buf, got * size);
        gdl_watch_check("fread");
    }
    return got;
}

int gdl_disc_fseek(FILE *fp, long off, int whence)
{
    uint64_t t0;
    int r;

    io_barrier();
    t0 = gdl_ls_t0();
    r = fseek(fp, off, whence);

    gdl_ls_add(GDL_LS_SEEK, t0, 0);
    return r;
}

int gdl_disc_fclose(FILE *fp)
{
    uint64_t t0;
    int r;

    io_barrier();
    t0 = gdl_ls_t0();
    word_file_close(fp);
    r = disc_close(fp);

    gdl_ls_add(GDL_LS_CLOSE, t0, 0);
    return r;
}

/* *disc_host is set (malloc'd) when the FILE is a disc folder's file. */
static FILE *open_disc_file(const char *xbox_path, const char *mode, char **disc_host)
{
    GdlPath path;
    int writes = strpbrk(mode, "wa+") != NULL;

    *disc_host = NULL;
    if (gdl_xapi_resolve(xbox_path, &path) != 0) {
        open_failed(xbox_path, mode, "the path maps to no drive");
        return NULL;
    }
    if (path.disc && writes) {
        open_failed(xbox_path, mode, "a write on the disc");
        return NULL;
    }
    if (path.kind == GDL_PATH_HOST) {
        uint64_t t0 = gdl_ls_t0();
        FILE *f = path.disc ? kept_take(path.host_path, mode) : NULL;
        if (f) {
            gdl_ls_add(GDL_LS_KEPT, t0, 0);
            *disc_host = dup_str(path.host_path);
            return f;
        }
        f = fopen(path.host_path, mode);
        if (!f) {
            /* The reason too: on a Mac, "Operation not permitted" is the
             * privacy setting for Documents, Desktop or Downloads. */
            char why[1200];
            snprintf(why, sizeof why, "%s (%s)", path.host_path, strerror(errno));
            open_failed(xbox_path, mode, why);
            return NULL;
        }
        if (path.disc) {
            /* Unbuffered: the game reads 32 KB at a time or whole files,
             * so each fread is one read of exactly its bytes, and a seek
             * (sceLseek to the end for a size, then back) reads nothing.
             * Through newlib's 1 KB buffer a 32 KB read was 32 SD card
             * reads on the Switch; through a 64 KB one the seeks read a
             * buffer they threw away. */
            setvbuf(f, NULL, _IONBF, 0);
            *disc_host = dup_str(path.host_path);
        }
        return f;
    }
    {
        HANDLE h = CreateFileA(xbox_path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING,
                               FILE_ATTRIBUTE_NORMAL, NULL);
        FILE *tmp;
        char buf[65536];
        DWORD got, want, have = 0;
        int full = 0;

        if (h == INVALID_HANDLE_VALUE) {
            open_failed(xbox_path, mode, "not in the disc image");
            return NULL;
        }
        want = GetFileSize(h, NULL);
        tmp = temp_file(want);
        while (tmp && !full && ReadFile(h, buf, sizeof(buf), &got, NULL) && got) {
            full = fwrite(buf, 1, got, tmp) != got;
            have += got;
        }
        CloseHandle(h);
        if (tmp && fflush(tmp) != 0)
            full = 1;
        /* Never part of a file: the game takes what it gets for all of it.
         * Short when the image is cut off before the file's end, or its
         * drive or card is out. */
        if (!tmp || full || have != want) {
            open_failed(xbox_path, mode, !tmp   ? "no temporary file for it could be made"
                                         : full ? "no room for a temporary copy of it"
                                                : "the disc image ends before it does, or can't be read");
            if (tmp)
                fclose(tmp);
            return NULL;
        }
        rewind(tmp);
        return tmp;
    }
}
