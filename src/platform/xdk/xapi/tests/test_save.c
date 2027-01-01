/* save: create, find and delete round trip the way the game does it, the
 * folder names, SaveMeta.xbx, signatures and the free-space check. */
#include "xdk/xapi.h"

#include <SDL.h>
#include <stddef.h>
#include <stdint.h>

#include "check.h"
#include "testfs.h"

static const WCHAR name0[] = {'0', 0}, name1[] = {'1', 0};

static int wide_eq(LPCWSTR w, const char *s)
{
    while (*s)
        if (*w++ != (WCHAR)(unsigned char)*s++)
            return 0;
    return *w == 0;
}

static void sign(const void *data, ULONG n, XCALCSIG_SIGNATURE *sig)
{
    HANDLE h = XCalculateSignatureBegin(0);
    CHECK(h != INVALID_HANDLE_VALUE);
    CHECK_EQ(XCalculateSignatureUpdate(h, data, n), ERROR_SUCCESS);
    CHECK_EQ(XCalculateSignatureEnd(h, sig), ERROR_SUCCESS);
}

/* What _XBOX_SaveGauntletPlayer does for one slot. */
static void game_save(const WCHAR *slot, const char *player, const unsigned char *data, ULONG n)
{
    char path[MAX_PATH], file[MAX_PATH];
    WCHAR meta[64];
    static const WCHAR fmt[] = {'%', 'l', 'c', 'N', 'a', 'm', 'e', '=', '%', 'h', 's', '\r', '\n', 0};
    XCALCSIG_SIGNATURE sig;
    DWORD put;
    HANDLE h;

    XDeleteSaveGame("U:\\", slot);
    CHECK_EQ(XCreateSaveGame("U:\\", slot, CREATE_NEW, 0, path, MAX_PATH), ERROR_SUCCESS);
    wsprintfW(meta, fmt, 0xFEFF, player);
    sign(data, n, &sig);
    snprintf(file, sizeof(file), "%sSaveMeta.xbx", path);
    h = CreateFileA(file, GENERIC_READ | GENERIC_WRITE, 3, NULL, OPEN_ALWAYS, 0x10000080, NULL);
    CHECK(h != INVALID_HANDLE_VALUE);
    CHECK(WriteFile(h, meta, (DWORD)lstrlenW(meta) * 2, &put, NULL));
    CloseHandle(h);
    lstrcpyA(file, path);
    lstrcatA(file, "Game.xsv");
    h = CreateFileA(file, GENERIC_READ | GENERIC_WRITE, 3, NULL, OPEN_ALWAYS, 0x10000080, NULL);
    CHECK(h != INVALID_HANDLE_VALUE);
    CHECK(WriteFile(h, &sig, 20, &put, NULL) && put == 20);
    CHECK(WriteFile(h, data, n, &put, NULL) && put == n);
    CloseHandle(h);
}

/* What _XBOX_LoadGauntletPlayer does: find the folder, check the
 * signature. */
static int game_load(const char *want_dir, unsigned char *data, ULONG n)
{
    XGAME_FIND_DATA fd;
    XCALCSIG_SIGNATURE stored, sig;
    char file[MAX_PATH];
    HANDLE find, h;
    DWORD got;
    int ok = 0;

    find = XFindFirstSaveGame("U:\\", &fd);
    if (find == INVALID_HANDLE_VALUE)
        return 0;
    while (strcmp(fd.szSaveGameDirectory, want_dir) != 0)
        if (!XFindNextSaveGame(find, &fd)) {
            XFindClose(find);
            return 0;
        }
    snprintf(file, sizeof(file), "%sGame.xsv", fd.szSaveGameDirectory);
    h = CreateFileA(file, GENERIC_READ | GENERIC_WRITE, 3, NULL, OPEN_EXISTING, 0x10000080, NULL);
    if (h != INVALID_HANDLE_VALUE && ReadFile(h, &stored, 20, &got, NULL) &&
        ReadFile(h, data, n, &got, NULL)) {
        sign(data, n, &sig);
        ok = memcmp(&sig, &stored, 20) == 0;
    }
    CloseHandle(h);
    XFindClose(find);
    return ok;
}

/* What the game's load and save menus do every frame they are up
 * (select.5.c, setup_file_entries -> XBOX_LoadSaveGameList): list the
 * saves, and load each one in full (its own list, then Game.xsv opened
 * read-write). */
static void menu_frame(unsigned char *data, ULONG n)
{
    XGAME_FIND_DATA fd;
    HANDLE find = XFindFirstSaveGame("U:\\", &fd);

    if (find == INVALID_HANDLE_VALUE)
        return;
    do {
        char dir[MAX_PATH];
        snprintf(dir, sizeof(dir), "%s", fd.szSaveGameDirectory);
        game_load(dir, data, n);
    } while (XFindNextSaveGame(find, &fd));
    XFindClose(find);
}

/* xapi_save bench [frames]: eight saves, the menu's frame timed. */
static int bench(int frames, unsigned char *data, ULONG n)
{
    static const WCHAR names[8][2] = {{'0', 0}, {'1', 0}, {'2', 0}, {'3', 0},
                                      {'4', 0}, {'5', 0}, {'6', 0}, {'7', 0}};
    uint64_t t0, worst = 0, total = 0;

    for (int i = 0; i < 8; i++)
        game_save(names[i], "ARCHER", data, n);
    menu_frame(data, n);
    for (int f = 0; f < frames; f++) {
        t0 = SDL_GetPerformanceCounter();
        menu_frame(data, n);
        t0 = SDL_GetPerformanceCounter() - t0;
        total += t0;
        if (t0 > worst)
            worst = t0;
    }
    printf("menu frame, 8 saves: %.3f ms average, %.3f ms worst over %d frames\n",
           1000.0 * (double)total / (double)frames / (double)SDL_GetPerformanceFrequency(),
           1000.0 * (double)worst / (double)SDL_GetPerformanceFrequency(), frames);
    return 0;
}

int main(int argc, char **argv)
{
    char p[GDL_PATH_MAX], dir[13], path[MAX_PATH];
    unsigned char data[0x2A74], back[0x2A74];
    XGAME_FIND_DATA fd;
    XCALCSIG_SIGNATURE sig, sig2;
    ULARGE_INTEGER freeb, total, totalfree;
    HANDLE find;
    int r;

#if GDL_PTR32
    GDL_STATIC_ASSERT(offsetof(XGAME_FIND_DATA, szSaveGameDirectory) == 0x140, "find dir");
    GDL_STATIC_ASSERT(offsetof(XGAME_FIND_DATA, szSaveGameName) == 0x244, "find name");
#endif
    test_make_root("xapi-save");
    snprintf(p, sizeof(p), "%s/user", test_root);
    test_setenv("GDL_USER_DIR", p);
    /* Anywhere in the arguments: the Switch's launcher puts its own first. */
    for (int i = 1; i < argc; i++)
        if (strcmp(argv[i], "bench") == 0) {
            int frames = i + 1 < argc ? atoi(argv[i + 1]) : 0;
            for (int k = 0; k < (int)sizeof(data); k++)
                data[k] = (unsigned char)(k * 31 + 5);
            r = bench(frames > 0 ? frames : 200, data, sizeof(data));
            gdl_host_remove_tree(test_root);
            return r;
        }

    /* Folder names: the game's slot names give the paths it builds. */
    gdl_save_dir_name(name0, dir);
    CHECK(strcmp(dir, "000000000030") == 0);
    {
        static const WCHAR ab[] = {'A', 'B', 0}, longer[] = {'A', 'r', 'c', 'h', 'e', 'r', 0};
        gdl_save_dir_name(ab, dir);
        CHECK(strcmp(dir, "000000410042") == 0);
        gdl_save_dir_name(longer, dir);
        CHECK(dir[0] >= '8' && strlen(dir) == 12);
    }

    /* SHA-1 test vectors (FIPS 180), and in pieces. */
    {
        static const unsigned char abc_sig[20] = {0xA9, 0x99, 0x3E, 0x36, 0x47, 0x06, 0x81,
                                                  0x6A, 0xBA, 0x3E, 0x25, 0x71, 0x78, 0x50,
                                                  0xC2, 0x6C, 0x9C, 0xD0, 0xD8, 0x9D};
        static const unsigned char empty_sig[20] = {0xDA, 0x39, 0xA3, 0xEE, 0x5E, 0x6B, 0x4B,
                                                    0x0D, 0x32, 0x55, 0xBF, 0xEF, 0x95, 0x60,
                                                    0x18, 0x90, 0xAF, 0xD8, 0x07, 0x09};
        HANDLE h;
        sign("abc", 3, &sig);
        CHECK(memcmp(sig.Signature, abc_sig, 20) == 0);
        sign("", 0, &sig);
        CHECK(memcmp(sig.Signature, empty_sig, 20) == 0);
        for (int i = 0; i < (int)sizeof(data); i++)
            data[i] = (unsigned char)(i * 31 + 5);
        sign(data, sizeof(data), &sig);
        h = XCalculateSignatureBegin(XCALCSIG_FLAG_NON_ROAMABLE);
        XCalculateSignatureUpdate(h, data, 1000);
        XCalculateSignatureUpdate(h, data + 1000, sizeof(data) - 1000);
        XCalculateSignatureEnd(h, &sig2);
        CHECK(memcmp(&sig, &sig2, 20) == 0);
    }

    /* Nothing saved yet. */
    CHECK(XFindFirstSaveGame("U:\\", &fd) == INVALID_HANDLE_VALUE);
    CHECK_EQ(GetLastError(), ERROR_NO_MORE_FILES);
    CHECK_EQ(XDeleteSaveGame("U:\\", name0), ERROR_PATH_NOT_FOUND);

    /* Create: the path, and CREATE_NEW on an existing save. */
    CHECK_EQ(XCreateSaveGame("U:\\", name1, CREATE_NEW, 0, path, MAX_PATH), ERROR_SUCCESS);
    CHECK(strcmp(path, "U:\\000000000031\\") == 0);
    CHECK_EQ(XCreateSaveGame("U:\\", name1, CREATE_NEW, 0, path, MAX_PATH), ERROR_ALREADY_EXISTS);
    CHECK_EQ(XCreateSaveGame("U:\\", name1, OPEN_EXISTING, 0, path, 4), ERROR_INSUFFICIENT_BUFFER);
    CHECK_EQ(XCreateSaveGame("U:\\", name0, OPEN_EXISTING, 0, path, MAX_PATH), ERROR_PATH_NOT_FOUND);
    CHECK_EQ(XCreateSaveGame("U:", name0, CREATE_NEW, 0, path, MAX_PATH), ERROR_INVALID_PARAMETER);

    /* XCreateSaveGame's own SaveMeta.xbx names the save. */
    find = XFindFirstSaveGame("U:\\", &fd);
    CHECK(find != INVALID_HANDLE_VALUE);
    CHECK(strcmp(fd.szSaveGameDirectory, "U:\\000000000031\\") == 0);
    CHECK(strcmp(fd.wfd.cFileName, "000000000031") == 0);
    CHECK(fd.wfd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY);
    CHECK(wide_eq(fd.szSaveGameName, "1"));
    CHECK(!XFindNextSaveGame(find, &fd));
    CHECK(XFindClose(find));
    CHECK(!XFindClose(find));

    /* The game's round trip, two slots, in sorted order. */
    game_save(name0, "ARCHER", data, sizeof(data));
    game_save(name1, "VALKYRIE", data, sizeof(data));
    memset(back, 0, sizeof(back));
    CHECK(game_load("U:\\000000000030\\", back, sizeof(back)));
    CHECK(memcmp(back, data, sizeof(data)) == 0);
    CHECK(game_load("U:\\000000000031\\", back, sizeof(back)));
    /* The load opens Game.xsv read-write and only reads: no working copy,
     * no backup, nothing written (file.c, save_unwritten). Loaded again
     * the bytes come from memory, and still check out. */
    snprintf(p, sizeof(p), "%s/user/U/000000000031/Game.xsv.bak", test_root);
    CHECK(!gdl_host_is_file(p));
    snprintf(p, sizeof(p), "%s/user/U/000000000031/Game.xsv.tmp", test_root);
    CHECK(!gdl_host_is_file(p));
    CHECK(game_load("U:\\000000000031\\", back, sizeof(back)));
    CHECK(memcmp(back, data, sizeof(data)) == 0);
    find =XFindFirstSaveGame("u:\\", &fd);
    CHECK(strcmp(fd.szSaveGameDirectory, "U:\\000000000030\\") == 0);
    CHECK(wide_eq(fd.szSaveGameName, "ARCHER"));
    CHECK(XFindNextSaveGame(find, &fd));
    CHECK(strcmp(fd.szSaveGameDirectory, "U:\\000000000031\\") == 0);
    CHECK(wide_eq(fd.szSaveGameName, "VALKYRIE"));
    CHECK(!XFindNextSaveGame(find, &fd));
    XFindClose(find);

    /* A tampered save no longer loads: the one before it does, here the
     * same character (its slot was saved once before). */
    game_save(name0, "ARCHER", data, sizeof(data));
    {
        HANDLE h = CreateFileA("U:\\000000000030\\Game.xsv", GENERIC_WRITE, 0, NULL, OPEN_EXISTING,
                               0, NULL);
        DWORD put;
        SetFilePointer(h, 100, NULL, FILE_BEGIN);
        WriteFile(h, "x", 1, &put, NULL);
        CloseHandle(h);
        memset(back, 0, sizeof(back));
        CHECK(game_load("U:\\000000000030\\", back, sizeof(back)));
        CHECK(memcmp(back, data, sizeof(data)) == 0);
        /* With no whole copy left, it is an empty slot. */
        snprintf(p, sizeof(p), "%s/user/U/000000000030/Game.xsv.bak", test_root);
        remove(p);
        gdl_xapi_saves_changed();
        CHECK(!game_load("U:\\000000000030\\", back, sizeof(back)));
    }

    /* Delete both: gone from the game's view, still on the disk until they
     * are saved again (tests/test_save_safety.c). */
    CHECK_EQ(XDeleteSaveGame("U:\\", name0), ERROR_SUCCESS);
    CHECK_EQ(XDeleteSaveGame("U:\\", name0), ERROR_PATH_NOT_FOUND);
    CHECK_EQ(XDeleteSaveGame("U:\\", name1), ERROR_SUCCESS);
    CHECK(XFindFirstSaveGame("U:\\", &fd) == INVALID_HANDLE_VALUE);
    CHECK_EQ(XCreateSaveGame("U:\\", name1, OPEN_EXISTING, 0, NULL, 0), ERROR_PATH_NOT_FOUND);
    snprintf(p, sizeof(p), "%s/user/U/000000000031/Game.xsv", test_root);
    CHECK(gdl_host_is_file(p));
    /* A longer name before leaves nothing of itself in SaveMeta.xbx. */
    game_save(name1, "BO", data, sizeof(data));
    snprintf(p, sizeof(p), "%s/user/U/000000000031/SaveMeta.xbx", test_root);
    {
        FILE *f = fopen(p, "rb");
        CHECK(f != NULL);
        if (f) {
            CHECK_EQ(gdl_host_size(f), 2 * (1 + 5 + 2 + 2));
            fclose(f);
        }
    }

    /* Free space: fixed, enough for the game's 7 blocks, overridable. */
    CHECK(GetDiskFreeSpaceExA("U:\\", &freeb, &total, &totalfree));
    CHECK_EQ(freeb.QuadPart, 1ull << 30);
    CHECK_EQ(total.QuadPart, 8ull << 30);
    CHECK(freeb.QuadPart >= 0x1C000);
    test_setenv("GDL_DISK_FREE", "4096");
    CHECK(GetDiskFreeSpaceExA("U:\\", &freeb, NULL, NULL));
    CHECK_EQ(freeb.QuadPart, 4096);

    r = check_result("xapi_save");
    if (gdl_host_remove_tree(test_root) != 0)
        fprintf(stderr, "couldn't remove %s\n", test_root);
    return r;
}
