/* save safety: whatever goes wrong while the game saves a slot, the last
 * whole save is still there (docs/xapi.md, "save"). The disk fills up (a
 * limit on how much a file may hold, POSIX), the game is closed after each
 * of its steps (a child process that ends there, POSIX), the save is
 * damaged or half in place, or an older version left it. */
#include "xdk/xapi.h"

#include <SDL.h>
#include <stddef.h>
#include <stdint.h>

#include "check.h"
#include "testfs.h"

#if !defined(_WIN32) && !defined(__SWITCH__)
#include <signal.h>
#include <sys/resource.h>
#include <sys/wait.h>
#endif

#define BODY 0x2A74

static const WCHAR name0[] = {'0', 0};
static unsigned char hero_a[BODY], hero_b[BODY];
static char slot_dir[GDL_PATH_MAX];

static void sign(const void *data, ULONG n, XCALCSIG_SIGNATURE *sig)
{
    HANDLE h = XCalculateSignatureBegin(0);
    XCalculateSignatureUpdate(h, data, n);
    XCalculateSignatureEnd(h, sig);
}

/* _XBOX_SaveGauntletPlayer for slot 0, stopping after `steps` of its calls
 * that change something: what it returns. */
static int game_save(const unsigned char *data, int steps)
{
    static const unsigned char meta[] = {0xFF, 0xFE, 'N', 0, 'a', 0, 'm', 0, 'e', 0, '=', 0, 'B', 0, '\r', 0, '\n', 0};
    char path[MAX_PATH], file[MAX_PATH + 16];
    XCALCSIG_SIGNATURE sig;
    DWORD put;
    HANDLE h;
    int ok = 0;

    snprintf(path, sizeof(path), "U:\\000000000030");
    if (!steps--)
        return -1;
    XDeleteSaveGame("U:\\", name0);
    if (!steps--)
        return -1;
    XCreateSaveGame("U:\\", name0, CREATE_NEW, 0, NULL, 0);
    if (!steps--)
        return -1;
    sign(data, BODY, &sig);
    snprintf(file, sizeof(file), "%s\\SaveMeta.xbx", path);
    h = CreateFileA(file, GENERIC_READ | GENERIC_WRITE, 3, NULL, OPEN_ALWAYS, 0x10000080, NULL);
    if (h == INVALID_HANDLE_VALUE)
        return 0;
    if (!steps--)
        return -1;
    WriteFile(h, meta, sizeof(meta), &put, NULL);
    if (!steps--)
        return -1;
    CloseHandle(h);
    if (!steps--)
        return -1;
    snprintf(file, sizeof(file), "%s\\Game.xsv", path);
    h = CreateFileA(file, GENERIC_READ | GENERIC_WRITE, 3, NULL, OPEN_ALWAYS, 0x10000080, NULL);
    if (h == INVALID_HANDLE_VALUE)
        return 0;
    if (!steps--)
        return -1;
    if (WriteFile(h, &sig, 20, &put, NULL)) {
        if (!steps--)
            return -1;
        ok = WriteFile(h, data, BODY, &put, NULL) != 0;
    }
    CloseHandle(h);
    return ok;
}
#define ALL 99

/* The slot as the game's menus find it: 'A', 'B', or 0 when it is empty. */
static int hero(void)
{
    static unsigned char data[BODY];
    XCALCSIG_SIGNATURE stored, sig;
    XGAME_FIND_DATA fd;
    HANDLE find, h;
    DWORD got;
    int who = 0;

    gdl_xapi_saves_changed(); /* as a game just started: nothing kept in memory */
    find = XFindFirstSaveGame("U:\\", &fd);
    if (find == INVALID_HANDLE_VALUE)
        return 0;
    XFindClose(find);
    if (strcmp(fd.szSaveGameDirectory, "U:\\000000000030\\") != 0)
        return 0;
    h = CreateFileA("U:\\000000000030\\Game.xsv", GENERIC_READ | GENERIC_WRITE, 3, NULL, OPEN_EXISTING, 0x10000080,
                    NULL);
    if (h == INVALID_HANDLE_VALUE)
        return 0;
    if (ReadFile(h, &stored, 20, &got, NULL) && got == 20 && ReadFile(h, data, BODY, &got, NULL) && got == BODY) {
        sign(data, BODY, &sig);
        if (memcmp(&sig, &stored, 20) == 0)
            who = memcmp(data, hero_a, BODY) == 0 ? 'A' : memcmp(data, hero_b, BODY) == 0 ? 'B' : '?';
    }
    CloseHandle(h);
    return who;
}

static void in_slot(char *out, const char *name)
{
    snprintf(out, GDL_PATH_MAX + 32, "%s/%s", slot_dir, name);
}

/* Slot 0 as a file with a whole save (or, cut, half of one). */
static void put(const char *path, const unsigned char *data, int cut)
{
    unsigned char xsv[20 + BODY];
    XCALCSIG_SIGNATURE sig;

    sign(data, BODY, &sig);
    memcpy(xsv, &sig, 20);
    memcpy(xsv + 20, data, BODY);
    test_write(path, xsv, cut ? sizeof(xsv) / 2 : sizeof(xsv));
}

static void fresh_slot(void)
{
    char p[GDL_PATH_MAX + 32];

    gdl_host_remove_tree(slot_dir);
    snprintf(p, sizeof(p), "%s.old", slot_dir);
    gdl_host_remove_tree(p);
    gdl_host_mkdirs(slot_dir);
    gdl_xapi_saves_changed();
}

#if !defined(_WIN32) && !defined(__SWITCH__)
/* No file may grow past n bytes: what a write past it gets is an error, as
 * on a full disk. 0: no limit. */
static void disk_holds(rlim_t n)
{
    struct rlimit r;

    getrlimit(RLIMIT_FSIZE, &r);
    r.rlim_cur = n ? n : r.rlim_max;
    CHECK_EQ(setrlimit(RLIMIT_FSIZE, &r), 0);
}

static void full_disk(void)
{
    static const rlim_t room[] = {1, 19, 21, 4096, 8192, 20 + BODY - 1};

    signal(SIGXFSZ, SIG_IGN);
    for (size_t i = 0; i < sizeof(room) / sizeof(room[0]); i++) {
        fresh_slot();
        CHECK_EQ(game_save(hero_a, ALL), 1);
        CHECK_EQ(hero(), 'A');
        /* The player is told, and tries again, and again. */
        disk_holds(room[i]);
        for (int t = 0; t < 3; t++) {
            CHECK_EQ(game_save(hero_b, ALL), 0);
            CHECK_EQ(hero(), 'A');
        }
        disk_holds(0);
        CHECK_EQ(hero(), 'A');
        CHECK_EQ(game_save(hero_b, ALL), 1);
        CHECK_EQ(hero(), 'B');
    }
}

/* The game closed after each step of a save, twice in a row. */
static void closed(void)
{
    for (int steps = 0; steps < 9; steps++) {
        fresh_slot();
        CHECK_EQ(game_save(hero_a, ALL), 1);
        for (int t = 0; t < 2; t++) {
            int st = 0;
            pid_t pid = fork();
            if (pid == 0) {
                game_save(hero_b, steps);
                _exit(0);
            }
            CHECK(pid > 0 && waitpid(pid, &st, 0) == pid && WIFEXITED(st));
            CHECK_EQ(hero(), steps < 8 ? 'A' : 'B');
        }
        CHECK_EQ(game_save(hero_b, ALL), 1);
        CHECK_EQ(hero(), 'B');
    }
}
#endif

/* Files a cut-off or a bad card left. */
static void left_behind(void)
{
    char file[GDL_PATH_MAX + 32], tmp[GDL_PATH_MAX + 32], bak[GDL_PATH_MAX + 32], old[GDL_PATH_MAX + 32];

    in_slot(file, "Game.xsv");
    in_slot(tmp, "Game.xsv.tmp");
    in_slot(bak, "Game.xsv.bak");

    /* Between the two renames: the new save is whole, so it is the one. */
    fresh_slot();
    put(bak, hero_a, 0);
    put(tmp, hero_b, 0);
    CHECK_EQ(hero(), 'B');
    CHECK(gdl_host_is_file(file));

    /* The new one half written: the one before. */
    fresh_slot();
    put(bak, hero_a, 0);
    put(tmp, hero_b, 1);
    CHECK_EQ(hero(), 'A');

    /* The save itself damaged: the one before, and saving again keeps that
     * one as the backup, not the damaged one. */
    fresh_slot();
    put(file, hero_b, 1);
    put(bak, hero_a, 0);
    CHECK_EQ(hero(), 'A');
    CHECK_EQ(game_save(hero_b, ALL), 1);
    CHECK_EQ(hero(), 'B');
    remove(file);
    CHECK_EQ(hero(), 'A');

    /* Zeros, as some cards leave after a power cut; longer than a save. */
    fresh_slot();
    {
        static const unsigned char zeros[70000];
        put(bak, hero_a, 0);
        test_write(file, zeros, 20 + BODY);
        CHECK_EQ(hero(), 'A');
        test_write(file, zeros, 0);
        CHECK_EQ(hero(), 'A');
        test_write(file, zeros, sizeof(zeros));
        CHECK_EQ(hero(), 'A');
        CHECK_EQ(game_save(hero_b, ALL), 1);
        CHECK_EQ(hero(), 'B');
    }

    /* Nothing whole left: an empty slot. Cut to nothing, its reads fail, or
     * the game would keep the character of the slot it read before. */
    fresh_slot();
    test_write(file, "", 0);
    CHECK_EQ(hero(), 0);
    for (int i = 0; i < 2; i++) { /* read, then from memory */
        unsigned char b[20];
        DWORD got;
        HANDLE h = CreateFileA("U:\\000000000030\\Game.xsv", GENERIC_READ | GENERIC_WRITE, 3, NULL, OPEN_EXISTING,
                               0x10000080, NULL);
        CHECK(h != INVALID_HANDLE_VALUE);
        CHECK(!ReadFile(h, b, 20, &got, NULL));
        CloseHandle(h);
    }

    /* 0.9.8, closed or out of space after it moved the slot to .old. */
    fresh_slot();
    snprintf(old, sizeof(old), "%s.old", slot_dir);
    gdl_host_mkdirs(old);
    snprintf(old, sizeof(old), "%s.old/Game.xsv", slot_dir);
    put(old, hero_a, 0);
    CHECK_EQ(hero(), 'A');
    put(old, hero_a, 0);
    put(file, hero_b, 1);
    CHECK_EQ(hero(), 'A');
}

int main(void)
{
    char p[GDL_PATH_MAX + 32];

    test_make_root("xapi-save-safety");
    snprintf(p, sizeof(p), "%s/user", test_root);
    test_setenv("GDL_USER_DIR", p);
    snprintf(slot_dir, sizeof(slot_dir), "%s/user/U/000000000030", test_root);
    for (int i = 0; i < BODY; i++) {
        hero_a[i] = (unsigned char)(i * 31 + 5);
        hero_b[i] = (unsigned char)(i * 17 + 9);
    }
    left_behind();
#if !defined(_WIN32) && !defined(__SWITCH__)
    closed();
    full_disk();
#endif
    if (gdl_host_remove_tree(test_root) != 0)
        fprintf(stderr, "couldn't remove %s\n", test_root);
    return check_result("xapi_save_safety");
}
