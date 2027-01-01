/* A full disk: a save that can't be written in whole leaves the character it
 * was to replace, however often it is tried, and the game hears of it. The
 * disk isn't really full. Windows refuses what another handle has locked
 * (refuse_win.c), the other systems what lies past RLIMIT_FSIZE. */
#include "xdk/xapi.h"

#include <stdint.h>

#include "../savestore.h"
#include "check.h"
#include "testfs.h"

#define BODY 0x2A74 /* a character, after its 20 bytes of signature */
#define WHOLE (20 + BODY)
#define SLOT "000000000030"

static const WCHAR slot[] = {'0', 0};
static char slot_dir[GDL_PATH_MAX];

#ifdef _WIN32
void *refuse_begin(const char *path, unsigned from);
void refuse_end(void *h);
static void *held;

/* Nothing gets into path from byte `from` on, until allow(). */
static void refuse(const char *path, unsigned from)
{
    held = refuse_begin(path, from);
    CHECK(held != NULL);
}

/* Nothing that is in path can be copied, until allow(). */
static void refuse_copy(const char *path)
{
    refuse(path, 0);
}

static void allow(void)
{
    refuse_end(held);
    held = NULL;
}
#else
#include <signal.h>
#include <sys/resource.h>

static struct rlimit before;

static void refuse(const char *path, unsigned from)
{
    struct rlimit r;

    (void)path;
    signal(SIGXFSZ, SIG_IGN);
    CHECK_EQ(getrlimit(RLIMIT_FSIZE, &before), 0);
    r = before;
    r.rlim_cur = from;
    CHECK_EQ(setrlimit(RLIMIT_FSIZE, &r), 0);
}

static void refuse_copy(const char *path)
{
    refuse(path, 0);
}

static void allow(void)
{
    CHECK_EQ(setrlimit(RLIMIT_FSIZE, &before), 0);
}
#endif

static const char *in_slot(const char *name)
{
    static char p[2][GDL_PATH_MAX + 32];
    static int turn;

    turn ^= 1;
    snprintf(p[turn], sizeof(p[turn]), "%s%s", slot_dir, name);
    return p[turn];
}

/* A whole Game.xsv, another one for each seed. */
static void character(unsigned char *whole, int seed)
{
    XCALCSIG_SIGNATURE sig;
    HANDLE h = XCalculateSignatureBegin(0);

    for (int i = 0; i < BODY; i++)
        whole[20 + i] = (unsigned char)(i * 31 + seed * 7);
    XCalculateSignatureUpdate(h, whole + 20, BODY);
    XCalculateSignatureEnd(h, &sig);
    memcpy(whole, &sig, 20);
}

/* The game's save (XBOX_SaveGauntletPlayer): the slot deleted and written
 * again. With from >= 0 the disk is full: no copy can be made of the save
 * before, and nothing written from byte `from` on. 1 when the game takes it
 * as saved. */
static int game_save(int seed, int from)
{
    unsigned char whole[WHOLE];
    char path[MAX_PATH];
    DWORD put;
    HANDLE h;
    int ok;

    character(whole, seed);
    XDeleteSaveGame("U:\\", slot);
    CHECK_EQ(XCreateSaveGame("U:\\", slot, CREATE_NEW, 0, path, MAX_PATH), ERROR_SUCCESS);
    if (from >= 0)
        refuse_copy(in_slot("/Game.xsv"));
    h = CreateFileA("U:\\" SLOT "\\Game.xsv", GENERIC_READ | GENERIC_WRITE, 3, NULL, OPEN_ALWAYS, 0x10000080, NULL);
    if (from >= 0)
        allow();
    CHECK(h != INVALID_HANDLE_VALUE);
    WriteFile(h, whole, 0, &put, NULL); /* its working copy is made */
    if (from >= 0)
        refuse(in_slot("/Game.xsv.tmp"), (unsigned)from);
    ok = WriteFile(h, whole, 20, &put, NULL) && WriteFile(h, whole + 20, BODY, &put, NULL);
    CloseHandle(h);
    if (from >= 0)
        allow();
    return ok;
}

/* The game's load: the save found, its signature right. The seed, -1 none. */
static int game_load(void)
{
    unsigned char whole[WHOLE], want[WHOLE];
    XGAME_FIND_DATA fd;
    DWORD got = 0;
    HANDLE find = XFindFirstSaveGame("U:\\", &fd), h;

    if (find == INVALID_HANDLE_VALUE)
        return -1;
    XFindClose(find);
    h = CreateFileA("U:\\" SLOT "\\Game.xsv", GENERIC_READ | GENERIC_WRITE, 3, NULL, OPEN_EXISTING, 0x10000080, NULL);
    if (h == INVALID_HANDLE_VALUE)
        return -1;
    ReadFile(h, whole, WHOLE, &got, NULL);
    CloseHandle(h);
    for (int seed = 0; seed < 10; seed++) {
        character(want, seed);
        if (got == WHOLE && memcmp(whole, want, WHOLE) == 0)
            return seed;
    }
    return -1;
}

/* Refused from its first byte, and only in its last part: that part waits in
 * the C library's buffer, whose failure WriteFile and fclose didn't show. */
static void a_save(int from)
{
    CHECK(game_save(1, -1));
    CHECK_EQ(game_load(), 1);
    for (int i = 2; i < 5; i++) {
        CHECK(!game_save(i, from));
        CHECK_EQ(game_load(), 1);
        CHECK(!gdl_host_is_file(in_slot("/Game.xsv.tmp")));
    }
    CHECK(game_save(5, -1)); /* there is room again */
    CHECK_EQ(game_load(), 5);
}

/* The port's own writer (a session's saves, imports), and a copy. */
static void own_writes(int from)
{
    unsigned char old[WHOLE], new[WHOLE];
    char copy[GDL_PATH_MAX + 32];

    character(old, 6);
    character(new, 7);
    CHECK_EQ(gdl_save_put_real(0, NULL, 0, old, WHOLE), 0);
    CHECK_EQ(game_load(), 6);
    test_write(in_slot("/Game.xsv.tmp"), "", 0);
    refuse(in_slot("/Game.xsv.tmp"), (unsigned)from);
    CHECK(gdl_save_put_real_file("U:\\" SLOT "\\Game.xsv", new, WHOLE) != 0);
    allow();
    CHECK_EQ(game_load(), 6);

    snprintf(copy, sizeof(copy), "%s/copy", test_root);
    test_write(copy, "", 0);
    refuse(copy, (unsigned)from);
    CHECK(gdl_host_copy(in_slot("/Game.xsv"), copy) != 0);
    allow();
    CHECK(!gdl_host_is_file(copy));
    CHECK_EQ(gdl_host_copy(in_slot("/Game.xsv"), copy), 0);
}

int main(void)
{
    char user[GDL_PATH_MAX];

    test_make_root("xapi-save-full");
    snprintf(user, sizeof(user), "%s/user", test_root);
    test_setenv("GDL_USER_DIR", user);
    snprintf(slot_dir, sizeof(slot_dir), "%s/U/" SLOT, user);
    a_save(0);
    a_save(WHOLE - 100);
    own_writes(0);
    own_writes(WHOLE - 100);
    gdl_host_remove_tree(test_root);
    return check_result("save_full");
}
