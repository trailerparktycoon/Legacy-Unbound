/* SDL's folders as fopen takes them (gdl_own_path.h): plain ASCII paths come
 * out byte for byte; on Windows a file written in a folder with an accented,
 * Cyrillic or Japanese name lands in that folder; and what an older release
 * saved in the misspelled one is copied once, over nothing. argv[1] is a
 * folder to work in. */
#include "gdl_own_path.h"

#include <SDL.h>
#include <stdio.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

static int failures;

static void check(int ok, const char *what)
{
    printf("%s: %s\n", ok ? "ok" : "FAIL", what);
    if (!ok)
        failures++;
}

static void same(const char *path, const char *what)
{
    char out[4096];

    memset(out, '#', sizeof out);
    check(gdl_own_path(path, out, sizeof out) == 0 && strcmp(out, path) == 0, what);
}

#ifdef _WIN32
static void put(const char *path, const char *text)
{
    FILE *f = fopen(path, "wb");

    if (!f || fputs(text, f) < 0)
        check(0, path);
    if (f)
        fclose(f);
}

static int holds(const char *path, const char *text)
{
    char got[64];
    FILE *f = fopen(path, "rb");
    size_t n;

    if (!f)
        return 0;
    n = fread(got, 1, sizeof got - 1, f);
    fclose(f);
    got[n] = 0;
    return strcmp(got, text) == 0;
}

static int there(const char *path)
{
    return GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES;
}

/* A file written through gdl_own_path's name for dir\leaf is in it. */
static void lands(const wchar_t *work, const wchar_t *leaf, const char *what)
{
    wchar_t dir[1024], file[1100], brief[1100];
    char utf8[2048], own[2048], path[2100];
    int there;

    swprintf(dir, 1024, L"%ls\\%ls", work, leaf);
    swprintf(file, 1100, L"%ls\\saved.txt", dir);
    CreateDirectoryW(dir, NULL);
    DeleteFileW(file);
    WideCharToMultiByte(CP_UTF8, 0, dir, -1, utf8, sizeof utf8, NULL, NULL);
    if (gdl_own_path(utf8, own, sizeof own) != 0) {
        /* A disk may keep no short names (fsutil 8dot3name). */
        there = GetShortPathNameW(dir, brief, 1100) > 0 && wcscmp(brief, dir) != 0;
        check(!there && strcmp(own, utf8) == 0, what);
        printf("skipped: no short name for it on this disk\n");
        return;
    }
    snprintf(path, sizeof path, "%s/saved.txt", own);
    put(path, "here");
    check(GetFileAttributesW(file) != INVALID_FILE_ATTRIBUTES && holds(path, "here"), what);
    /* As gdl_xapi_user_dir spells it. */
    for (char *s = own; *s; s++)
        if (*s == '\\')
            *s = '/';
    snprintf(path, sizeof path, "%s/saved.txt", own);
    check(holds(path, "here"), "and again with forward slashes");
}

/* A file whose path is past Windows' 260 letters opens by its short name. */
static void deep(const wchar_t *work)
{
    wchar_t path[1024];
    char utf8[2048], own[2048];
    size_t n;
    HANDLE h;

    wcscpy(path, L"\\\\?\\");
    GetFullPathNameW(work, 600, path + 4, NULL);
    for (int i = 0; i < 5; i++) {
        n = wcslen(path);
        path[n++] = L'\\';
        wmemset(path + n, L'd', 60);
        path[n + 60] = 0;
        CreateDirectoryW(path, NULL);
    }
    wcscat(path, L"\\my disc image.iso");
    h = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    check(h != INVALID_HANDLE_VALUE && WriteFile(h, "here", 4, &(DWORD){0}, NULL), "a file 300 letters down");
    CloseHandle(h);
    WideCharToMultiByte(CP_UTF8, 0, path + 4, -1, utf8, sizeof utf8, NULL, NULL);
    if (gdl_own_path(utf8, own, sizeof own) == 0)
        check(strlen(own) < MAX_PATH && holds(own, "here"), "opens by its short name");
    else
        printf("skipped: no short name for it on this disk\n");
    /* git can't delete a folder that has such a path in it. */
    DeleteFileW(path);
    for (int i = 0; i < 5; i++) {
        *wcsrchr(path, L'\\') = 0;
        RemoveDirectoryW(path);
    }
    check(GetFileAttributesW(path) == INVALID_FILE_ATTRIBUTES, "and none of it is left");
}

static void in_cp(const wchar_t *path, unsigned cp, const char *want, const char *what)
{
    char out[256];
    int r = gdl_own_path_cp(path, cp, out, sizeof out);

    check(want ? r == 0 && strcmp(out, want) == 0 : r != 0, what);
}

static void code_pages(void)
{
    static const wchar_t west[] = L"D:\\Jeux\\L\x00E9gende", east[] = L"D:\\\x0418\x0433\x0440\x044B",
                         game[] = L"D:\\\x30B2\x30FC\x30E0", soft[] = L"D:\\\x30BD\x30D5\x30C8";

    in_cp(west, 1252, "D:\\Jeux\\L\xE9gende", "an accented name in the western code page");
    in_cp(west, 1251, NULL, "not in the Cyrillic one, nor by a look-alike letter");
    in_cp(east, 1251, "D:\\\xC8\xE3\xF0\xFB", "a Cyrillic name in its own code page");
    in_cp(east, 1252, NULL, "not in the western one");
    in_cp(game, 932, "D:\\\x83\x51\x81\x5B\x83\x80", "a Japanese name in its own code page");
    in_cp(soft, 932, NULL, "not one whose letter ends in a backslash's byte");
    in_cp(west, CP_UTF8, "D:\\Jeux\\L\xC3\xA9gende", "UTF-8 as the code page keeps SDL's bytes");
    in_cp(soft, CP_UTF8, "D:\\\xE3\x82\xBD\xE3\x83\x95\xE3\x83\x88", "Japanese too");
}

static void misread(const char *utf8, unsigned page, unsigned cp, const char *want, const char *what)
{
    char out[256];

    check(gdl_misread_path(utf8, page, cp, out, sizeof out) == 0 && strcmp(out, want) == 0, what);
}

/* The folder to rescue saves from. */
static void misspelled(void)
{
    static const char jose[] = "C:\\Jos\xC3\xA9\\gdl\\", game[] = "C:\\\xE3\x82\xB2\\gdl\\";

    misread(jose, 1252, 1252, jose, "0.9.8's folder is spelled with SDL's own bytes");
    misread(jose, 1252, CP_UTF8, "C:\\Jos\xC3\x83\xC2\xA9\\gdl\\", "and found by a program that runs in UTF-8");
    misread(game, 1252, CP_UTF8, "C:\\\xC3\xA3\xE2\x80\x9A\xC2\xB2\\gdl\\", "Japanese too");
    misread("C:\\Joe\\gdl\\", 1252, CP_UTF8, "C:\\Joe\\gdl\\", "a plain name is the same folder");
}

static void rescue(const char *work)
{
    char from[1024], to[1024], p[1200];
    static const char *const made[] = {"gdl.ini", "U\\AB12\\Game.xsv", "T\\GameOptions.opt", "hd-textures.gtp"};
    static const char *const dirs[] = {"", "\\U", "\\U\\AB12", "\\T"};
    FILE *f;
    int i;

    snprintf(from, sizeof from, "%s\\rescue-from", work);
    snprintf(to, sizeof to, "%s\\rescue-to", work);
    for (i = 0; i < 4; i++) {
        snprintf(p, sizeof p, "%s\\%s", to, made[i]);
        DeleteFileA(p);
        snprintf(p, sizeof p, "%s%s", from, dirs[i]);
        CreateDirectoryA(p, NULL);
    }
    CreateDirectoryA(to, NULL);
    snprintf(p, sizeof p, "%s\\gdl.ini", from);
    DeleteFileA(p);
    snprintf(p, sizeof p, "%s\\T", from);
    check(gdl_pref_rescue(p, to) == 0, "a folder without settings or saves isn't one to copy");
    snprintf(p, sizeof p, "%s\\U\\AB12\\Game.xsv", from);
    put(p, "old save");
    snprintf(p, sizeof p, "%s\\U\\AB12\\Game.xsv", to);
    check(gdl_pref_rescue(from, to) == 1 && holds(p, "old save"), "saves without a gdl.ini, from a single run, are");
    DeleteFileA(p);
    snprintf(p, sizeof p, "%s\\gdl.ini", from);
    put(p, "old settings");
    snprintf(p, sizeof p, "%s\\T\\GameOptions.opt", from);
    put(p, "old options");
    snprintf(p, sizeof p, "%s\\hd-textures.gtp", from);
    f = fopen(p, "wb");
    check(f && fseek(f, 17 << 20, SEEK_SET) == 0 && fputc(1, f) == 1 && fclose(f) == 0, "a large file to copy");

    /* With SDL's trailing separators, and a newer save already there. */
    snprintf(p, sizeof p, "%s\\T", to);
    CreateDirectoryA(p, NULL);
    snprintf(p, sizeof p, "%s\\T\\GameOptions.opt", to);
    put(p, "new options");
    strcat(from, "\\");
    strcat(to, "\\");
    check(gdl_pref_rescue(from, to) == 1, "the misspelled folder is copied");
    snprintf(p, sizeof p, "%sgdl.ini", to);
    check(holds(p, "old settings"), "its settings");
    snprintf(p, sizeof p, "%sU\\AB12\\Game.xsv", to);
    check(holds(p, "old save"), "its saves");
    snprintf(p, sizeof p, "%shd-textures.gtp", to);
    check(GetFileAttributesA(p) != INVALID_FILE_ATTRIBUTES, "its large files");
    snprintf(p, sizeof p, "%sT\\GameOptions.opt", to);
    check(holds(p, "new options"), "a file already in the right folder stays");
    snprintf(p, sizeof p, "%sU\\AB12\\Game.xsv", from);
    check(holds(p, "old save"), "and the misspelled folder keeps its own");

    snprintf(p, sizeof p, "%sU\\AB12\\Game.xsv", to);
    put(p, "newer save");
    check(gdl_pref_rescue(from, to) == 0 && holds(p, "newer save"), "never a second time");
}

/* A save another program holds at the first start is copied at the next, and
 * nothing the player has deleted in between comes back. */
static void rescue_again(const char *work)
{
    char from[1024], to[1024], held[1200], a[1200], b[1200], ini[1200], list[1200];
    static const char *const made[] = {"gdl.ini", "copy-again.txt", "U\\A\\Game.xsv", "U\\B\\Game.xsv"};
    static const char *const dirs[] = {"", "\\U", "\\U\\A", "\\U\\B"};
    HANDLE h;
    int i;

    snprintf(from, sizeof from, "%s\\again-from", work);
    snprintf(to, sizeof to, "%s\\again-to", work);
    for (i = 0; i < 4; i++) {
        snprintf(a, sizeof a, "%s\\%s", to, made[i]);
        DeleteFileA(a);
        snprintf(a, sizeof a, "%s%s", from, dirs[i]);
        CreateDirectoryA(a, NULL);
    }
    CreateDirectoryA(to, NULL);
    snprintf(ini, sizeof ini, "%s\\gdl.ini", from);
    put(ini, "old settings");
    snprintf(held, sizeof held, "%s\\U\\A\\Game.xsv", from);
    put(held, "save A");
    snprintf(b, sizeof b, "%s\\U\\B\\Game.xsv", from);
    put(b, "save B");
    h = CreateFileA(held, GENERIC_READ, 0, NULL, OPEN_EXISTING, 0, NULL);
    snprintf(a, sizeof a, "%s\\U\\A\\Game.xsv", to);
    snprintf(b, sizeof b, "%s\\U\\B\\Game.xsv", to);
    snprintf(ini, sizeof ini, "%s\\gdl.ini", to);
    snprintf(list, sizeof list, "%s\\copy-again.txt", to);
    check(h != INVALID_HANDLE_VALUE && gdl_pref_rescue(from, to) == -1, "a save in use isn't copied");
    check(!there(a) && holds(b, "save B") && holds(ini, "old settings"), "the rest is");
    check(holds(list, "U\\A\\Game.xsv\r\n"), "and it is noted for the next start");
    DeleteFileA(b); /* by the player */
    check(gdl_pref_rescue(from, to) == -1 && !there(a) && there(list), "still in use: noted again");
    CloseHandle(h);
    snprintf(ini, sizeof ini, "%s\\U\\A", to);
    check(RemoveDirectoryA(ini), "nor its folder, as on a full disk");
    check(gdl_pref_rescue(from, to) == 1 && holds(a, "save A"), "free again: copied");
    check(!there(b), "what the player deleted since stays deleted");
    check(!there(list) && gdl_pref_rescue(from, to) == 0, "and that was the last time");
}
#endif

int main(int argc, char **argv)
{
    char longer[400], *p;

    same("C:\\Users\\user\\AppData\\Roaming\\gdl-port\\gdl\\", "a plain path is the same bytes");
    same("C:\\Program Files (x86)\\Legacy Unbound\\", "spaces and brackets too");
    same("\\\\server\\share\\Legacy Unbound\\", "and a share");
    same("/home/user/.local/share/gdl-port/gdl/", "and a Linux one");
    same("", "and none");
    memset(longer, 'a', sizeof longer);
    memcpy(longer, "C:\\", 3);
    longer[259] = 0;
    same(longer, "and the longest Windows takes");
    p = gdl_base_path();
    check(p && *p, "the program's own folder is found");
    SDL_free(p);
#ifdef _WIN32
    code_pages();
    misspelled();
    if (argc > 1) {
        wchar_t work[1024];
        MultiByteToWideChar(CP_ACP, 0, argv[1], -1, work, 1024);
        for (wchar_t *w = work; *w; w++)
            if (*w == L'/')
                *w = L'\\';
        lands(work, L"L\x00E9gendes", "a file saved in a folder with an accented name");
        lands(work, L"\x0418\x0433\x0440\x044B", "a file saved in a folder with a Cyrillic name");
        lands(work, L"\x30BD\x30D5\x30C8", "a file saved in a folder with a Japanese name");
        deep(work);
        rescue(argv[1]);
        rescue_again(argv[1]);
    }
#else
    (void)argc;
    (void)argv;
    same("/srv/l\xC3\xA9gendes/", "a Linux or Mac path keeps its letters");
#endif
    printf("own_path: %s\n", failures ? "FAIL" : "PASS");
    return failures != 0;
}
