/* Saves bundles (include/gdl_savebundle.h, docs/cross-save.md): the .lus
 * format, the user folder's saves read and written with the C library,
 * backups, and the files a player can pick. No SDL and nothing of the
 * game's, so the launcher builds it too. */
#define _FILE_OFFSET_BITS 64
#include "gdl_savebundle.h"
#include "gdl_xdg_folder.h"

#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <time.h>

#ifdef _WIN32
#include <direct.h>
#include <io.h>
typedef struct _stat64 lus_stat_t;
#define lus_stat _stat64
#else
#include <dirent.h>
#include <fcntl.h>
#include <unistd.h>
typedef struct stat lus_stat_t;
#define lus_stat stat
#endif

#ifdef _WIN32
/* Sleep, without <windows.h>, whose names are the port's own XAPI's. */
__declspec(dllimport) void __stdcall Sleep(unsigned long ms);
#define lus_wait_ms Sleep
#endif

/* ---- little-endian fields, FNV-1a, SHA-1 ---- */

static uint32_t get32(const unsigned char *p)
{
    return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24;
}

static void put32(unsigned char *p, uint32_t v)
{
    p[0] = (unsigned char)v;
    p[1] = (unsigned char)(v >> 8);
    p[2] = (unsigned char)(v >> 16);
    p[3] = (unsigned char)(v >> 24);
}

static uint64_t get64(const unsigned char *p)
{
    return get32(p) | (uint64_t)get32(p + 4) << 32;
}

static void put64(unsigned char *p, uint64_t v)
{
    put32(p, (uint32_t)v);
    put32(p + 4, (uint32_t)(v >> 32));
}

static uint32_t fnv32(const unsigned char *p, size_t n)
{
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < n; i++)
        h = (h ^ p[i]) * 16777619u;
    return h;
}

/* SHA-1 (FIPS 180-4), as the game signs a save (save.c's XCalculateSignature). */
static uint32_t rol(uint32_t x, int n)
{
    return x << n | x >> (32 - n);
}

static void sha1_block(uint32_t h[5], const unsigned char *p)
{
    uint32_t w[80], a = h[0], b = h[1], c = h[2], d = h[3], e = h[4];

    for (int t = 0; t < 16; t++)
        w[t] = (uint32_t)p[4 * t] << 24 | (uint32_t)p[4 * t + 1] << 16 | (uint32_t)p[4 * t + 2] << 8 | p[4 * t + 3];
    for (int t = 16; t < 80; t++)
        w[t] = rol(w[t - 3] ^ w[t - 8] ^ w[t - 14] ^ w[t - 16], 1);
    for (int t = 0; t < 80; t++) {
        uint32_t f, k, tmp;
        if (t < 20) {
            f = (b & c) | (~b & d);
            k = 0x5A827999;
        } else if (t < 40) {
            f = b ^ c ^ d;
            k = 0x6ED9EBA1;
        } else if (t < 60) {
            f = (b & c) | (b & d) | (c & d);
            k = 0x8F1BBCDC;
        } else {
            f = b ^ c ^ d;
            k = 0xCA62C1D6;
        }
        tmp = rol(a, 5) + f + e + k + w[t];
        e = d;
        d = c;
        c = rol(b, 30);
        b = a;
        a = tmp;
    }
    h[0] += a;
    h[1] += b;
    h[2] += c;
    h[3] += d;
    h[4] += e;
}

static void sha1(const unsigned char *data, size_t n, unsigned char out[20])
{
    uint32_t h[5] = {0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476, 0xC3D2E1F0};
    unsigned char last[128];
    size_t full = n / 64 * 64, rest = n - full, pad;
    uint64_t bits = (uint64_t)n * 8;

    for (size_t i = 0; i < full; i += 64)
        sha1_block(h, data + i);
    memset(last, 0, sizeof last);
    memcpy(last, data + full, rest);
    last[rest] = 0x80;
    pad = rest + 9 <= 64 ? 64 : 128;
    for (int i = 0; i < 8; i++)
        last[pad - 1 - i] = (unsigned char)(bits >> (8 * i));
    sha1_block(h, last);
    if (pad == 128)
        sha1_block(h, last + 64);
    for (int i = 0; i < 20; i++)
        out[i] = (unsigned char)(h[i / 4] >> (24 - 8 * (i % 4)));
}

/* ---- the format ---- */

const char *gdl_lus_error(int code)
{
    switch (code) {
    case GDL_LUS_OK: return "fine";
    case GDL_LUS_E_SIZE: return "It isn't a saves file, or it was cut short.";
    case GDL_LUS_E_MAGIC: return "It isn't a saves file.";
    case GDL_LUS_E_VERSION: return "It comes from a newer version of the game. Update this one first.";
    case GDL_LUS_E_CHECK: return "It is damaged: its check doesn't match.";
    case GDL_LUS_E_FIELD: return "It is damaged: a field is out of range.";
    default: return "It is damaged: a character in it isn't whole.";
    }
}

size_t gdl_lus_pack(const GdlLus *b, unsigned char *out)
{
    size_t at = GDL_LUS_FIXED;
    int n = 0;

    memset(out, 0, GDL_LUS_FIXED);
    memcpy(out, "LUSV", 4);
    out[4] = (unsigned char)GDL_LUS_VERSION;
    out[5] = (unsigned char)(GDL_LUS_VERSION >> 8);
    out[7] = (unsigned char)(b->flags & GDL_LUS_FLAG_OPTIONS);
    if (b->flags & GDL_LUS_FLAG_OPTIONS)
        memcpy(out + GDL_LUS_HEAD, b->prefs, GDL_PREFS_SIZE);
    for (int s = 0; s < GDL_CHAR_SLOTS; s++) {
        if (!b->present[s])
            continue;
        put64(out + GDL_LUS_HEAD + GDL_PREFS_SIZE + 8 * s, b->time[s] > 0 ? (uint64_t)b->time[s] : 0);
        gdl_char_pack(out + at, b->body[s], 0, (unsigned)s);
        at += GDL_CHAR_RECORD;
        n++;
    }
    out[6] = (unsigned char)n;
    put32(out + 8, fnv32(out + GDL_LUS_HEAD, at - GDL_LUS_HEAD));
    return at;
}

int gdl_lus_parse(const unsigned char *buf, size_t len, GdlLus *b)
{
    unsigned n, flags;

    if (!buf || len < GDL_LUS_FIXED || len > GDL_LUS_MAX)
        return GDL_LUS_E_SIZE;
    if (memcmp(buf, "LUSV", 4) != 0)
        return GDL_LUS_E_MAGIC;
    if ((unsigned)(buf[4] | buf[5] << 8) != GDL_LUS_VERSION)
        return GDL_LUS_E_VERSION;
    n = buf[6];
    flags = buf[7];
    if (n > GDL_CHAR_SLOTS || len != GDL_LUS_FIXED + (size_t)n * GDL_CHAR_RECORD)
        return GDL_LUS_E_SIZE;
    if (fnv32(buf + GDL_LUS_HEAD, len - GDL_LUS_HEAD) != get32(buf + 8))
        return GDL_LUS_E_CHECK;
    if ((flags & ~GDL_LUS_FLAG_OPTIONS) || get32(buf + 12) != 0)
        return GDL_LUS_E_FIELD;
    memset(b, 0, sizeof *b);
    b->flags = flags;
    if (flags & GDL_LUS_FLAG_OPTIONS) {
        memcpy(b->prefs, buf + GDL_LUS_HEAD, GDL_PREFS_SIZE);
        gdl_prefs_clamp(b->prefs);
    } else {
        for (unsigned i = 0; i < GDL_PREFS_SIZE; i++)
            if (buf[GDL_LUS_HEAD + i])
                return GDL_LUS_E_FIELD;
    }
    for (unsigned i = 0; i < n; i++) {
        const unsigned char *rec = buf + GDL_LUS_FIXED + (size_t)i * GDL_CHAR_RECORD;
        unsigned seat, slot = rec[7];
        /* Unpacked straight into its slot: a slot twice is refused first. */
        if (slot >= GDL_CHAR_SLOTS || b->present[slot] ||
            gdl_char_unpack(rec, GDL_CHAR_RECORD, b->body[slot], &seat, &slot) != 0 || seat != 0)
            return GDL_LUS_E_RECORD;
        b->present[slot] = 1;
    }
    for (int s = 0; s < GDL_CHAR_SLOTS; s++) {
        uint64_t t = get64(buf + GDL_LUS_HEAD + GDL_PREFS_SIZE + 8 * s);
        /* No time for an empty slot, and none past the year 9999. */
        if ((!b->present[s] && t) || t > 253402300799ull)
            return GDL_LUS_E_FIELD;
        b->time[s] = (int64_t)t;
    }
    return GDL_LUS_OK;
}

static int read_file(const char *path, unsigned char *buf, size_t max, size_t *got)
{
    FILE *f = fopen(path, "rb");
    size_t n;

    if (!f)
        return -1;
    n = fread(buf, 1, max, f);
    /* One byte more than max would be: too long. */
    if (n == max && fgetc(f) != EOF)
        n = max + 1;
    fclose(f);
    *got = n;
    return 0;
}

int gdl_lus_load(const char *path, GdlLus *b)
{
    unsigned char *buf = (unsigned char *)malloc(GDL_LUS_MAX);
    size_t n = 0;
    int r;

    if (!buf)
        return GDL_LUS_E_SIZE;
    r = read_file(path, buf, GDL_LUS_MAX, &n) != 0 || n > GDL_LUS_MAX ? GDL_LUS_E_SIZE : gdl_lus_parse(buf, n, b);
    free(buf);
    return r;
}

/* ---- slots for the confirm page ---- */

static const char *const class_names[16] = {"Warrior",  "Valkyrie",  "Wizard", "Archer",  "Dwarf", "Knight",
                                            "Sorceress", "Jester",   "Minotaur", "Falconess", "Jackal", "Tigress",
                                            "Ogre",     "Unicorn",   "Medusa", "Hyena"};

const char *gdl_lus_class_name(int cls)
{
    return cls >= 0 && cls < 16 ? class_names[cls] : "?";
}

void gdl_lus_slot_info(const GdlLus *b, int slot, GdlLusSlotInfo *out)
{
    const unsigned char *s;

    memset(out, 0, sizeof *out);
    out->class_name = "";
    if (slot < 0 || slot >= GDL_CHAR_SLOTS || !b->present[slot])
        return;
    s = b->body[slot];
    out->present = 1;
    gdl_char_name(s, out->name);
    out->cls = (s[8] | s[9] << 8) & 15; /* last_alttype, clamped */
    out->class_name = gdl_lus_class_name(out->cls);
    out->level = gdl_char_level((int32_t)get32(s + 0x10 + out->cls * 0x18)); /* atts[cls].exp */
    out->time = b->time[slot];
}

int gdl_lus_slot_differs(const GdlLus *a, const GdlLus *b, int slot)
{
    if (a->present[slot] != b->present[slot])
        return 1;
    return a->present[slot] && memcmp(a->body[slot], b->body[slot], GDL_CHAR_SIZE) != 0;
}

/* ---- the user folder ---- */

static int is_dir(const char *p)
{
    lus_stat_t st;
    return lus_stat(p, &st) == 0 && (st.st_mode & S_IFMT) == S_IFDIR;
}

static int is_file(const char *p)
{
    lus_stat_t st;
    return lus_stat(p, &st) == 0 && (st.st_mode & S_IFMT) == S_IFREG;
}

static int64_t mtime_of(const char *p)
{
    lus_stat_t st;
    return lus_stat(p, &st) == 0 ? (int64_t)st.st_mtime : 0;
}

static int make_dir(const char *p)
{
#ifdef _WIN32
    if (_mkdir(p) == 0)
#else
    if (mkdir(p, 0755) == 0)
#endif
        return 0;
    return is_dir(p) ? 0 : -1;
}

static int make_dirs(const char *path)
{
    char buf[GDL_LUS_PATH];
    size_t n = strlen(path);

    if (n >= sizeof buf)
        return -1;
    memcpy(buf, path, n + 1);
    for (size_t i = 1; i < n; i++)
        if ((buf[i] == '/' || buf[i] == '\\') && buf[i - 1] != ':') {
            char c = buf[i];
            buf[i] = 0;
            if (!is_dir(buf))
                make_dir(buf);
            buf[i] = c;
        }
    return make_dir(buf);
}

/* Calls fn for each entry of dir; stops when it returns nonzero. */
static void list_dir(const char *dir, int (*fn)(const char *name, void *ctx), void *ctx)
{
#ifdef _WIN32
    char pat[GDL_LUS_PATH + 4];
    struct _finddata_t fd;
    intptr_t h;

    snprintf(pat, sizeof pat, "%s/*", dir);
    if ((h = _findfirst(pat, &fd)) == -1)
        return;
    do {
        if (strcmp(fd.name, ".") && strcmp(fd.name, "..") && fn(fd.name, ctx))
            break;
    } while (_findnext(h, &fd) == 0);
    _findclose(h);
#else
    DIR *d = opendir(dir);
    struct dirent *e;

    if (!d)
        return;
    while ((e = readdir(d)) != NULL)
        if (strcmp(e->d_name, ".") && strcmp(e->d_name, "..") && fn(e->d_name, ctx))
            break;
    closedir(d);
#endif
}

typedef struct CiFind {
    const char *want;
    char found[256];
} CiFind;

static int ci_visit(const char *name, void *ctx)
{
    CiFind *f = (CiFind *)ctx;
    const char *a = name, *b = f->want;

    for (; *a && *b && tolower((unsigned char)*a) == tolower((unsigned char)*b); a++, b++)
        ;
    if (*a || *b || strlen(name) >= sizeof f->found)
        return 0;
    strcpy(f->found, name);
    return 1;
}

/* dir/name, with the entry's own spelling when one matches case-insensitively
 * (as the game's Xbox paths are matched, file.c). */
static void join_ci(char *out, size_t n, const char *dir, const char *name)
{
    CiFind f;

    f.want = name;
    f.found[0] = 0;
    list_dir(dir, ci_visit, &f);
    snprintf(out, n, "%s/%s", dir, f.found[0] ? f.found : name);
}

/* Slot s's folder name: save.c's gdl_save_dir_name of L"<s>". */
static void slot_dir(int s, char out[13])
{
    snprintf(out, 13, "0000000000%02X", '0' + s);
}

static void slot_path(const char *user, int s, char *out, size_t n)
{
    char u[GDL_LUS_PATH], d[13];

    join_ci(u, sizeof u, user, "U");
    slot_dir(s, d);
    join_ci(out, n, u, d);
}

/* ---- one save file: whole or not at all ----
 *
 * A save file is written as <file>.tmp, flushed to the disk, and put in its
 * place by two renames that keep the one before as <file>.bak. Closed or cut
 * off anywhere in that, at least one whole save is there: gdl_save_newest
 * knows where. The file module (file.c), a netplay session's saves (save.c)
 * and the launcher's imports all go through these. */

int gdl_save_is_xsv(const char *path)
{
    static const char want[] = "game.xsv";
    size_t n = strlen(path), k = sizeof want - 1;

    if (n < k || (n > k && path[n - k - 1] != '/' && path[n - k - 1] != '\\'))
        return 0;
    for (size_t i = 0; i < k; i++)
        if (tolower((unsigned char)path[n - k + i]) != want[i])
            return 0;
    return 1;
}

int gdl_save_whole(const unsigned char *xsv, size_t n)
{
    unsigned char sig[20];

    if (n != GDL_XSV_SIZE)
        return 0;
    sha1(xsv + 20, GDL_CHAR_SIZE, sig);
    return memcmp(sig, xsv, 20) == 0;
}

/* path's bytes into xsv, when they are a whole save. */
static int whole_at(const char *path, unsigned char *xsv)
{
    size_t got = 0;

    return read_file(path, xsv, GDL_XSV_SIZE, &got) == 0 && gdl_save_whole(xsv, got);
}

int gdl_save_newest(const char *path, char *from, size_t n, unsigned char *xsv)
{
    const char *slash = strrchr(path, '/');

    snprintf(from, n, "%s", path);
    if (whole_at(from, xsv))
        return GDL_SAVE_FILE;
    /* Missing: cut off between the two renames, so the new one is whole in
     * .tmp. With the file there, a .tmp was never finished or never asked
     * for. */
    snprintf(from, n, "%s.tmp", path);
    if (!is_file(path) && whole_at(from, xsv))
        return GDL_SAVE_TMP;
    snprintf(from, n, "%s.bak", path);
    if (whole_at(from, xsv))
        return GDL_SAVE_BAK;
    /* Up to 0.9.8 a save moved the slot's folder to <folder>.old and made a
     * new one: cut off after that, or out of space, the last save is there. */
    if (slash) {
        snprintf(from, n, "%.*s.old%s", (int)(slash - path), path, slash);
        if (whole_at(from, xsv))
            return GDL_SAVE_OLD;
    }
    from[0] = 0;
    return GDL_SAVE_NONE;
}

/* A rename. On Windows a virus scanner or a backup program may hold a file
 * just written for a moment, and the rename is refused: tried again for up
 * to half a second. */
static int put_name(const char *from, const char *to)
{
#ifdef _WIN32
    for (int i = 0; i < 20; i++) {
        if (rename(from, to) == 0)
            return 0;
        if (errno != EACCES)
            return -1;
        lus_wait_ms(25);
    }
#endif
    return rename(from, to);
}

int gdl_save_flush(FILE *f)
{
    int ok = !ferror(f) && fflush(f) == 0;

    errno = 0;
#ifdef _WIN32
    if (_commit(_fileno(f)) != 0)
#else
    if (fsync(fileno(f)) != 0)
#endif
        /* Some folders (a network share, FUSE) can't flush at all; only a
         * disk that says it couldn't keep the bytes has failed. */
        ok = ok && errno != EIO && errno != ENOSPC
#ifdef EDQUOT
             && errno != EDQUOT
#endif
            ;
    return ok ? 0 : -1;
}

int gdl_save_close(FILE *f)
{
    int ok = gdl_save_flush(f) == 0;

    return fclose(f) == 0 && ok ? 0 : -1;
}

/* The renames in path's folder on the disk, so a power cut right after a
 * save doesn't take it back. */
static void flush_dir(const char *path)
{
#if !defined(_WIN32) && !defined(__SWITCH__)
    char dir[GDL_LUS_PATH + 16];
    const char *slash = strrchr(path, '/');
    int fd;

    if (!slash || (size_t)(slash - path) >= sizeof dir)
        return;
    snprintf(dir, sizeof dir, "%.*s", (int)(slash - path), path);
    if ((fd = open(dir, O_RDONLY)) >= 0) {
        fsync(fd);
        close(fd);
    }
#else
    (void)path;
#endif
}

int gdl_save_commit(const char *tmp, const char *path)
{
    char bak[GDL_LUS_PATH + 24];
    unsigned char *xsv = NULL;
    int keep_bak = 0;

    snprintf(bak, sizeof bak, "%s.bak", path);
    if (is_file(path)) {
        /* A damaged save never takes a whole one's place as the backup. */
        if (gdl_save_is_xsv(path) && (xsv = (unsigned char *)malloc(GDL_XSV_SIZE + 1)) != NULL)
            keep_bak = !whole_at(path, xsv) && whole_at(bak, xsv);
        free(xsv);
        if (keep_bak)
            snprintf(bak, sizeof bak, "%s.damaged", path);
        /* The Switch's SD card and Windows refuse a rename over a file that
         * exists, so each target is removed first. While path is missing
         * between the two renames, tmp and bak are both whole. */
        remove(bak);
        if (put_name(path, bak) != 0) {
            remove(tmp);
            return -1;
        }
    } else {
        bak[0] = 0;
    }
    if (put_name(tmp, path) != 0) {
        /* With neither in place, tmp stays: it is found as the newest. */
        if (!bak[0] || put_name(bak, path) == 0)
            remove(tmp);
        return -1;
    }
    flush_dir(path);
    return 0;
}

int gdl_save_recover(const char *path, char *from, size_t n)
{
    unsigned char *xsv;
    int at = GDL_SAVE_NONE;

    from[0] = 0;
    if (is_file(path))
        return 0;
    if (!gdl_save_is_xsv(path)) {
        snprintf(from, n, "%s.bak", path);
        at = is_file(from) ? GDL_SAVE_BAK : GDL_SAVE_NONE;
    } else if ((xsv = (unsigned char *)malloc(GDL_XSV_SIZE + 1)) != NULL) {
        at = gdl_save_newest(path, from, n, xsv);
        free(xsv);
    }
    /* Moved, not copied: that needs no room on a full disk. */
    return at != GDL_SAVE_NONE && put_name(from, path) == 0;
}

int gdl_save_put(const char *path, const unsigned char *data, size_t n)
{
    char tmp[GDL_LUS_PATH + 24];
    FILE *f;
    int ok;

    /* First, or this .tmp would be written over the only new copy. */
    gdl_save_recover(path, tmp, sizeof tmp);
    snprintf(tmp, sizeof tmp, "%s.tmp", path);
    if (!(f = fopen(tmp, "wb")))
        return -1;
    ok = !n || fwrite(data, 1, n, f) == n;
    if (gdl_save_close(f) != 0 || !ok) {
        remove(tmp);
        return -1;
    }
    return gdl_save_commit(tmp, path);
}

/* Slot s's body as it is on the disk, if it holds a save the game would
 * load (signed, whole): the newest whole one (gdl_save_newest). */
static int read_slot(const char *user, int s, unsigned char *body, int64_t *when)
{
    unsigned char xsv[GDL_XSV_SIZE + 1];
    char dir[GDL_LUS_PATH], path[GDL_LUS_PATH + 16], from[GDL_LUS_PATH + 32];

    slot_path(user, s, dir, sizeof dir);
    if (!is_dir(dir))
        return -1;
    join_ci(path, sizeof path, dir, "Game.xsv");
    if (gdl_save_newest(path, from, sizeof from, xsv) == GDL_SAVE_NONE)
        return -1;
    memcpy(body, xsv + 20, GDL_CHAR_SIZE);
    *when = mtime_of(from);
    return 0;
}

/* Every slot, as it is on the disk or (clamp) within the game's limits. */
static int read_slots(const char *user, GdlLus *b, int clamp)
{
    int n = 0;

    memset(b, 0, sizeof *b);
    for (int s = 0; s < GDL_CHAR_SLOTS; s++)
        if (read_slot(user, s, b->body[s], &b->time[s]) == 0) {
            if (clamp)
                gdl_char_clamp(b->body[s]);
            b->present[s] = 1;
            n++;
        } else {
            memset(b->body[s], 0, GDL_CHAR_SIZE);
            b->time[s] = 0;
        }
    return n;
}

int gdl_lus_read(const char *user, GdlLus *b)
{
    return read_slots(user, b, 1); /* as any record: within the game's limits */
}

static int host_write(void *ctx, const char *user, int slot, const unsigned char *meta, size_t meta_n,
                      const unsigned char *xsv, size_t xsv_n)
{
    char dir[GDL_LUS_PATH], path[GDL_LUS_PATH + 16];

    (void)ctx;
    slot_path(user, slot, dir, sizeof dir);
    if (make_dirs(dir) != 0)
        return -1;
    join_ci(path, sizeof path, dir, "SaveMeta.xbx");
    if (gdl_save_put(path, meta, meta_n) != 0)
        return -1;
    join_ci(path, sizeof path, dir, "Game.xsv");
    return gdl_save_put(path, xsv, xsv_n);
}

typedef struct RmCtx {
    const char *dir;
    int failed;
} RmCtx;

static int rm_visit(const char *name, void *ctx)
{
    RmCtx *r = (RmCtx *)ctx;
    char p[GDL_LUS_PATH + 300];

    snprintf(p, sizeof p, "%s/%s", r->dir, name);
    if (remove(p) != 0)
        r->failed = 1;
    return 0;
}

/* A save folder and its files (it holds no folders). */
static int remove_dir(const char *dir)
{
    RmCtx r = {dir, 0};

    if (!is_dir(dir))
        return 0;
    list_dir(dir, rm_visit, &r);
#ifdef _WIN32
    return _rmdir(dir) == 0 ? 0 : -1;
#else
    return rmdir(dir) == 0 ? 0 : -1;
#endif
}

/* The folder becomes <folder>.removed, replacing the one before, which the
 * game never lists. Not .old: from there a save cut off is taken back. */
int gdl_save_remove_slot(const char *dir)
{
    char to[GDL_LUS_PATH + 16];

    snprintf(to, sizeof to, "%s.old", dir);
    if (remove_dir(to) != 0)
        return -1;
    if (!is_dir(dir))
        return 0;
    snprintf(to, sizeof to, "%s.removed", dir);
    if (remove_dir(to) != 0)
        return -1;
    return put_name(dir, to);
}

static int host_remove(void *ctx, const char *user, int slot)
{
    char dir[GDL_LUS_PATH];

    (void)ctx;
    slot_path(user, slot, dir, sizeof dir);
    return gdl_save_remove_slot(dir);
}

/* ---- bundle files ---- */

int gdl_lus_save_file(const GdlLus *b, const char *path)
{
    unsigned char *buf = (unsigned char *)malloc(GDL_LUS_MAX);
    int r;

    if (!buf)
        return -1;
    /* A file of that name stays as it was when this one can't be written. */
    r = gdl_save_put(path, buf, gdl_lus_pack(b, buf));
    free(buf);
    if (r == 0) {
        char bak[GDL_LUS_PATH + 8];
        snprintf(bak, sizeof bak, "%s.bak", path);
        remove(bak);
    }
    return r;
}

static void stamp(char *out, size_t n)
{
    time_t now = time(NULL);
    struct tm *tm = localtime(&now);

    if (tm)
        strftime(out, n, "%Y%m%d-%H%M%S", tm);
    else
        snprintf(out, n, "%lld", (long long)now);
}

typedef struct Taken {
    char base[96]; /* "<prefix>-<time>" */
    long top;      /* the highest number in use: 1 for the bare name */
} Taken;

static int taken_visit(const char *name, void *ctx)
{
    Taken *t = (Taken *)ctx;
    size_t k = strlen(t->base);
    char *end;
    long v;

    if (strncmp(name, t->base, k) != 0)
        return 0;
    if (strcmp(name + k, ".lus") == 0)
        v = 1;
    else if (name[k] == '-') {
        v = strtol(name + k + 1, &end, 10);
        if (strcmp(end, ".lus") != 0)
            return 0;
    } else
        return 0;
    if (v > t->top)
        t->top = v;
    return 0;
}

static int write_bundle(const GdlLus *b, const char *dir, const char *prefix, char *path, size_t n)
{
    char ts[32], p[GDL_LUS_PATH];
    Taken t;

    if (make_dirs(dir) != 0)
        return -1;
    stamp(ts, sizeof ts);
    /* Two in one second: -2, -3, ... always past the highest in use, so a
       name pruning freed is never taken again: it would sort as the oldest. */
    snprintf(t.base, sizeof t.base, "%s-%s", prefix, ts);
    t.top = 0;
    list_dir(dir, taken_visit, &t);
    if (t.top == 0)
        snprintf(p, sizeof p, "%s/%s.lus", dir, t.base);
    else
        snprintf(p, sizeof p, "%s/%s-%ld.lus", dir, t.base, t.top + 1);
    if (gdl_lus_save_file(b, p) != 0)
        return -1;
    if (path)
        snprintf(path, n, "%s", p);
    return 0;
}

int gdl_lus_write_saves(const char *user, const char *dir, const char *prefix, char *path, size_t n)
{
    GdlLus *b = (GdlLus *)malloc(sizeof *b);
    int r;

    if (!b)
        return -1;
    gdl_lus_read(user, b);
    r = write_bundle(b, dir, prefix, path, n);
    free(b);
    return r;
}

void gdl_lus_backup_dir(const char *user, char *out, size_t n)
{
    snprintf(out, n, "%s/backups", user);
}

static unsigned long hash_of(const GdlLus *b, int cut_098)
{
    uint32_t h = 2166136261u;
    int any = 0;

    for (int s = 0; s < GDL_CHAR_SLOTS; s++) {
        h = (h ^ (uint32_t)(b->present[s] ? 1 : 0)) * 16777619u;
        if (b->present[s]) {
            unsigned char body[GDL_CHAR_SIZE];
            memcpy(body, b->body[s], sizeof body);
            if (cut_098)
                gdl_char_cut_098(body);
            any = 1;
            for (size_t i = 0; i < GDL_CHAR_SIZE; i++)
                h = (h ^ body[i]) * 16777619u;
        }
    }
    if (!any)
        return 0;
    return h ? (unsigned long)h : 1ul;
}

unsigned long gdl_lus_hash(const GdlLus *b)
{
    return hash_of(b, 0);
}

unsigned long gdl_lus_hash_098(const GdlLus *b)
{
    return hash_of(b, 1);
}

typedef struct Names {
    int n, cap;
    char (*v)[256];
    const char *prefix;
} Names;

static int has_suffix(const char *s, const char *suf)
{
    size_t a = strlen(s), b = strlen(suf);
    if (a < b)
        return 0;
    for (size_t i = 0; i < b; i++)
        if (tolower((unsigned char)s[a - b + i]) != suf[i])
            return 0;
    return 1;
}

static int names_visit(const char *name, void *ctx)
{
    Names *l = (Names *)ctx;

    if (strncmp(name, l->prefix, strlen(l->prefix)) != 0 || !has_suffix(name, ".lus") || strlen(name) >= 256)
        return 0;
    if (l->n == l->cap) {
        int cap = l->cap ? l->cap * 2 : 32;
        char(*v)[256] = (char(*)[256])realloc(l->v, (size_t)cap * 256);
        if (!v)
            return 1;
        l->v = v;
        l->cap = cap;
    }
    strcpy(l->v[l->n++], name);
    return 0;
}

/* A backup's name in order: its time, then the -2, -3, ... of a second
 * file in the same second ("saves-20261210-180501-12.lus"). */
static void stamp_key(const char *name, char *stamp, size_t n, long *seq)
{
    const char *dot = strrchr(name, '.'), *dash;
    size_t len = dot ? (size_t)(dot - name) : strlen(name);

    *seq = 0;
    snprintf(stamp, n, "%.*s", (int)len, name);
    /* "saves-" and the time hold two dashes; a third starts the number. */
    dash = strrchr(stamp, '-');
    if (dash && dash > strchr(stamp, '-') && strchr(strchr(stamp, '-') + 1, '-') < dash) {
        *seq = strtol(dash + 1, NULL, 10);
        stamp[dash - stamp] = 0;
    }
}

static int stamp_cmp(const void *a, const void *b)
{
    char x[256], y[256];
    long sx, sy;
    int c;

    stamp_key((const char *)a, x, sizeof x, &sx);
    stamp_key((const char *)b, y, sizeof y, &sy);
    c = strcmp(x, y);
    return c ? c : sx < sy ? -1 : sx > sy;
}

/* just: the path of the one written now, which always stays. With the
 * clock set back its name sorts before the others'. */
static int prune(const char *dir, int keep, const char *just)
{
    Names l = {0, 0, NULL, "saves-"};
    int removed = 0, over;

    list_dir(dir, names_visit, &l);
    if (l.n)
        qsort(l.v, (size_t)l.n, 256, stamp_cmp);
    over = l.n - keep;
    for (int i = 0; i < l.n && over > 0; i++) {
        char p[GDL_LUS_PATH + 300];
        snprintf(p, sizeof p, "%s/%s", dir, l.v[i]);
        if (just && strcmp(p, just) == 0)
            continue;
        over--;
        if (remove(p) == 0)
            removed++;
    }
    free(l.v);
    return removed;
}

int gdl_lus_prune(const char *dir, int keep)
{
    return prune(dir, keep, NULL);
}

/* b as a new file in <user>/backups, the oldest ones pruned; or the path
 * of the newest there when it already holds the same saves, so an import
 * tried again and again never pushes the older backups out. */
static int keep_backup(const char *user, const GdlLus *b, char *path, size_t n)
{
    char dir[GDL_LUS_PATH], p[GDL_LUS_PATH + 300];
    Names l = {0, 0, NULL, "saves-"};
    GdlLus *last;
    int same = 0;

    gdl_lus_backup_dir(user, dir, sizeof dir);
    list_dir(dir, names_visit, &l);
    if (l.n && (last = (GdlLus *)malloc(sizeof *last)) != NULL) {
        qsort(l.v, (size_t)l.n, 256, stamp_cmp);
        snprintf(p, sizeof p, "%s/%s", dir, l.v[l.n - 1]);
        same = gdl_lus_load(p, last) == GDL_LUS_OK;
        for (int s = 0; same && s < GDL_CHAR_SLOTS; s++) {
            unsigned char mine[GDL_CHAR_SIZE];
            same = last->present[s] == b->present[s];
            if (!same || !b->present[s])
                continue;
            memcpy(mine, b->body[s], sizeof mine);
            gdl_char_clamp(mine); /* as the file's were */
            same = memcmp(mine, last->body[s], sizeof mine) == 0;
        }
        free(last);
    }
    free(l.v);
    if (same) {
        if (path)
            snprintf(path, n, "%s", p);
        return 0;
    }
    if (write_bundle(b, dir, "saves", p, sizeof p) != 0)
        return -1;
    prune(dir, GDL_LUS_KEEP, p);
    if (path)
        snprintf(path, n, "%s", p);
    return 0;
}

int gdl_lus_backup(const char *user, const GdlLus *b, char *path, size_t n)
{
    return keep_backup(user, b, path, n);
}

/* ---- import ---- */

static void meta_for(const unsigned char *body, unsigned char *meta, size_t *n)
{
    char name[9], text[32];
    size_t k = 0;

    gdl_char_name(body, name);
    snprintf(text, sizeof text, "Name=%s\r\n", name);
    meta[k++] = 0xFF; /* the byte order mark, as the game's */
    meta[k++] = 0xFE;
    for (size_t i = 0; text[i]; i++) {
        meta[k++] = (unsigned char)text[i];
        meta[k++] = 0;
    }
    *n = k;
}

/* The slots (bits) made b's; the first failure's slot, or -1 when all went. */
static int put_slots(const char *user, const GdlLus *b, unsigned slots, const GdlSaveIo *io)
{
    static const GdlSaveIo host = {NULL, NULL, host_write, host_remove};
    unsigned char xsv[GDL_XSV_SIZE], meta[64];
    size_t meta_n;
    int bad = -1;

    for (int s = 0; s < GDL_CHAR_SLOTS; s++) {
        int r;
        if (!(slots >> s & 1))
            continue;
        if (b->present[s]) {
            sha1(b->body[s], GDL_CHAR_SIZE, xsv);
            memcpy(xsv + 20, b->body[s], GDL_CHAR_SIZE);
            meta_for(b->body[s], meta, &meta_n);
            r = io && io->write ? io->write(io->ctx, user, s, meta, meta_n, xsv, sizeof xsv)
                                : host.write(NULL, user, s, meta, meta_n, xsv, sizeof xsv);
        } else {
            r = io && io->remove ? io->remove(io->ctx, user, s) : host.remove(NULL, user, s);
        }
        if (r != 0 && bad < 0)
            bad = s;
    }
    return bad;
}

/* Whether the disk takes what an import writes: a file of that size,
 * written, flushed and removed. A full disk then says so before the first
 * slot changes. */
static int room_for(const char *user, unsigned slots)
{
    static const unsigned char zeros[4096];
    char p[GDL_LUS_PATH + 32];
    size_t left = 0;
    int ok = 1;
    FILE *f;

    for (int s = 0; s < GDL_CHAR_SLOTS; s++)
        if (slots >> s & 1)
            left += 4 * sizeof zeros; /* both files and the folder, in whole blocks */
    if (!left)
        return 1;
    snprintf(p, sizeof p, "%s/import.tmp", user);
    if (!(f = fopen(p, "wb")))
        return 0;
    for (; left && ok; left -= sizeof zeros)
        ok = fwrite(zeros, 1, sizeof zeros, f) == sizeof zeros;
    ok = gdl_save_close(f) == 0 && ok;
    remove(p);
    return ok;
}

/* The slot's folder is there, but its Game.xsv isn't a whole save: what was
 * read of the slot, if anything, came from another copy. It is written
 * again even when that copy holds the same character. */
static int slot_damaged(const char *user, int s)
{
    unsigned char xsv[GDL_XSV_SIZE + 1];
    char dir[GDL_LUS_PATH], path[GDL_LUS_PATH + 16];

    slot_path(user, s, dir, sizeof dir);
    if (!is_dir(dir))
        return 0;
    join_ci(path, sizeof path, dir, "Game.xsv");
    return !whole_at(path, xsv);
}

int gdl_lus_apply(const char *user, const GdlLus *b, const GdlSaveIo *io, char *backup, size_t backup_n, char *err,
                  size_t err_n)
{
    unsigned change = 0;
    GdlLus *old;
    int bad;

    if (backup && backup_n)
        backup[0] = 0;
    if (io && io->busy && io->busy(io->ctx)) {
        snprintf(err, err_n, "Saves can't change during an online or LAN game.");
        return -1;
    }
    if (!(old = (GdlLus *)malloc(sizeof *old))) {
        snprintf(err, err_n, "Out of memory: nothing was changed.");
        return -1;
    }
    /* As they are on the disk, so putting them back changes nothing. */
    read_slots(user, old, 0);
    /* Only the slots that differ are written: the rest can't go wrong. */
    for (int s = 0; s < GDL_CHAR_SLOTS; s++)
        if (gdl_lus_slot_differs(old, b, s) || slot_damaged(user, s))
            change |= 1u << s;
    if (keep_backup(user, old, backup, backup ? backup_n : 0) != 0) {
        snprintf(err, err_n, "Your saves couldn't be backed up first, so nothing was changed. Is the storage full?");
        free(old);
        return -1;
    }
    if (!room_for(user, change)) {
        snprintf(err, err_n, "The storage is full, so nothing was changed. Free some space, then try again.");
        free(old);
        return -1;
    }
    bad = put_slots(user, b, change, io);
    if (bad >= 0) {
        /* Back as they were: the backup holds them. */
        int again = put_slots(user, old, change, io);
        snprintf(err, err_n,
                 again < 0 ? "Slot %d couldn't be written, so your saves were put back as they were."
                           : "Slot %d couldn't be written, and your old saves couldn't all be put back. Free some "
                             "space, then use Restore a backup.",
                 bad + 1);
        free(old);
        return -1;
    }
    free(old);
    return 0;
}

/* ---- files to pick ---- */

typedef struct Found {
    const char *dir;
    GdlLusFile *out;
    int n, max;
} Found;

static int found_visit(const char *name, void *ctx)
{
    Found *f = (Found *)ctx;
    GdlLusFile *e;

    if (!has_suffix(name, ".lus") || f->n >= f->max)
        return 0;
    e = &f->out[f->n];
    snprintf(e->path, sizeof e->path, "%s/%s", f->dir, name);
    if (!is_file(e->path))
        return 0;
    e->name = strrchr(e->path, '/') + 1;
    e->time = mtime_of(e->path);
    f->n++;
    return 0;
}

static int newest_first(const void *a, const void *b)
{
    const GdlLusFile *x = (const GdlLusFile *)a, *y = (const GdlLusFile *)b;
    if (x->time != y->time)
        return x->time < y->time ? 1 : -1;
    return stamp_cmp(y->name, x->name);
}

int gdl_lus_list(const char *const *dirs, GdlLusFile *out, int max)
{
    Found f = {NULL, out, 0, max};

    for (; dirs && *dirs; dirs++) {
        if (!**dirs || !is_dir(*dirs))
            continue;
        f.dir = *dirs;
        list_dir(*dirs, found_visit, &f);
    }
    qsort(out, (size_t)f.n, sizeof *out, newest_first);
    /* The sort moved the paths: names point into their own again. */
    for (int i = 0; i < f.n; i++)
        out[i].name = strrchr(out[i].path, '/') + 1;
    return f.n;
}

const char *gdl_lus_downloads(void)
{
#if defined(__SWITCH__) || defined(__ANDROID__)
    return "";
#else
    static char d[GDL_LUS_PATH];
#ifdef _WIN32
    const char *home = getenv("USERPROFILE");
#else
    const char *home = getenv("HOME");
#endif
    if (!home || !*home)
        return "";
    if (!gdl_xdg_folder(home, "Downloads", d, sizeof d))
        snprintf(d, sizeof d, "%s/Downloads", home);
    for (char *p = d; *p; p++)
        if (*p == '\\')
            *p = '/';
    return is_dir(d) ? d : "";
#endif
}

void gdl_lus_time_text(int64_t t, char *out, size_t n)
{
    time_t tt = (time_t)t;
    struct tm *tm = t > 0 ? localtime(&tt) : NULL;

    if (!tm || !strftime(out, n, "%Y-%m-%d %H:%M", tm))
        snprintf(out, n, "unknown");
}
