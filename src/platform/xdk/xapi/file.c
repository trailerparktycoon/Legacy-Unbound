/* XAPI file: CreateFileA and friends on Xbox paths (docs/xapi.md).
 *
 * D:\ is the player's game files: an extracted folder (GDL_DISC_DIR) or
 * their own disc image (GDL_DISC_IMAGE), read-only either way. Every other
 * drive (T:\ title data, U:\ user data, Z:\ cache, ...) is a folder named
 * after its letter in the user folder (GDL_USER_DIR, else SDL's pref
 * path, or gdl-user in the working directory for a headless run). Names
 * match case-insensitively, as on the Xbox. */
#define _FILE_OFFSET_BITS 64
#include "gdl_button_words.h"
#include "gdl_platform.h"
#include "xdk/xapi.h"
#include "xapi_internal.h"

#include <SDL.h>
#include <ctype.h>
#include <stdlib.h>
#include <string.h>

#define FILE_MAGIC 0x46646C47u /* "GldF" */
#define MAX_COMPONENTS 64
#define MAX_HANDLES 256

typedef struct GdlFile {
    uint32_t magic;
    FILE *fp;
    int image;          /* fp is the disc image; data starts at base */
    uint64_t base, size; /* image files only */
    uint64_t pos;
    int can_read, can_write;
    char *save_path;    /* a save written through a copy: put in place on close */
} GdlFile;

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
        } else if ((pref = SDL_GetPrefPath("gdl-port", "gdl")) != NULL) {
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

int gdl_xapi_resolve(const char *xbox_path, GdlPath *out)
{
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
                fprintf(stderr, "gdl: no game files: put the files extracted from your disc in a "
                                "folder named disc, or your disc image as gdl.iso, next to the "
                                "game (or set GDL_DISC_DIR or GDL_DISC_IMAGE)\n");
            SetLastError(ERROR_PATH_NOT_FOUND);
            return -1;
        }
        snprintf(out->host_path, sizeof(out->host_path), "%s", dir);
        slashes(out->host_path);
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
 * puts it in place, keeping the version before as <name>.bak. A crash or
 * power loss mid-save leaves the last whole save, never half of one; a
 * file lost between the two renames comes back from its backup when it
 * is next opened. docs/xapi.md, "Saves". */
static int is_save_file(const GdlPath *p)
{
    return p->kind == GDL_PATH_HOST && !p->disc && (p->drive == 'T' || p->drive == 'U');
}

static void side_path(char *out, size_t n, const char *path, const char *ext)
{
    snprintf(out, n, "%s%s", path, ext);
}

/* A save file that is missing: from its .bak, else from the slot's
 * folder as it was before the game deleted it to save again
 * (<folder>.old, save.c's XDeleteSaveGame). */
static void recover_save(const char *path)
{
    char bak[GDL_PATH_MAX + 8];
    const char *slash = strrchr(path, '/');

    if (gdl_host_is_file(path))
        return;
    side_path(bak, sizeof(bak), path, ".bak");
    if (!gdl_host_is_file(bak) && slash) {
        snprintf(bak, sizeof(bak), "%.*s.old%s", (int)(slash - path), path, slash);
        if (!gdl_host_is_file(bak))
            return;
    } else if (!gdl_host_is_file(bak)) {
        return;
    }
    if (gdl_host_copy(bak, path) == 0)
        fprintf(stderr, "gdl: save %s was missing; taken back from %s\n", path, bak);
}

/* The save's working copy, opened in `mode` ("r+b" starts from the file,
 * "w+b" from nothing). */
static FILE *open_save_copy(const char *path, const char *mode, int exists)
{
    char tmp[GDL_PATH_MAX + 8];

    side_path(tmp, sizeof(tmp), path, ".tmp");
    remove(tmp);
    if (mode[0] == 'r' && exists && gdl_host_copy(path, tmp) != 0)
        return NULL;
    return fopen(tmp, mode[0] == 'r' && !exists ? "w+b" : mode);
}

static char *dup_path(const char *s)
{
    size_t n = strlen(s) + 1;
    char *d = malloc(n);

    if (d)
        memcpy(d, s, n);
    return d;
}

static void commit_save(GdlFile *f)
{
    char tmp[GDL_PATH_MAX + 8], bak[GDL_PATH_MAX + 8];

    gdl_host_sync(f->fp);
    side_path(tmp, sizeof(tmp), f->save_path, ".tmp");
    side_path(bak, sizeof(bak), f->save_path, ".bak");
    if (fclose(f->fp) != 0 || gdl_host_commit(tmp, f->save_path, bak) != 0)
        fprintf(stderr, "gdl: save %s not written; the copy before it is kept\n", f->save_path);
    f->fp = NULL;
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
    f->fp = fopen(getenv("GDL_DISC_IMAGE"), "rb");
    if (!f->fp) {
        free(f);
        return fail(ERROR_FILE_NOT_FOUND);
    }
    f->magic = FILE_MAGIC;
    f->image = 1;
    f->base = iso->base + (uint64_t)e.sector * GDL_XISO_SECTOR;
    f->size = e.size;
    f->can_read = (access & GENERIC_READ) != 0;
    if (disposition == OPEN_ALWAYS)
        SetLastError(ERROR_ALREADY_EXISTS);
    else
        SetLastError(ERROR_SUCCESS);
    return add_handle(f);
}

HANDLE WINAPI CreateFileA(LPCSTR lpFileName, DWORD dwDesiredAccess, DWORD dwShareMode,
                          LPSECURITY_ATTRIBUTES lpSecurityAttributes,
                          DWORD dwCreationDisposition, DWORD dwFlagsAndAttributes,
                          HANDLE hTemplateFile)
{
    GdlPath path;
    const char *mode;
    int exists, write = (dwDesiredAccess & GENERIC_WRITE) != 0;
    DWORD err = ERROR_SUCCESS;
    GdlFile *f;
    FILE *fp;

    (void)dwShareMode;
    (void)lpSecurityAttributes;
    (void)dwFlagsAndAttributes;
    (void)hTemplateFile;
    if (dwCreationDisposition < CREATE_NEW || dwCreationDisposition > TRUNCATE_EXISTING)
        return fail(ERROR_INVALID_PARAMETER);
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
    if (write && is_save_file(&path))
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
    if (write && is_save_file(&path) && !(f->save_path = dup_path(path.host_path))) {
        fclose(fp);
        free(f);
        return fail(ERROR_NOT_ENOUGH_MEMORY);
    }
    f->magic = FILE_MAGIC;
    f->fp = fp;
    f->can_read = (dwDesiredAccess & GENERIC_READ) != 0;
    f->can_write = write;
    SetLastError(err);
    return add_handle(f);
}

static uint64_t file_size(GdlFile *f)
{
    int64_t s;

    if (f->image)
        return f->size;
    s = gdl_host_size(f->fp);
    return s < 0 ? 0 : (uint64_t)s;
}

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
    size = file_size(f);
    if (f->pos >= size)
        return TRUE; /* end of file: success, nothing read */
    if (n > size - f->pos)
        n = size - f->pos;
    if (gdl_host_seek(f->fp, (int64_t)(f->base + f->pos)) != 0)
        return FALSE;
    got = fread(lpBuffer, 1, (size_t)n, f->fp);
    f->pos += got;
    if (lpNumberOfBytesRead)
        *lpNumberOfBytesRead = (DWORD)got;
    return TRUE;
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
    /* Writing past the end fills the gap with zeros, as Win32 does. */
    {
        uint64_t size = file_size(f);
        if (f->pos > size) {
            static const char zeros[512];
            gdl_host_seek(f->fp, (int64_t)size);
            while (size < f->pos) {
                size_t k = f->pos - size > sizeof(zeros) ? sizeof(zeros) : (size_t)(f->pos - size);
                fwrite(zeros, 1, k, f->fp);
                size += k;
            }
        }
    }
    if (gdl_host_seek(f->fp, (int64_t)f->pos) != 0)
        return FALSE;
    put = fwrite(lpBuffer, 1, nNumberOfBytesToWrite, f->fp);
    fflush(f->fp);
    f->pos += put;
    if (lpNumberOfBytesWritten)
        *lpNumberOfBytesWritten = (DWORD)put;
    return put == nNumberOfBytesToWrite;
}

BOOL WINAPI CloseHandle(HANDLE hObject)
{
    GdlFile *f = find_handle(hObject, 1);

    if (!f)
        return FALSE;
    if (f->save_path)
        commit_save(f);
    else
        fclose(f->fp);
    f->magic = 0;
    free(f->save_path);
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
        !(tmp = tmpfile())) {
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

static FILE *open_disc_file(const char *xbox_path, const char *mode);

FILE *gdl_fopen(const char *xbox_path, const char *mode)
{
    FILE *f = open_disc_file(xbox_path, mode);

    if (f && !strpbrk(mode, "wa+") && gdl_button_words_is_text_file(xbox_path) && gdl_button_words_on())
        f = switch_words(f, xbox_path);
    return f;
}

static FILE *open_disc_file(const char *xbox_path, const char *mode)
{
    GdlPath path;
    int writes = strpbrk(mode, "wa+") != NULL;

    if (gdl_xapi_resolve(xbox_path, &path) != 0) {
        open_failed(xbox_path, mode, "the path maps to no drive");
        return NULL;
    }
    if (path.disc && writes) {
        open_failed(xbox_path, mode, "a write on the disc");
        return NULL;
    }
    if (path.kind == GDL_PATH_HOST) {
        FILE *f = fopen(path.host_path, mode);
        if (!f)
            open_failed(xbox_path, mode, path.host_path);
        return f;
    }
    {
        HANDLE h = CreateFileA(xbox_path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING,
                               FILE_ATTRIBUTE_NORMAL, NULL);
        FILE *tmp;
        char buf[65536];
        DWORD got;

        if (h == INVALID_HANDLE_VALUE) {
            open_failed(xbox_path, mode, "not in the disc image");
            return NULL;
        }
        tmp = tmpfile();
        while (tmp && ReadFile(h, buf, sizeof(buf), &got, NULL) && got)
            if (fwrite(buf, 1, got, tmp) != got) {
                fclose(tmp);
                tmp = NULL;
            }
        CloseHandle(h);
        if (tmp)
            rewind(tmp);
        return tmp;
    }
}
