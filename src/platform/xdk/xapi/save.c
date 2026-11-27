/* XAPI save: save game folders on U:\, their metadata, the signatures and
 * the free-space check (docs/xapi.md). */
#include "xdk/xapi.h"
#include "xapi_internal.h"
#include "gdl_net.h"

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
    char path[GDL_PATH_MAX];
    WCHAR text[MAX_GAMENAME + 16];
    static const WCHAR fmt[] = {'%', 'l', 'c', 'N', 'a', 'm', 'e', '=', '%', 's', '\r', '\n', 0};
    WCHAR clipped[MAX_GAMENAME];
    int len, i;
    FILE *f;

    for (i = 0; i < MAX_GAMENAME - 1 && name[i]; i++)
        clipped[i] = name[i];
    clipped[i] = 0;
    len = wsprintfW(text, fmt, 0xFEFF, clipped);
    snprintf(path, sizeof(path), "%s/%s", dir, META_NAME);
    if (!(f = fopen(path, "wb")))
        return -1;
    for (i = 0; i < len; i++) {
        fputc(text[i] & 0xFF, f);
        fputc(text[i] >> 8, f);
    }
    fclose(f);
    return 0;
}

/* Name= from SaveMeta.xbx (UTF-16LE, optional byte order mark). */
static int read_meta(const char *dir, WCHAR *name)
{
    char path[GDL_PATH_MAX];
    unsigned char buf[2048];
    WCHAR w[1024];
    size_t got, n, i = 0;
    FILE *f;

    name[0] = 0;
    snprintf(path, sizeof(path), "%s/%s", dir, META_NAME);
    gdl_host_join_ci(path, sizeof(path), dir, META_NAME);
    if (!(f = fopen(path, "rb")))
        return -1;
    got = fread(buf, 1, sizeof(buf), f);
    fclose(f);
    n = got / 2;
    for (size_t k = 0; k < n; k++)
        w[k] = (WCHAR)(buf[2 * k] | buf[2 * k + 1] << 8);
    if (n && w[0] == 0xFEFF)
        i = 1;
    while (i < n) {
        size_t end = i;
        while (end < n && w[end] != '\r' && w[end] != '\n')
            end++;
        if (end - i >= 5 && toupper(w[i]) == 'N' && toupper(w[i + 1]) == 'A' &&
            toupper(w[i + 2]) == 'M' && toupper(w[i + 3]) == 'E' && w[i + 4] == '=') {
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

DWORD WINAPI XCreateSaveGame(LPCSTR lpRootPathName, LPCWSTR lpSaveGameName,
                             DWORD dwCreationDisposition, DWORD dwCreateFlags,
                             LPSTR lpPathBuffer, UINT uSize)
{
    char dir[13], host[GDL_PATH_MAX], xbox[MAX_PATH];
    int exists;
    DWORD result = ERROR_SUCCESS;

    (void)dwCreateFlags;
    if (!root_ok(lpRootPathName) || !lpSaveGameName || !lpSaveGameName[0] ||
        lstrlenW(lpSaveGameName) >= MAX_GAMENAME)
        return ERROR_INVALID_PARAMETER;
    gdl_save_dir_name(lpSaveGameName, dir);
    if (save_host_dir(lpRootPathName, dir, host, sizeof(host)) != 0)
        return ERROR_PATH_NOT_FOUND;
    exists = gdl_host_is_dir(host);
    snprintf(xbox, sizeof(xbox), "%c:\\%s\\", lpRootPathName[0], dir);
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
    if (!exists && (gdl_host_mkdir(host) != 0 || write_meta(host, lpSaveGameName) != 0))
        return ERROR_PATH_NOT_FOUND;
    if (lpPathBuffer) {
        if (strlen(xbox) + 1 > uSize)
            return ERROR_INSUFFICIENT_BUFFER;
        strcpy(lpPathBuffer, xbox);
    }
    return result;
}

DWORD WINAPI XDeleteSaveGame(LPCSTR lpRootPathName, LPCWSTR lpSaveGameName)
{
    char dir[13], host[GDL_PATH_MAX], old[GDL_PATH_MAX + 4];

    if (!root_ok(lpRootPathName) || !lpSaveGameName || !lpSaveGameName[0])
        return ERROR_INVALID_PARAMETER;
    gdl_save_dir_name(lpSaveGameName, dir);
    if (save_host_dir(lpRootPathName, dir, host, sizeof(host)) != 0 || !gdl_host_is_dir(host))
        return ERROR_PATH_NOT_FOUND;
    /* The game saves a slot by deleting it and writing it again, so the
     * folder is kept as <folder>.old, replacing the one before: a crash
     * or power loss mid-save leaves the last save there, and the file
     * module takes its files back when the new ones are missing
     * (file.c, recover_save). Find never lists it. */
    snprintf(old, sizeof(old), "%s.old", host);
    if (gdl_host_is_dir(old) && gdl_host_remove_tree(old) != 0)
        return ERROR_ACCESS_DENIED;
    if (rename(host, old) == 0)
        return ERROR_SUCCESS;
    return gdl_host_remove_tree(host) == 0 ? ERROR_SUCCESS : ERROR_ACCESS_DENIED;
}

/* Finding saves --------------------------------------------------------- */

typedef struct SaveFind {
    uint32_t magic;
    char root;
    int count, next;
    char names[MAX_SAVES][64];
} SaveFind;

static SaveFind *finds[16];
static SDL_SpinLock find_lock;

static int collect(const char *name, int is_dir, void *ctx)
{
    SaveFind *f = ctx;

    /* Save folders are 12 hex digits; "<folder>.old" is a backup. */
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

static BOOL fill(SaveFind *f, PXGAME_FIND_DATA fd)
{
    char host[GDL_PATH_MAX];
    const char *name;

    if (f->next >= f->count) {
        SetLastError(ERROR_NO_MORE_FILES);
        return FALSE;
    }
    name = f->names[f->next++];
    memset(fd, 0, sizeof(*fd));
    {
        char root[4] = {f->root, ':', '\\', 0};
        save_host_dir(root, name, host, sizeof(host));
    }
    fd->wfd.dwFileAttributes = FILE_ATTRIBUTE_DIRECTORY;
    /* LAN play: a joiner's copies of the host's saves were written when the
     * session started, so their times differ from the host's; every console
     * reports none, so the game sees the same list everywhere. */
    filetime(gdl_net_active() ? 0 : gdl_host_mtime(host), &fd->wfd.ftLastWriteTime);
    fd->wfd.ftCreationTime = fd->wfd.ftLastWriteTime;
    fd->wfd.ftLastAccessTime = fd->wfd.ftLastWriteTime;
    snprintf(fd->wfd.cFileName, sizeof(fd->wfd.cFileName), "%s", name);
    snprintf(fd->szSaveGameDirectory, sizeof(fd->szSaveGameDirectory), "%c:\\%s\\", f->root, name);
    if (read_meta(host, fd->szSaveGameName) != 0) {
        size_t i;
        for (i = 0; name[i] && i < MAX_GAMENAME - 1; i++)
            fd->szSaveGameName[i] = (WCHAR)(unsigned char)name[i];
        fd->szSaveGameName[i] = 0;
    }
    SetLastError(ERROR_SUCCESS);
    return TRUE;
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
    char host[GDL_PATH_MAX];
    SaveFind *f;
    int slot = -1;

    if (!root_ok(lpRootPathName) || !pFindGameData) {
        SetLastError(ERROR_INVALID_PARAMETER);
        return INVALID_HANDLE_VALUE;
    }
    if (save_host_dir(lpRootPathName, "", host, sizeof(host)) != 0) {
        SetLastError(ERROR_PATH_NOT_FOUND);
        return INVALID_HANDLE_VALUE;
    }
    f = calloc(1, sizeof(*f));
    if (!f) {
        SetLastError(ERROR_NOT_ENOUGH_MEMORY);
        return INVALID_HANDLE_VALUE;
    }
    f->magic = FIND_MAGIC;
    f->root = (char)toupper((unsigned char)lpRootPathName[0]);
    gdl_host_list(host, collect, f);
    /* Host listing order varies; sorted, every run sees the same order. */
    qsort(f->names, (size_t)f->count, sizeof(f->names[0]), name_cmp);
    if (!fill(f, pFindGameData)) {
        free(f);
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
        free(f);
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
    f->magic = 0;
    free(f);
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
    s->magic = SIG_MAGIC;
    s->h[0] = 0x67452301;
    s->h[1] = 0xEFCDAB89;
    s->h[2] = 0x98BADCFE;
    s->h[3] = 0x10325476;
    s->h[4] = 0xC3D2E1F0;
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
