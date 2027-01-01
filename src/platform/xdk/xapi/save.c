/* XAPI save: save game folders on U:\, their metadata, the signatures and
 * the free-space check (docs/xapi.md). */
#include "xdk/xapi.h"
#include "xapi_internal.h"
#include "gdl_net.h"
#include "gdl_savebundle.h"
#include "savestore.h"

#include <SDL.h>
#include <ctype.h>
#include <stdlib.h>
#include <string.h>

#define META_NAME "SaveMeta.xbx"
#define FIND_MAGIC 0x53646C47u /* "GldS" */
#define SIG_MAGIC 0x47646C47u  /* "GldG" */
#define MAX_SAVES 256

/* Folder names ------------------------------------------------------------ */

/* The game builds the folder path itself, as "U:\0000000000%0X\" of its
 * one-character names L"0".."7", and reads the slot back from the last
 * two hex digits. So a name of up to three characters maps to its UTF-16
 * units as one hex number; a longer name to 48 bits of a 64-bit FNV-1a
 * hash with the top bit set. */
void gdl_save_dir_name(LPCWSTR name, char out[13])
{
    int n = lstrlenW(name);
    uint64_t v = 0;

    if (n <= 3) {
        for (int i = 0; i < n; i++)
            v = v << 16 | name[i];
    } else {
        uint64_t h = 0xCBF29CE484222325ull;
        for (int i = 0; i < n; i++) {
            h = (h ^ (name[i] & 0xFF)) * 0x100000001B3ull;
            h = (h ^ (name[i] >> 8)) * 0x100000001B3ull;
        }
        v = (h & 0xFFFFFFFFFFFFull) | 0x800000000000ull;
    }
    for (int i = 11; i >= 0; i--) {
        out[i] = "0123456789ABCDEF"[v & 15];
        v >>= 4;
    }
    out[12] = 0;
}

/* The root must be a drive root such as "U:\". */
static int root_ok(LPCSTR root)
{
    return root && isalpha((unsigned char)root[0]) && root[1] == ':' &&
           (root[2] == '\\' || root[2] == '/') && root[3] == 0;
}

static int save_host_dir(LPCSTR root, const char *dir, char *out, size_t n)
{
    char xbox[64];
    GdlPath p;

    snprintf(xbox, sizeof(xbox), "%c:\\%s", root[0], dir);
    if (gdl_xapi_resolve(xbox, &p) != 0 || p.kind != GDL_PATH_HOST || p.disc)
        return -1;
    snprintf(out, n, "%s", p.host_path);
    return 0;
}

static int write_meta(const char *dir, LPCWSTR name)
{
    char path[GDL_PATH_MAX + 16];
    WCHAR text[MAX_GAMENAME + 16];
    unsigned char bytes[2 * (MAX_GAMENAME + 16)];
    static const WCHAR fmt[] = {'%', 'l', 'c', 'N', 'a', 'm', 'e', '=', '%', 's', '\r', '\n', 0};
    WCHAR clipped[MAX_GAMENAME];
    int len, i;

    for (i = 0; i < MAX_GAMENAME - 1 && name[i]; i++)
        clipped[i] = name[i];
    clipped[i] = 0;
    len = wsprintfW(text, fmt, 0xFEFF, clipped);
    for (i = 0; i < len; i++) {
        bytes[2 * i] = (unsigned char)text[i];
        bytes[2 * i + 1] = (unsigned char)(text[i] >> 8);
    }
    gdl_host_join_ci(path, sizeof(path), dir, META_NAME);
    return gdl_save_put(path, bytes, 2 * (size_t)len);
}

/* Name= from SaveMeta.xbx (UTF-16LE, optional byte order mark). */
static int parse_meta(const unsigned char *buf, size_t got, WCHAR *name);

static int read_meta(const char *dir, WCHAR *name)
{
    char path[GDL_PATH_MAX];
    unsigned char buf[2048];
    size_t got;
    FILE *f;

    name[0] = 0;
    snprintf(path, sizeof(path), "%s/%s", dir, META_NAME);
    gdl_host_join_ci(path, sizeof(path), dir, META_NAME);
    if (!(f = fopen(path, "rb")))
        return -1;
    got = fread(buf, 1, sizeof(buf), f);
    fclose(f);
    return parse_meta(buf, got, name);
}

static int parse_meta(const unsigned char *buf, size_t got, WCHAR *name)
{
    WCHAR w[1024];
    size_t n, i = 0;

    name[0] = 0;
    n = got / 2;
    for (size_t k = 0; k < n; k++)
        w[k] = (WCHAR)(buf[2 * k] | buf[2 * k + 1] << 8);
    if (n && w[0] == 0xFEFF)
        i = 1;
    while (i < n) {
        size_t end = i;
        while (end < n && w[end] != '\r' && w[end] != '\n')
            end++;
        /* Not toupper: a damaged file's units are past what it takes. */
        if (end - i >= 5 && (w[i] | 32) == 'n' && (w[i + 1] | 32) == 'a' && (w[i + 2] | 32) == 'm' &&
            (w[i + 3] | 32) == 'e' && w[i + 4] == '=') {
            size_t k = 0;
            for (i += 5; i < end && k < MAX_GAMENAME - 1; i++)
                name[k++] = w[i];
            name[k] = 0;
            return 0;
        }
        i = end + 1;
    }
    return -1;
}

/* The game saves a slot by deleting it, making it again and writing its
 * files. Deleting nothing yet keeps the last save whole and in its place
 * until the new one is written and takes it over (file.c, commit_save): out
 * of space, closed or cut off anywhere before that, the player still has
 * it. A slot is GONE from the delete to the create: the game's lists leave
 * it out. Then each of its files is FRESH, starting from nothing at its
 * first write, as in a new folder (XBOX_SaveGauntletPlayer does it all in
 * one go). */
#define FRESH_XSV 1
#define FRESH_META 2
typedef struct Again {
    char dir[13];
    int gone, fresh;
} Again;
static Again again[GDL_CHAR_SLOTS];

/* The slot in folder name dir, if it was deleted since the start. */
static Again *again_of(const char *dir)
{
    for (int i = 0; i < GDL_CHAR_SLOTS; i++)
        if (again[i].dir[0] && SDL_strcasecmp(again[i].dir, dir) == 0)
            return &again[i];
    return NULL;
}

int gdl_save_fresh(const char *host_path)
{
    const char *file = strrchr(host_path, '/'), *dir = file;
    char name[13];
    Again *g;
    int bit;

    while (dir && dir > host_path && dir[-1] != '/')
        dir--;
    if (!dir || file - dir != 12)
        return 0;
    snprintf(name, sizeof(name), "%.12s", dir);
    bit = gdl_save_is_xsv(host_path) ? FRESH_XSV : SDL_strcasecmp(file + 1, META_NAME) == 0 ? FRESH_META : 0;
    if (!(g = again_of(name)) || !(g->fresh & bit))
        return 0;
    g->fresh &= ~bit;
    return 1;
}

DWORD WINAPI XCreateSaveGame(LPCSTR lpRootPathName, LPCWSTR lpSaveGameName,
                             DWORD dwCreationDisposition, DWORD dwCreateFlags,
                             LPSTR lpPathBuffer, UINT uSize)
{
    char dir[13], host[GDL_PATH_MAX], xbox[MAX_PATH];
    int exists;
    Again *g;
    DWORD result = ERROR_SUCCESS;

    (void)dwCreateFlags;
    gdl_xapi_write_barrier();
    if (!root_ok(lpRootPathName) || !lpSaveGameName || !lpSaveGameName[0] ||
        lstrlenW(lpSaveGameName) >= MAX_GAMENAME)
        return ERROR_INVALID_PARAMETER;
    gdl_save_dir_name(lpSaveGameName, dir);
    snprintf(xbox, sizeof(xbox), "%c:\\%s\\", lpRootPathName[0], dir);
    if (gdl_store_claims(lpRootPathName)) {
        /* A netplay session: the session's saves, in memory. */
        if (dwCreationDisposition < CREATE_NEW || dwCreationDisposition > OPEN_ALWAYS)
            return ERROR_INVALID_PARAMETER;
        exists = gdl_store_save_exists(lpRootPathName[0], dir);
        if (dwCreationDisposition == OPEN_EXISTING && !exists)
            return ERROR_PATH_NOT_FOUND;
        if (dwCreationDisposition == CREATE_NEW && exists)
            result = ERROR_ALREADY_EXISTS;
        if (!exists && gdl_store_save_create(lpRootPathName[0], dir, lpSaveGameName) != 0)
            return ERROR_PATH_NOT_FOUND;
        goto path_out;
    }
    if (save_host_dir(lpRootPathName, dir, host, sizeof(host)) != 0)
        return ERROR_PATH_NOT_FOUND;
    exists = gdl_host_is_dir(host);
    if (exists && (g = again_of(dir)) != NULL && g->gone) {
        if (dwCreationDisposition == OPEN_EXISTING)
            return ERROR_PATH_NOT_FOUND;
        if (dwCreationDisposition < CREATE_NEW || dwCreationDisposition > OPEN_ALWAYS)
            return ERROR_INVALID_PARAMETER;
        g->gone = 0;
        g->fresh = FRESH_XSV | FRESH_META;
        gdl_xapi_saves_changed();
        goto path_out;
    }
    switch (dwCreationDisposition) {
    case CREATE_NEW:
        if (exists)
            result = ERROR_ALREADY_EXISTS;
        break;
    case OPEN_EXISTING:
        if (!exists)
            return ERROR_PATH_NOT_FOUND;
        break;
    case OPEN_ALWAYS:
    case CREATE_ALWAYS:
        break;
    default:
        return ERROR_INVALID_PARAMETER;
    }
    if (!exists)
        gdl_xapi_saves_changed();
    if (!exists && (gdl_host_mkdir(host) != 0 || write_meta(host, lpSaveGameName) != 0))
        return ERROR_PATH_NOT_FOUND;
path_out:
    if (lpPathBuffer) {
        if (strlen(xbox) + 1 > uSize)
            return ERROR_INSUFFICIENT_BUFFER;
        strcpy(lpPathBuffer, xbox);
    }
    return result;
}

DWORD WINAPI XDeleteSaveGame(LPCSTR lpRootPathName, LPCWSTR lpSaveGameName)
{
    char dir[13], host[GDL_PATH_MAX];
    Again *g;

    gdl_xapi_write_barrier();
    if (!root_ok(lpRootPathName) || !lpSaveGameName || !lpSaveGameName[0])
        return ERROR_INVALID_PARAMETER;
    gdl_save_dir_name(lpSaveGameName, dir);
    if (gdl_store_claims(lpRootPathName))
        /* A session's delete stays in the session: the disk keeps it. */
        return gdl_store_save_delete(lpRootPathName[0], dir) == 0 ? ERROR_SUCCESS : ERROR_PATH_NOT_FOUND;
    if (save_host_dir(lpRootPathName, dir, host, sizeof(host)) != 0 || !gdl_host_is_dir(host))
        return ERROR_PATH_NOT_FOUND;
    /* Nothing on the disk changes: see `again`. */
    if ((g = again_of(dir)) != NULL && g->gone)
        return ERROR_PATH_NOT_FOUND;
    for (int i = 0; i < GDL_CHAR_SLOTS && !g; i++)
        if (!again[i].dir[0])
            g = &again[i];
    if (!g) /* the game has eight slots */
        return ERROR_ACCESS_DENIED;
    snprintf(g->dir, sizeof(g->dir), "%s", dir);
    g->gone = 1;
    g->fresh = 0;
    gdl_xapi_saves_changed();
    return ERROR_SUCCESS;
}

/* Finding saves --------------------------------------------------------- */

/* The game's load and save menus list the saves every frame they are up,
 * and load each one, which lists them again (XBOX_LoadSaveGameList): with
 * eight saves, nine folder listings and 72 SaveMeta.xbx reads a frame. The
 * list is read once and kept until the port next changes a save or the
 * user folder (gdl_xapi_saves_generation); a find hands out its own copy. */
typedef struct SaveEntry {
    XGAME_FIND_DATA fd; /* times from the folder's */
    int64_t mtime;
} SaveEntry;

typedef struct SaveList {
    char root;
    unsigned generation;
    int count;
    SaveEntry *entries;
} SaveList;

typedef struct SaveFind {
    uint32_t magic;
    int count, next;
    SaveEntry *entries;
} SaveFind;

static SaveFind *finds[16];
static SDL_SpinLock find_lock;
static SaveList cached; /* under find_lock */

typedef struct Names {
    int count;
    char names[MAX_SAVES][64];
} Names;

static int collect(const char *name, int is_dir, void *ctx)
{
    Names *f = ctx;
    Again *g = again_of(name);

    if (g && g->gone)
        return 0;
    /* Save folders are 12 hex digits; "<folder>.old" and
     * "<folder>.removed" are backups. */
    if (is_dir && !strchr(name, '.') && f->count < MAX_SAVES && strlen(name) < sizeof(f->names[0]))
        strcpy(f->names[f->count++], name);
    return 0;
}

static int name_cmp(const void *a, const void *b)
{
    const char *x = a, *y = b;
    for (; *x && toupper((unsigned char)*x) == toupper((unsigned char)*y); x++, y++)
        ;
    return toupper((unsigned char)*x) - toupper((unsigned char)*y);
}

static void filetime(int64_t unix_seconds, FILETIME *ft)
{
    /* 100 ns ticks since 1601. */
    uint64_t t = unix_seconds > 0 ? ((uint64_t)unix_seconds + 11644473600ull) * 10000000ull : 0;
    ft->dwLowDateTime = (DWORD)t;
    ft->dwHighDateTime = (DWORD)(t >> 32);
}

static void read_entry(char root, const char *name, SaveEntry *e)
{
    char host[GDL_PATH_MAX];
    XGAME_FIND_DATA *fd = &e->fd;

    memset(e, 0, sizeof(*e));
    {
        char r[4] = {root, ':', '\\', 0};
        save_host_dir(r, name, host, sizeof(host));
    }
    fd->wfd.dwFileAttributes = FILE_ATTRIBUTE_DIRECTORY;
    e->mtime = gdl_host_mtime(host);
    snprintf(fd->wfd.cFileName, sizeof(fd->wfd.cFileName), "%s", name);
    snprintf(fd->szSaveGameDirectory, sizeof(fd->szSaveGameDirectory), "%c:\\%s\\", root, name);
    if (read_meta(host, fd->szSaveGameName) != 0) {
        size_t i;
        for (i = 0; name[i] && i < MAX_GAMENAME - 1; i++)
            fd->szSaveGameName[i] = (WCHAR)(unsigned char)name[i];
        fd->szSaveGameName[i] = 0;
    }
}

/* A netplay session's saves (savestore.c): its folders, in name order,
 * with no times. Never kept: the store changes only by the game's calls. */
typedef struct StoreList {
    char root;
    int count, cap;
    SaveEntry *out;
} StoreList;

static void store_entry(const char *name, void *ctx)
{
    StoreList *l = ctx;
    SaveEntry *e;
    XGAME_FIND_DATA *fd;
    unsigned char buf[2048];
    char meta[64];
    int got;

    if (l->count >= l->cap)
        return;
    e = &l->out[l->count++];
    fd = &e->fd;
    memset(e, 0, sizeof(*e));
    fd->wfd.dwFileAttributes = FILE_ATTRIBUTE_DIRECTORY;
    snprintf(fd->wfd.cFileName, sizeof(fd->wfd.cFileName), "%s", name);
    snprintf(fd->szSaveGameDirectory, sizeof(fd->szSaveGameDirectory), "%c:\\%s\\", l->root, name);
    snprintf(meta, sizeof(meta), "%c:\\%s\\%s", l->root, name, META_NAME);
    got = gdl_store_file(meta, buf, sizeof(buf));
    if (got < 0 || parse_meta(buf, (size_t)got, fd->szSaveGameName) != 0) {
        size_t i;
        for (i = 0; name[i] && i < MAX_GAMENAME - 1; i++)
            fd->szSaveGameName[i] = (WCHAR)(unsigned char)name[i];
        fd->szSaveGameName[i] = 0;
    }
}

static int list_store(char root, SaveEntry **list, int *count)
{
    StoreList l = {root, 0, 64, NULL};

    *list = NULL;
    *count = 0;
    if (!(l.out = calloc((size_t)l.cap, sizeof(*l.out))))
        return 0;
    gdl_store_save_list(root, store_entry, &l);
    if (!l.count) {
        free(l.out);
        return 0;
    }
    *list = l.out;
    *count = l.count;
    return 0;
}

/* A copy of the list of root's saves: the kept one, else read now. NULL
 * with *count 0 when there are none; -1 when root has no folder. The kept
 * list needs no path resolved: the user folder changing changes the
 * generation too. */
static int list_saves(char root, SaveEntry **list, int *count)
{
    char host[GDL_PATH_MAX];
    unsigned gen = gdl_xapi_saves_generation();
    SaveEntry *out = NULL;
    Names *names;
    int hit = 0;

    {
        char r[3] = {root, ':', 0};
        if (gdl_store_claims(r))
            return list_store(root, list, count);
    }
    *count = 0;
    SDL_AtomicLock(&find_lock);
    *list = NULL;
    if (cached.entries && cached.root == root && cached.generation == gen) {
        hit = 1;
        if (cached.count && (out = malloc(sizeof(*out) * (size_t)cached.count)) != NULL) {
            memcpy(out, cached.entries, sizeof(*out) * (size_t)cached.count);
            *count = cached.count;
        }
    }
    SDL_AtomicUnlock(&find_lock);
    if (hit) {
        *list = out;
        return 0;
    }

    {
        char r[4] = {root, ':', '\\', 0};
        if (save_host_dir(r, "", host, sizeof(host)) != 0)
            return -1;
    }
    if (!(names = calloc(1, sizeof(*names))))
        return 0;
    gdl_host_list(host, collect, names);
    /* Host listing order varies; sorted, every run sees the same order. */
    qsort(names->names, (size_t)names->count, sizeof(names->names[0]), name_cmp);
    /* One spare so an empty list is kept too. */
    out = malloc(sizeof(*out) * (size_t)(names->count + 1));
    if (!out) {
        free(names);
        return 0;
    }
    for (int i = 0; i < names->count; i++)
        read_entry(root, names->names[i], &out[i]);
    *count = names->count;
    free(names);

    SDL_AtomicLock(&find_lock);
    /* Kept only if nothing changed while the folder was read. */
    if (gdl_xapi_saves_generation() == gen) {
        SaveEntry *keep = malloc(sizeof(*keep) * (size_t)(*count + 1));
        if (keep) {
            memcpy(keep, out, sizeof(*keep) * (size_t)*count);
            free(cached.entries);
            cached.entries = keep;
            cached.count = *count;
            cached.root = root;
            cached.generation = gen;
        }
    }
    SDL_AtomicUnlock(&find_lock);
    if (!*count) {
        free(out);
        out = NULL;
    }
    *list = out;
    return 0;
}

static BOOL fill(SaveFind *f, PXGAME_FIND_DATA fd)
{
    SaveEntry *e;

    if (f->next >= f->count) {
        SetLastError(ERROR_NO_MORE_FILES);
        return FALSE;
    }
    e = &f->entries[f->next++];
    *fd = e->fd;
    /* LAN play: a joiner's copies of the host's saves were written when the
     * session started, so their times differ from the host's; every console
     * reports none, so the game sees the same list everywhere. */
    filetime(gdl_net_active() ? 0 : e->mtime, &fd->wfd.ftLastWriteTime);
    fd->wfd.ftCreationTime = fd->wfd.ftLastWriteTime;
    fd->wfd.ftLastAccessTime = fd->wfd.ftLastWriteTime;
    SetLastError(ERROR_SUCCESS);
    return TRUE;
}

static void find_free(SaveFind *f)
{
    f->magic = 0;
    free(f->entries);
    free(f);
}

static SaveFind *find_of(HANDLE h, int remove_it)
{
    SaveFind *f = NULL;

    SDL_AtomicLock(&find_lock);
    for (int i = 0; i < 16; i++)
        if (finds[i] && finds[i] == h) {
            f = finds[i];
            if (remove_it)
                finds[i] = NULL;
            break;
        }
    SDL_AtomicUnlock(&find_lock);
    if (!f)
        SetLastError(ERROR_INVALID_HANDLE);
    return f;
}

HANDLE WINAPI XFindFirstSaveGame(LPCSTR lpRootPathName, PXGAME_FIND_DATA pFindGameData)
{
    SaveFind *f;
    int slot = -1;

    if (!root_ok(lpRootPathName) || !pFindGameData) {
        SetLastError(ERROR_INVALID_PARAMETER);
        return INVALID_HANDLE_VALUE;
    }
    f = calloc(1, sizeof(*f));
    if (!f) {
        SetLastError(ERROR_NOT_ENOUGH_MEMORY);
        return INVALID_HANDLE_VALUE;
    }
    f->magic = FIND_MAGIC;
    if (list_saves((char)toupper((unsigned char)lpRootPathName[0]), &f->entries, &f->count) != 0) {
        free(f);
        SetLastError(ERROR_PATH_NOT_FOUND);
        return INVALID_HANDLE_VALUE;
    }
    if (!fill(f, pFindGameData)) {
        find_free(f);
        return INVALID_HANDLE_VALUE;
    }
    SDL_AtomicLock(&find_lock);
    for (int i = 0; i < 16; i++)
        if (!finds[i]) {
            finds[i] = f;
            slot = i;
            break;
        }
    SDL_AtomicUnlock(&find_lock);
    if (slot < 0) {
        find_free(f);
        SetLastError(ERROR_NOT_ENOUGH_MEMORY);
        return INVALID_HANDLE_VALUE;
    }
    return f;
}

BOOL WINAPI XFindNextSaveGame(HANDLE hFindHandle, PXGAME_FIND_DATA pFindGameData)
{
    SaveFind *f = find_of(hFindHandle, 0);

    if (!f || !pFindGameData)
        return FALSE;
    return fill(f, pFindGameData);
}

BOOL WINAPI XFindClose(HANDLE hFind)
{
    SaveFind *f = find_of(hFind, 1);

    if (!f)
        return FALSE;
    find_free(f);
    return TRUE;
}

BOOL WINAPI GetDiskFreeSpaceExA(LPCSTR lpDirectoryName, PULARGE_INTEGER lpFreeBytesAvailable,
                                PULARGE_INTEGER lpTotalNumberOfBytes,
                                PULARGE_INTEGER lpTotalNumberOfFreeBytes)
{
    const char *env = getenv("GDL_DISK_FREE");
    uint64_t total = 8ull << 30, free_bytes = 1ull << 30;

    if (!lpDirectoryName || !isalpha((unsigned char)lpDirectoryName[0]) ||
        lpDirectoryName[1] != ':') {
        SetLastError(ERROR_PATH_NOT_FOUND);
        return FALSE;
    }
    if (env && *env)
        free_bytes = strtoull(env, NULL, 0);
    if (free_bytes > total)
        free_bytes = total;
    if (lpFreeBytesAvailable)
        lpFreeBytesAvailable->QuadPart = free_bytes;
    if (lpTotalNumberOfBytes)
        lpTotalNumberOfBytes->QuadPart = total;
    if (lpTotalNumberOfFreeBytes)
        lpTotalNumberOfFreeBytes->QuadPart = free_bytes;
    return TRUE;
}

/* Signatures: SHA-1 (FIPS 180-4) -------------------------------------------- */

typedef struct Sha1 {
    uint32_t magic;
    uint32_t h[5];
    uint64_t length;
    unsigned char block[64];
    size_t used;
} Sha1;

static uint32_t rol(uint32_t x, int n)
{
    return x << n | x >> (32 - n);
}

static void sha1_block(Sha1 *s, const unsigned char *p)
{
    uint32_t w[80], a = s->h[0], b = s->h[1], c = s->h[2], d = s->h[3], e = s->h[4];

    for (int t = 0; t < 16; t++)
        w[t] = (uint32_t)p[4 * t] << 24 | (uint32_t)p[4 * t + 1] << 16 |
               (uint32_t)p[4 * t + 2] << 8 | p[4 * t + 3];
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
    s->h[0] += a;
    s->h[1] += b;
    s->h[2] += c;
    s->h[3] += d;
    s->h[4] += e;
}

static void sha1_update(Sha1 *s, const unsigned char *p, size_t n)
{
    s->length += n;
    while (n) {
        size_t k = 64 - s->used;
        if (k > n)
            k = n;
        memcpy(s->block + s->used, p, k);
        s->used += k;
        p += k;
        n -= k;
        if (s->used == 64) {
            sha1_block(s, s->block);
            s->used = 0;
        }
    }
}

static void sha1_final(Sha1 *s, unsigned char out[20])
{
    uint64_t bits = s->length * 8;
    unsigned char pad = 0x80, len[8];

    sha1_update(s, &pad, 1);
    pad = 0;
    while (s->used != 56)
        sha1_update(s, &pad, 1);
    for (int i = 0; i < 8; i++)
        len[i] = (unsigned char)(bits >> (56 - 8 * i));
    sha1_update(s, len, 8);
    for (int i = 0; i < 20; i++)
        out[i] = (unsigned char)(s->h[i / 4] >> (24 - 8 * (i % 4)));
}

static void sha1_start(Sha1 *s)
{
    s->magic = SIG_MAGIC;
    s->h[0] = 0x67452301;
    s->h[1] = 0xEFCDAB89;
    s->h[2] = 0x98BADCFE;
    s->h[3] = 0x10325476;
    s->h[4] = 0xC3D2E1F0;
}

void gdl_save_sign(const void *data, size_t n, unsigned char out[20])
{
    Sha1 s;
    memset(&s, 0, sizeof(s));
    sha1_start(&s);
    sha1_update(&s, (const unsigned char *)data, n);
    sha1_final(&s, out);
}

HANDLE WINAPI XCalculateSignatureBegin(DWORD dwFlags)
{
    Sha1 *s = calloc(1, sizeof(*s));

    /* Roamable or not, the port signs the same way, so saves copy between
     * machines. */
    (void)dwFlags;
    if (!s) {
        SetLastError(ERROR_NOT_ENOUGH_MEMORY);
        return INVALID_HANDLE_VALUE;
    }
    sha1_start(s);
    return s;
}

DWORD WINAPI XCalculateSignatureUpdate(HANDLE hCalcSig, const BYTE *pbData, ULONG cbData)
{
    Sha1 *s = hCalcSig;

    if (!s || s == INVALID_HANDLE_VALUE || s->magic != SIG_MAGIC || (!pbData && cbData))
        return ERROR_INVALID_PARAMETER;
    sha1_update(s, pbData, cbData);
    return ERROR_SUCCESS;
}

DWORD WINAPI XCalculateSignatureEnd(HANDLE hCalcSig, PXCALCSIG_SIGNATURE pSignature)
{
    Sha1 *s = hCalcSig;
    unsigned char out[20];

    if (!s || s == INVALID_HANDLE_VALUE || s->magic != SIG_MAGIC)
        return ERROR_INVALID_PARAMETER;
    sha1_final(s, out);
    if (pSignature)
        memcpy(pSignature->Signature, out, 20);
    s->magic = 0;
    free(s);
    return ERROR_SUCCESS;
}

/* A session's own saves to the disk (savestore.c) ------------------------- */

static int put_safe(const char *path, const unsigned char *data, size_t n)
{
    int r = gdl_save_put(path, data, n); /* whole or not at all */

    gdl_xapi_saves_changed();
    return r;
}

int gdl_save_put_real(int slot, const unsigned char *meta, size_t meta_n, const unsigned char *xsv,
                      size_t xsv_n)
{
    WCHAR name[2] = {(WCHAR)('0' + slot), 0};
    char dir[13], host[GDL_PATH_MAX], path[GDL_PATH_MAX + 16];

    if (slot < 0 || slot > 9)
        return -1;
    gdl_save_dir_name(name, dir);
    if (save_host_dir("U:\\", dir, host, sizeof(host)) != 0 || gdl_host_mkdirs(host) != 0)
        return -1;
    gdl_xapi_saves_changed();
    gdl_host_join_ci(path, sizeof(path), host, META_NAME);
    if (meta && meta_n ? put_safe(path, meta, meta_n) != 0 : write_meta(host, name) != 0)
        return -1;
    gdl_host_join_ci(path, sizeof(path), host, "Game.xsv");
    return put_safe(path, xsv, xsv_n);
}

int gdl_save_put_real_file(const char *xbox_path, const unsigned char *data, size_t n)
{
    GdlPath p;
    char dir[GDL_PATH_MAX], *slash;

    if (gdl_xapi_resolve(xbox_path, &p) != 0 || p.kind != GDL_PATH_HOST || p.disc)
        return -1;
    snprintf(dir, sizeof(dir), "%s", p.host_path);
    if ((slash = strrchr(dir, '/')) != NULL) {
        *slash = 0;
        gdl_host_mkdirs(dir);
    }
    return put_safe(p.host_path, data, n);
}

/* Saves bundles (gdl_savebundle.h): an import writes through the port's
 * own save calls, so the kept list and file caches see the change, and
 * never during a netplay session. */
static int bundle_busy(void *ctx)
{
    (void)ctx;
    return gdl_store_active() || gdl_net_active();
}

static int bundle_write(void *ctx, const char *user, int slot, const unsigned char *meta, size_t meta_n,
                        const unsigned char *xsv, size_t xsv_n)
{
    (void)ctx;
    (void)user;
    return gdl_save_put_real(slot, meta, meta_n, xsv, xsv_n);
}

static int bundle_remove(void *ctx, const char *user, int slot)
{
    WCHAR name[2] = {(WCHAR)('0' + slot), 0};
    char dir[13], host[GDL_PATH_MAX];
    int r;

    (void)ctx;
    (void)user;
    gdl_xapi_write_barrier();
    gdl_save_dir_name(name, dir);
    if (save_host_dir("U:\\", dir, host, sizeof(host)) != 0)
        return 0;
    r = gdl_save_remove_slot(host);
    gdl_xapi_saves_changed();
    return r;
}

const GdlSaveIo *gdl_xapi_save_io(void)
{
    static const GdlSaveIo io = {NULL, bundle_busy, bundle_write, bundle_remove};
    return &io;
}
