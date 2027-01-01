/* The folders SDL finds, as this code's own calls take them
 * (gdl_own_path.h). */
#include "gdl_own_path.h"

#include <SDL.h>
#include <stdio.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#define PATH_LONG 2048

int gdl_own_path_cp(const wchar_t *path, unsigned cp, char *out, size_t n)
{
    BOOL lost = FALSE;
    /* UTF-8 as the code page (a Windows option) has every letter, and the
     * call takes no such questions with it. */
    int utf8 = cp == CP_UTF8, ends = 0;

    if (WideCharToMultiByte(cp, utf8 ? 0 : WC_NO_BEST_FIT_CHARS, path, -1, out, (int)n, NULL, utf8 ? NULL : &lost) <= 0 ||
        lost)
        return -1;
    for (; *path; path++)
        ends += *path == L'\\';
    for (; *out; out++)
        ends -= *out == '\\';
    return ends ? -1 : 0;
}

/* The short name of a file or folder that is there. */
static int short_name(const wchar_t *path, char *out, size_t n)
{
    static const wchar_t local[] = L"\\\\?\\", share[] = L"\\\\?\\UNC\\";
    wchar_t ask[PATH_LONG + 8], got[PATH_LONG + 8];
    size_t len = wcslen(path);
    DWORD r;

    if (len < MAX_PATH) {
        r = GetShortPathNameW(path, got, PATH_LONG + 8);
        return r > 0 && r < MAX_PATH ? gdl_own_path_cp(got, GetACP(), out, n) : -1;
    }
    /* Past Windows' 260 letters only this spelling is read. */
    if (len >= PATH_LONG)
        return -1;
    if (path[0] == L'\\' && path[1] == L'\\')
        _snwprintf_s(ask, PATH_LONG + 8, _TRUNCATE, L"%ls%ls", share, path + 2);
    else
        _snwprintf_s(ask, PATH_LONG + 8, _TRUNCATE, L"%ls%ls", local, path);
    r = GetShortPathNameW(ask, got, PATH_LONG + 8);
    if (r == 0 || r >= PATH_LONG + 8)
        return -1;
    if (wcsncmp(got, share, 8) == 0) {
        got[6] = L'\\'; /* \\server\share again */
        path = got + 6;
    } else {
        path = got + 4;
    }
    return wcslen(path) < MAX_PATH ? gdl_own_path_cp(path, GetACP(), out, n) : -1;
}

int gdl_own_path(const char *utf8, char *out, size_t n)
{
    wchar_t w[PATH_LONG];
    const char *s = utf8;

    while (*s && (unsigned char)*s < 0x80)
        s++;
    if (*s || s - utf8 >= MAX_PATH) {
        if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, utf8, -1, w, PATH_LONG) > 0 &&
            ((wcslen(w) < MAX_PATH && gdl_own_path_cp(w, GetACP(), out, n) == 0) || short_name(w, out, n) == 0))
            return 0;
        snprintf(out, n, "%s", utf8);
        return -1;
    }
    snprintf(out, n, "%s", utf8);
    return 0;
}

int gdl_misread_path(const char *utf8, unsigned page, unsigned cp, char *out, size_t n)
{
    wchar_t w[PATH_LONG];

    if (page == cp) {
        snprintf(out, n, "%s", utf8);
        return 0;
    }
    return MultiByteToWideChar(page, 0, utf8, -1, w, PATH_LONG) > 0 ? gdl_own_path_cp(w, cp, out, n) : -1;
}

/* The system's code page, which a program's manifest can change for itself. */
static unsigned system_page(void)
{
    DWORD page = 0;

    GetLocaleInfoW(LOCALE_SYSTEM_DEFAULT, LOCALE_IDEFAULTANSICODEPAGE | LOCALE_RETURN_NUMBER, (LPWSTR)&page,
                   sizeof page / sizeof(WCHAR));
    return page ? page : GetACP();
}

static int is_there(const char *path)
{
    return GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES;
}

/* What couldn't be copied (a file in use, a full disk), a line each, by its
 * name inside the folder: gdl_pref_rescue keeps the list for the next start. */
#define AGAIN "copy-again.txt"
static char again[32768];
static size_t top_len; /* of the misspelled folder's path, with its '\\' */

static int missed(const char *from)
{
    char line[1200];
    const char *p;
    size_t n = strlen(again);

    snprintf(line, sizeof line, "%s\n", from + top_len);
    for (p = again; (p = strstr(p, line)) != NULL; p++)
        if (p == again || p[-1] == '\n')
            return -1; /* a folder is asked for twice */
    if (strlen(line) < sizeof again - n)
        strcpy(again + n, line);
    return -1;
}

/* 0 when the list is in file, or there is none to keep. */
static int keep_list(const char *file)
{
    FILE *f;
    int bad;

    if (!again[0]) {
        DeleteFileA(file);
        return 0;
    }
    if ((f = fopen(file, "w")) == NULL)
        return -1;
    bad = fputs(again, f) < 0;
    if (fclose(f) == 0 && !bad)
        return 0;
    DeleteFileA(file);
    return -1;
}

/* One file, whole or not at all, and never over one that is there. */
static int copy_one(const char *from, const char *to)
{
    char part[1200];

    if (is_there(to))
        return 0;
    snprintf(part, sizeof part, "%s.part", to);
    if (CopyFileA(from, part, FALSE) && MoveFileExA(part, to, MOVEFILE_WRITE_THROUGH))
        return 0;
    DeleteFileA(part);
    return missed(from);
}

#define BIG (16u << 20)

/* from's files up to BIG bytes long, or the longer ones. */
static int copy_folder(const char *from, const char *to, int big, int top)
{
    char a[1200], b[1200];
    WIN32_FIND_DATAA fd;
    HANDLE h;
    int bad = 0;

    snprintf(a, sizeof a, "%s\\*", from);
    if ((h = FindFirstFileA(a, &fd)) == INVALID_HANDLE_VALUE)
        return missed(from);
    CreateDirectoryA(to, NULL);
    do {
        if (!strcmp(fd.cFileName, ".") || !strcmp(fd.cFileName, "..") ||
            (fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT))
            continue;
        snprintf(a, sizeof a, "%s\\%s", from, fd.cFileName);
        snprintf(b, sizeof b, "%s\\%s", to, fd.cFileName);
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
            bad |= copy_folder(a, b, big, 0);
        else if ((fd.nFileSizeHigh || fd.nFileSizeLow > BIG) == big && !(top && !_stricmp(fd.cFileName, "gdl.ini")))
            bad |= copy_one(a, b);
    } while (FindNextFileA(h, &fd));
    FindClose(h);
    return bad;
}

/* The list in file, tried once more: only that, so what the player has
 * deleted since stays deleted. */
static int copy_again(const char *a, const char *b, const char *file)
{
    char list[sizeof again], from[1200], to[1200], *line, *next, *p;
    FILE *f = fopen(file, "r");
    size_t got;
    int bad = 0;

    if (!f)
        return -1;
    list[got = fread(list, 1, sizeof list - 1, f)] = 0;
    fclose(f);
    for (line = list; (next = strchr(line, '\n')) != NULL; line = next + 1) {
        *next = 0;
        snprintf(from, sizeof from, "%s\\%s", a, line);
        if (!*line || !is_there(from))
            continue;
        /* The folders it is in: a full disk may have refused them too. */
        for (p = line; (p = strchr(p, '\\')) != NULL; *p++ = '\\') {
            *p = 0;
            snprintf(to, sizeof to, "%s\\%s", b, line);
            CreateDirectoryA(to, NULL);
        }
        snprintf(to, sizeof to, "%s\\%s", b, line);
        if (GetFileAttributesA(from) & FILE_ATTRIBUTE_DIRECTORY) {
            bad |= copy_folder(from, to, 0, 0);
            bad |= copy_folder(from, to, 1, 0);
        } else {
            bad |= copy_one(from, to);
        }
    }
    if (strlen(again) != got) /* fewer than were asked for */
        keep_list(file);
    return bad;
}

int gdl_pref_rescue(const char *from, const char *to)
{
    char a[1024], b[1024], ini_a[1100], ini_b[1100], saves[1100], list[1100];
    size_t n;
    int bad;

    snprintf(a, sizeof a, "%s", from);
    snprintf(b, sizeof b, "%s", to);
    for (n = strlen(a); n > 1 && (a[n - 1] == '\\' || a[n - 1] == '/');)
        a[--n] = 0;
    for (n = strlen(b); n > 1 && (b[n - 1] == '\\' || b[n - 1] == '/');)
        b[--n] = 0;
    snprintf(ini_a, sizeof ini_a, "%s\\gdl.ini", a);
    snprintf(ini_b, sizeof ini_b, "%s\\gdl.ini", b);
    snprintf(saves, sizeof saves, "%s\\U", a);
    snprintf(list, sizeof list, "%s\\" AGAIN, b);
    /* The first run made the folder with its first save: no gdl.ini yet. */
    if ((is_there(ini_b) && !is_there(list)) || !(is_there(ini_a) || is_there(saves)))
        return 0;
    again[0] = 0;
    top_len = strlen(a) + 1;
    if (is_there(list)) {
        bad = copy_again(a, b, list);
    } else {
        /* The saves before a large HD pack, and gdl.ini last: a copy cut
         * short, or with no room for the list, starts over next time. */
        bad = copy_folder(a, b, 0, 1);
        bad |= copy_folder(a, b, 1, 1);
        if (keep_list(list) == 0 && is_there(ini_a) && copy_one(ini_a, ini_b) != 0) {
            keep_list(list);
            bad = -1;
        }
    }
    fprintf(stderr, "gdl: the settings and saves in %s are copied to %s%s\n", a, b,
            bad ? ", but for some files, which are tried again at the next start (" AGAIN ")" : "");
    return bad ? -1 : 1;
}

/* SDL's path (to SDL_free) in its own form, or as it is. */
static char *owned(char *utf8)
{
    char own[1024], *copy;

    if (!utf8 || gdl_own_path(utf8, own, sizeof own) != 0 || !strcmp(own, utf8) || !(copy = SDL_strdup(own)))
        return utf8;
    SDL_free(utf8);
    return copy;
}

char *gdl_pref_path(void)
{
    static int looked;
    char *utf8 = SDL_GetPrefPath("gdl-port", "gdl"), was[1024];
    int misread;

    if (!utf8)
        return NULL;
    /* 0.9.8 handed SDL's bytes to fopen as they were. Windows let it make
     * the folder they spell only to an administrator, or on another drive;
     * what was saved there is copied to the right folder once. */
    misread = gdl_misread_path(utf8, system_page(), GetACP(), was, sizeof was) == 0;
    utf8 = owned(utf8);
    if (!looked++ && misread && strcmp(was, utf8) != 0)
        gdl_pref_rescue(was, utf8);
    return utf8;
}

char *gdl_base_path(void)
{
    return owned(SDL_GetBasePath());
}

#else

int gdl_own_path(const char *utf8, char *out, size_t n)
{
    snprintf(out, n, "%s", utf8);
    return 0;
}

char *gdl_pref_path(void)
{
    return SDL_GetPrefPath("gdl-port", "gdl");
}

char *gdl_base_path(void)
{
    return SDL_GetBasePath();
}
#endif
