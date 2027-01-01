/* Picking the player's game files (gdl_disc_pick.h). */
#define _FILE_OFFSET_BITS 64
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <io.h>
#endif
#include "gdl_disc_pick.h"
#include "gdl_disc_find.h"
#include "gdl_xdg_folder.h"
#include "../xdk/xapi/xapi_internal.h"

#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#ifndef _WIN32
#include <dirent.h>
#endif

#ifdef _WIN32
#define SEP "\\"
#define IS_SEP(c) ((c) == '/' || (c) == '\\')
typedef struct _stat64 PickStat;
#define pick_stat _stat64
#else
#define SEP "/"
#define IS_SEP(c) ((c) == '/')
typedef struct stat PickStat;
#define pick_stat stat
#endif

/* The game's title id in an XBE's certificate (Midway's 14th). */
#define TITLE_ID 0x4D57000Eu
#define REGION_NA 1u

static uint32_t rd32(const uint8_t *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

int gdl_disc_is_folder(const char *path)
{
    PickStat s;
    char p[1100];
    size_t n;

    /* Windows' stat takes no trailing separator but a drive's. */
    snprintf(p, sizeof p, "%s", path);
    n = strlen(p);
    while (n > 1 && IS_SEP(p[n - 1]) && p[n - 2] != ':')
        p[--n] = 0;
    return pick_stat(p, &s) == 0 && (s.st_mode & S_IFMT) == S_IFDIR;
}

void gdl_disc_join(char *out, size_t n, const char *dir, const char *name)
{
    size_t len = strlen(dir);

    snprintf(out, n, "%s%s%s", dir, len && IS_SEP(dir[len - 1]) ? "" : SEP, name);
}

int gdl_disc_parent(char *path)
{
    size_t n = strlen(path), root = 1;
    const char *colon = path;

    /* "C:\", "sdmc:/" and "/" are tops. A colon after a separator is part
     * of a name (Linux, a Mac). */
    while (*colon && *colon != ':' && !IS_SEP(*colon))
        colon++;
    if (*colon == ':')
        root = (size_t)(colon - path) + 2;
    while (n > root && IS_SEP(path[n - 1]))
        n--;
    if (n <= root)
        return 0;
    while (n > root && !IS_SEP(path[n - 1]))
        n--;
    while (n > root && IS_SEP(path[n - 1]))
        n--;
    path[n] = 0;
    return 1;
}

/* An XBE's first bytes: its certificate's title and region. */
static int header_check(const uint8_t *h, size_t n)
{
    uint32_t cert;

    if (n < 0x178 || memcmp(h, "XBEH", 4) != 0)
        return GDL_DISC_NOT_XBOX;
    cert = rd32(h + 0x118) - rd32(h + 0x104);
    if (cert > n || n - cert < 0xA4)
        return GDL_DISC_NOT_XBOX;
    if (rd32(h + cert + 8) != TITLE_ID)
        return GDL_DISC_OTHER_GAME;
    return rd32(h + cert + 0xA0) & REGION_NA ? GDL_DISC_OK : GDL_DISC_NOT_US;
}

/* 1 when the image ends before its last file does. Its folders are read for
 * that; the launcher asks every second, so the image found whole last is
 * known by its size and time. */
static int cut_short(GdlXiso *iso, const char *path)
{
    static struct {
        char path[1024];
        int64_t size, time;
    } whole;
    PickStat s;
    int known = strlen(path) < sizeof whole.path && pick_stat(path, &s) == 0;

    if (known && strcmp(whole.path, path) == 0 && whole.size == (int64_t)s.st_size &&
        whole.time == (int64_t)s.st_mtime)
        return 0;
    if (gdl_xiso_whole(iso) == GDL_XISO_CUT)
        return 1;
    if (known) {
        snprintf(whole.path, sizeof whole.path, "%s", path);
        whole.size = (int64_t)s.st_size;
        whole.time = (int64_t)s.st_mtime;
    }
    return 0;
}

int gdl_disc_check(const char *path)
{
    uint8_t h[4096];
    size_t n;
    int r, cut = 0;

    if (!path || !*path)
        return GDL_DISC_GONE;
    if (gdl_disc_is_folder(path)) {
        char xbe[1200];
        FILE *f;
        if (!gdl_find_ci(xbe, sizeof xbe, path, "default.xbe") || !(f = fopen(xbe, "rb")))
            return GDL_DISC_NOT_XBOX;
        n = fread(h, 1, sizeof h, f);
        fclose(f);
    } else {
        GdlXiso iso;
        GdlXisoEntry e;
        FILE *f = gdl_xiso_fopen(path);
        if (!f)
            return GDL_DISC_GONE;
        fclose(f);
        if (gdl_xiso_open(&iso, path) != 0)
            return GDL_DISC_NOT_XBOX;
        n = 0;
        if (gdl_xiso_lookup(&iso, "default.xbe", &e) == 0 && !(e.attributes & GDL_XISO_ATTR_DIRECTORY)) {
            n = e.size < sizeof h ? e.size : sizeof h;
            if (gdl_xiso_read(&iso, &e, 0, h, n) != 0)
                n = 0;
        }
        /* Another game stays that; a default.xbe that can't be read may be
         * past where the copy stopped. */
        r = header_check(h, n);
        cut = (r == GDL_DISC_OK || r == GDL_DISC_NOT_XBOX) && cut_short(&iso, path);
        gdl_xiso_close(&iso);
    }
    return cut ? GDL_DISC_CUT : header_check(h, n);
}

const char *gdl_disc_check_text(int r)
{
    switch (r) {
    case GDL_DISC_OK: return "";
    case GDL_DISC_GONE: return "It can't be opened. Was it moved, or is its drive or card out?";
    case GDL_DISC_OTHER_GAME: return "It's an Xbox disc, but of another game, not Gauntlet Dark Legacy.";
    case GDL_DISC_NOT_US: return "It isn't the US Xbox release, the only one that works.";
    case GDL_DISC_CUT:
        return "It's cut short: the end of it is missing. Copy it again, all of it. A FAT32 card or stick can't hold a "
               "file of 4 GB or more: use exFAT.";
    default:
        return "It isn't an Xbox disc image with the game on it, or it's damaged. Use a full image of your own disc: "
               "an .iso, not a .cso, .chd or archive.";
    }
}

int gdl_disc_image_name(const char *name)
{
    size_t n = strlen(name);

    return (n > 4 && SDL_strcasecmp(name + n - 4, ".iso") == 0) ||
           (n > 5 && SDL_strcasecmp(name + n - 5, ".xiso") == 0);
}

/* ---- folders ---- */

typedef struct Walk {
    GdlDiscEntry *out;
    int n, max;
    int left; /* full: the entries before this one may still be folders */
} Walk;

static void walk_add(Walk *w, const char *name, int is_dir, int64_t size)
{
    GdlDiscEntry *e;

    /* Hidden, "." and "..", and the Mac's "._" copies of names. */
    if (name[0] == '.' || name[0] == '$' || strlen(name) >= sizeof e->name)
        return;
    if (!is_dir && !gdl_disc_image_name(name))
        return;
    if (w->n < w->max) {
        e = &w->out[w->n++];
        w->left = w->n;
    } else {
        /* Full: an image, what the player is after, takes a folder's place. */
        while (!is_dir && w->left > 0 && !w->out[w->left - 1].is_dir)
            w->left--;
        if (is_dir || w->left <= 0)
            return;
        e = &w->out[--w->left];
    }
    snprintf(e->name, sizeof e->name, "%s", name);
    e->is_dir = is_dir;
    e->size = size;
}

static int by_name(const void *a, const void *b)
{
    const GdlDiscEntry *x = (const GdlDiscEntry *)a, *y = (const GdlDiscEntry *)b;
    int c;

    if (x->is_dir != y->is_dir)
        return y->is_dir - x->is_dir;
    c = SDL_strcasecmp(x->name, y->name);
    return c ? c : strcmp(x->name, y->name);
}

int gdl_disc_list(const char *dir, GdlDiscEntry *out, int max)
{
    Walk w = {out, 0, max, 0};
    char path[1400];
#ifdef _WIN32
    struct __finddata64_t fd;
    intptr_t h;

    gdl_disc_join(path, sizeof path, dir, "*");
    h = _findfirst64(path, &fd);
    if (h == -1)
        return gdl_disc_is_folder(dir) ? 0 : -1;
    do {
        if (!(fd.attrib & (_A_HIDDEN | _A_SYSTEM)))
            walk_add(&w, fd.name, (fd.attrib & _A_SUBDIR) != 0, fd.size);
    } while (_findnext64(h, &fd) == 0);
    _findclose(h);
#else
    DIR *d = opendir(dir);
    struct dirent *e;

    if (!d)
        return -1;
    while ((e = readdir(d)) != NULL) {
        PickStat s;
        if (e->d_name[0] == '.')
            continue;
#ifdef DT_REG
        /* No stat for a file that isn't an image: slow on an SD card. */
        if (e->d_type == DT_REG && !gdl_disc_image_name(e->d_name))
            continue;
#endif
        gdl_disc_join(path, sizeof path, dir, e->d_name);
        if (pick_stat(path, &s) == 0)
            walk_add(&w, e->d_name, S_ISDIR(s.st_mode), (int64_t)s.st_size);
    }
    closedir(d);
#endif
    if (w.n > 1)
        qsort(out, (size_t)w.n, sizeof *out, by_name);
    return w.n;
}

int gdl_disc_image_in(const char *dir, char *out, size_t n)
{
    GdlDiscEntry *e;
    int i, k, found = 0;

    if (gdl_find_ci(out, n, dir, "gdl.iso") && gdl_disc_check(out) == GDL_DISC_OK)
        return 1;
    if (!(e = (GdlDiscEntry *)malloc(GDL_DISC_LIST_MAX * sizeof *e)))
        return 0;
    k = gdl_disc_list(dir, e, GDL_DISC_LIST_MAX);
    for (i = 0; i < k && !found; i++)
        if (!e[i].is_dir) {
            gdl_disc_join(out, n, dir, e[i].name);
            found = gdl_disc_check(out) == GDL_DISC_OK;
        }
    free(e);
    if (!found)
        out[0] = 0;
    return found;
}

int gdl_disc_locate(const char *base, const char *picked, char *out, size_t n)
{
    char none[1200];

    if (picked && *picked && gdl_disc_check(picked) == GDL_DISC_OK) {
        snprintf(out, n, "%s", picked);
        return gdl_disc_is_folder(picked) ? 1 : 2;
    }
    if (gdl_disc_probe(base, out, n, none, sizeof none) == 1)
        return 1;
    return gdl_disc_image_in(base, out, n) ? 2 : 0;
}

/* ---- where to look ---- */

static int add_place(GdlDiscPlace *out, int n, int max, const char *label, const char *path)
{
    int i;

    if (n >= max || !*path)
        return n;
    for (i = 0; i < n; i++)
        if (strcmp(out[i].path, path) == 0)
            return n;
    snprintf(out[n].label, sizeof out[n].label, "%s", label);
    snprintf(out[n].path, sizeof out[n].path, "%s", path);
    return n + 1;
}

#ifndef __SWITCH__
static int place(GdlDiscPlace *out, int n, int max, const char *label, const char *path)
{
    return gdl_disc_is_folder(path) ? add_place(out, n, max, label, path) : n;
}

/* A folder of the player's home, or "". */
static const char *home_dir(const char *leaf, char *out, size_t n)
{
#ifdef _WIN32
    const char *home = getenv("USERPROFILE");
#else
    const char *home = getenv("HOME");
#endif
    out[0] = 0;
    if (home && *home) {
        if (*leaf && gdl_xdg_folder(home, leaf, out, n))
            ; /* named in the player's language */
        else if (*leaf)
            gdl_disc_join(out, n, home, leaf);
        else
            snprintf(out, n, "%s", home);
    }
    return out;
}

#ifdef __APPLE__
/* Each folder of dir as a place: a mounted drive. */
static int mounts(GdlDiscPlace *out, int n, int max, const char *dir)
{
    GdlDiscEntry e[32];
    int i, k = gdl_disc_list(dir, e, 32);

    for (i = 0; i < k; i++) {
        char p[1024];
        if (!e[i].is_dir)
            continue;
        gdl_disc_join(p, sizeof p, dir, e[i].name);
        n = place(out, n, max, e[i].name, p);
    }
    return n;
}
#elif !defined(_WIN32)
/* The table has a space, tab, line break or backslash in a name as \040. */
static void unescape(char *s)
{
    char *d = s;

    for (; *s; s++) {
        if (s[0] == '\\' && s[1] >= '0' && s[1] <= '3' && s[2] >= '0' && s[2] <= '7' && s[3] >= '0' && s[3] <= '7') {
            *d++ = (char)((s[1] - '0') << 6 | (s[2] - '0') << 3 | (s[3] - '0'));
            s += 3;
        } else {
            *d++ = *s;
        }
    }
    *d = 0;
}

int gdl_disc_mounts(const char *table, const char *prefix, GdlDiscPlace *out, int n, int max)
{
    static const char *const under[] = {"/run/media/", "/media/", "/mnt/"};
    /* A share that's away holds the page up, some for good; "This computer"
     * still leads to one. */
    static const char *const network[] = {"nfs", "cifs", "smb", "fuse.sshfs", "fuse.rclone", "autofs"};
    char line[4400];
    FILE *f = fopen(table, "r");

    while (f && fgets(line, sizeof line, f)) {
        /* "<device> <folder> <type> <options> 0 0" */
        char *dir = strchr(line, ' '), *type = dir ? strchr(dir + 1, ' ') : NULL;
        const char *p, *leaf;
        int i, ours;

        if (!type)
            continue;
        *type++ = 0;
        unescape(++dir);
        if (strncmp(dir, prefix, strlen(prefix)) != 0 || strlen(dir) >= sizeof out->path)
            continue;
        p = dir + strlen(prefix);
        ours = strcmp(p, "/mnt") == 0;
        for (i = 0; i < 3; i++)
            ours |= strncmp(p, under[i], strlen(under[i])) == 0;
        for (i = 0; i < 6; i++)
            ours &= strncmp(type, network[i], strlen(network[i])) != 0;
        leaf = strrchr(dir, '/');
        if (ours && leaf && leaf[1] != '.')
            n = place(out, n, max, leaf + 1, dir);
    }
    if (f)
        fclose(f);
    return n;
}
#endif
#endif

int gdl_disc_places(const char *base, GdlDiscPlace *out, int max)
{
    int n = 0;

#ifdef __SWITCH__
    /* Both are always there, so neither is looked for first: without the
     * card on the list, no other folder on it could be reached. */
    n = add_place(out, n, max, "The game's folder", base);
    n = add_place(out, n, max, "SD card", "sdmc:/");
#else
    char p[1024];

    n = place(out, n, max, "The game's folder", base);
    n = place(out, n, max, "Downloads", home_dir("Downloads", p, sizeof p));
    n = place(out, n, max, "Desktop", home_dir("Desktop", p, sizeof p));
    n = place(out, n, max, "Documents", home_dir("Documents", p, sizeof p));
    n = place(out, n, max, "Home folder", home_dir("", p, sizeof p));
#ifdef _WIN32
    {
        DWORD drives = GetLogicalDrives();
        int i;
        for (i = 2; i < 26; i++) { /* not the floppies' A and B */
            char root[4] = {(char)('A' + i), ':', '\\', 0}, label[32];
            UINT type;
            if (!(drives >> i & 1))
                continue;
            type = GetDriveTypeA(root);
            /* A network drive that's away holds the page up for seconds. */
            if (type == DRIVE_CDROM || type == DRIVE_REMOTE || type == DRIVE_NO_ROOT_DIR)
                continue;
            snprintf(label, sizeof label, "Drive %c:", 'A' + i);
            n = place(out, n, max, label, root);
        }
    }
#elif defined(__APPLE__)
    n = mounts(out, n, max, "/Volumes");
#else
    /* A place is kept for the last, which leads to everything. */
    n = gdl_disc_mounts("/proc/self/mounts", "", out, n, max - 1);
    n = place(out, n, max, "This computer", "/");
#endif
#endif
    return n;
}

typedef struct Search {
    char (*out)[1024];
    int n, max;
    Uint32 until;
} Search;

static void search_dir(Search *s, const char *dir, int depth)
{
    GdlDiscEntry *e = (GdlDiscEntry *)malloc(GDL_DISC_LIST_MAX * sizeof *e);
    int i, j, k = e ? gdl_disc_list(dir, e, GDL_DISC_LIST_MAX) : 0;

    /* This folder's images first (they are last in the list). */
    for (i = k - 1; i >= 0 && s->n < s->max && !SDL_TICKS_PASSED(SDL_GetTicks(), s->until); i--) {
        char p[1024];
        if (e[i].is_dir) {
            /* The Switch's system folders hold thousands of files. */
            if (!depth || !SDL_strcasecmp(e[i].name, "Nintendo") || !SDL_strcasecmp(e[i].name, "atmosphere") ||
                !SDL_strcasecmp(e[i].name, "emuMMC"))
                continue;
            gdl_disc_join(p, sizeof p, dir, e[i].name);
            search_dir(s, p, depth - 1);
            continue;
        }
        gdl_disc_join(p, sizeof p, dir, e[i].name);
        for (j = 0; j < s->n && strcmp(s->out[j], p) != 0; j++)
            ;
        if (j == s->n && gdl_disc_check(p) == GDL_DISC_OK)
            snprintf(s->out[s->n++], 1024, "%s", p);
    }
    free(e);
}

int gdl_disc_search(const char *base, char (*out)[1024], int max, int ms)
{
    Search s;

    s.out = out;
    s.n = 0;
    s.max = max;
    s.until = SDL_GetTicks() + (Uint32)ms;
#ifdef __SWITCH__
    search_dir(&s, "sdmc:/", 2);
    (void)base;
#else
    search_dir(&s, base, 0);
#ifndef __APPLE__
    /* Not on a Mac: reading Downloads or the Desktop makes macOS ask the
     * player, who hasn't chosen to look there yet. */
    {
        char p[1024];
        if (*home_dir("Downloads", p, sizeof p))
            search_dir(&s, p, 1);
        if (*home_dir("Desktop", p, sizeof p))
            search_dir(&s, p, 1);
    }
#endif
#endif
    return s.n;
}

const char *gdl_disc_shown(const char *path, char *out, size_t n)
{
#ifdef _WIN32
    wchar_t w[1100];

    if (MultiByteToWideChar(CP_ACP, 0, path, -1, w, 1100) > 0 &&
        WideCharToMultiByte(CP_UTF8, 0, w, -1, out, (int)n, NULL, NULL) > 0)
        return out;
#endif
    snprintf(out, n, "%s", path);
    return out;
}

#define NAME_MAX_SHOWN 48

const char *gdl_disc_name(const char *path, char *out, size_t n)
{
    char full[2200];
    const char *p, *leaf = full;
    size_t len, cut = NAME_MAX_SHOWN;

    gdl_disc_shown(path, full, sizeof full);
    for (p = full; *p; p++)
        if (IS_SEP(*p) && p[1] && !IS_SEP(p[1]))
            leaf = p + 1;
    len = strlen(leaf);
    if (len <= NAME_MAX_SHOWN) {
        snprintf(out, n, "%s", leaf);
        return out;
    }
    while (cut > 0 && ((unsigned char)leaf[cut] & 0xC0) == 0x80) /* not inside a letter */
        cut--;
    snprintf(out, n, "%.*s...", (int)cut, leaf);
    return out;
}
