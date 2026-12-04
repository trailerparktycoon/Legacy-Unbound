/* store: a netplay session's saves in memory (savestore.c). Alone, the
 * host's saves keep their slots; with a joiner the slots are split and each
 * brings its own characters. Every console loads the set and the game finds,
 * loads and saves through it as from the disk; only the owner's saves reach
 * its disk, into its own slot or its first free one; a joiner's disk only
 * ever gets its own; a delete stays in the session; a set that isn't
 * whole, or that gives this console a character it didn't bring, is
 * refused. */
#include "xdk/xapi.h"

#include "../savestore.h"

#include <stddef.h>

#include "check.h"
#include "testfs.h"

static void sign(const void *data, ULONG n, XCALCSIG_SIGNATURE *sig)
{
    HANDLE h = XCalculateSignatureBegin(0);
    XCalculateSignatureUpdate(h, data, n);
    XCalculateSignatureEnd(h, sig);
}

/* What _XBOX_SaveGauntletPlayer does for one slot. */
static void game_save(int slot, const unsigned char *data)
{
    WCHAR name[2] = {(WCHAR)('0' + slot), 0};
    char path[MAX_PATH], file[MAX_PATH];
    static const WCHAR meta[] = {0xFEFF, 'N', 'a', 'm', 'e', '=', 'X', '\r', '\n', 0};
    XCALCSIG_SIGNATURE sig;
    DWORD put;
    HANDLE h;

    XDeleteSaveGame("U:\\", name);
    CHECK_EQ(XCreateSaveGame("U:\\", name, CREATE_NEW, 0, path, MAX_PATH), ERROR_SUCCESS);
    sign(data, GDL_CHAR_SIZE, &sig);
    snprintf(file, sizeof(file), "%sSaveMeta.xbx", path);
    h = CreateFileA(file, GENERIC_READ | GENERIC_WRITE, 3, NULL, OPEN_ALWAYS, 0x10000080, NULL);
    CHECK(h != INVALID_HANDLE_VALUE);
    CHECK(WriteFile(h, meta, (DWORD)lstrlenW(meta) * 2, &put, NULL));
    CloseHandle(h);
    snprintf(file, sizeof(file), "%sGame.xsv", path);
    h = CreateFileA(file, GENERIC_READ | GENERIC_WRITE, 3, NULL, OPEN_ALWAYS, 0x10000080, NULL);
    CHECK(h != INVALID_HANDLE_VALUE);
    CHECK(WriteFile(h, &sig, 20, &put, NULL) && put == 20);
    CHECK(WriteFile(h, data, GDL_CHAR_SIZE, &put, NULL) && put == GDL_CHAR_SIZE);
    CloseHandle(h);
}

/* What _XBOX_LoadSaveGameList and _XBOX_LoadGauntletPlayer do: the slots
 * found (a mask), and slot's body if it is there and signed. */
static int game_list(void)
{
    XGAME_FIND_DATA fd;
    HANDLE find = XFindFirstSaveGame("U:\\", &fd);
    int mask = 0;

    if (find == INVALID_HANDLE_VALUE)
        return 0;
    do {
        size_t n = strlen(fd.szSaveGameDirectory);
        int slot = (fd.szSaveGameDirectory[n - 2] - '0') - 0; /* "...0030\" */
        if (fd.szSaveGameDirectory[n - 3] == '3' && slot >= 0 && slot < 8)
            mask |= 1 << slot;
    } while (XFindNextSaveGame(find, &fd));
    XFindClose(find);
    return mask;
}

static int game_load(int slot, unsigned char *data)
{
    char file[64];
    XCALCSIG_SIGNATURE stored, sig;
    DWORD got;
    HANDLE h;
    int ok = 0;

    snprintf(file, sizeof(file), "U:\\0000000000%X\\Game.xsv", slot + '0');
    h = CreateFileA(file, GENERIC_READ | GENERIC_WRITE, 3, NULL, OPEN_EXISTING, 0x10000080, NULL);
    if (h == INVALID_HANDLE_VALUE)
        return 0;
    if (ReadFile(h, &stored, 20, &got, NULL) && ReadFile(h, data, GDL_CHAR_SIZE, &got, NULL) &&
        got == GDL_CHAR_SIZE) {
        sign(data, GDL_CHAR_SIZE, &sig);
        ok = memcmp(&sig, &stored, 20) == 0;
    }
    CloseHandle(h);
    return ok;
}

/* A real slot's Game.xsv body from the disk, read as a file. */
static int disk_body(int slot, unsigned char *data)
{
    char path[GDL_PATH_MAX];
    unsigned char xsv[20 + GDL_CHAR_SIZE];
    FILE *f;
    size_t got;

    snprintf(path, sizeof(path), "%s/user/U/0000000000%X/Game.xsv", test_root, slot + '0');
    if (!(f = fopen(path, "rb")))
        return 0;
    got = fread(xsv, 1, sizeof(xsv), f);
    fclose(f);
    if (got != sizeof(xsv))
        return 0;
    memcpy(data, xsv + 20, GDL_CHAR_SIZE);
    return 1;
}

static void character(unsigned char *s, const char *name, int gold)
{
    memset(s, 0, GDL_CHAR_SIZE);
    memcpy(s, name, strlen(name));
    s[0x350 + 0x30] = (unsigned char)gold; /* class 0's gold */
    s[0x350 + 0x31] = (unsigned char)(gold >> 8);
}

int main(void)
{
    static unsigned char a[GDL_CHAR_SIZE], b[GDL_CHAR_SIZE], c[GDL_CHAR_SIZE], back[GDL_CHAR_SIZE];
    static unsigned char own[GDL_CHAR_SLOTS * GDL_CHAR_RECORD], set[GDL_STORE_MAX], bad[GDL_STORE_MAX];
    static unsigned char jown[GDL_CHAR_SLOTS * GDL_CHAR_RECORD], two[GDL_STORE_MAX];
    const unsigned char *recs[4] = {0};
    int nrecs[4] = {0};
    unsigned char prefs[GDL_PREFS_SIZE];
    char p[GDL_PATH_MAX];
    size_t len;
    int n;

    test_make_root("xapi-store");
    snprintf(p, sizeof(p), "%s/user", test_root);
    test_setenv("GDL_USER_DIR", p);

    /* The host's own disk: characters in slots 0 and 2, and its options. */
    character(a, "ALICE", 100);
    character(b, "BOB", 200);
    b[0x350 + 0x0] = 50; /* 50 potions: the set holds 9 */
    game_save(0, a);
    game_save(2, b);
    {
        HANDLE h = CreateFileA("T:\\GameOptions.opt", GENERIC_READ | GENERIC_WRITE, 3, NULL, OPEN_ALWAYS, 0, NULL);
        int opts[8] = {128, 128, 1, 0, 0, 7, 0, 0}; /* difficulty 7: the set holds 2 */
        DWORD put;
        WriteFile(h, opts, sizeof(opts), &put, NULL);
        CloseHandle(h);
    }
    CHECK_EQ(gdl_store_active(), 0);

    /* The host alone: every slot its own, as on its disk. */
    n = gdl_store_mine(0, own);
    CHECK_EQ(n, 2);
    CHECK(gdl_store_own_prefs(prefs));
    recs[0] = own;
    nrecs[0] = n;
    len = gdl_store_assign(set, prefs, 1, recs, nrecs);
    CHECK_EQ(len, GDL_STORE_HEAD + 2 * GDL_CHAR_RECORD);
    for (int i = 0; i < 8; i++)
        CHECK_EQ(set[8 + i], 0);
    CHECK_EQ(set[16 + 0], 0);
    CHECK_EQ(set[16 + 2], 2);
    CHECK_EQ(set[16 + 1], GDL_STORE_NOBODY);

    /* Damaged or foreign sets are refused before anything changes. */
    memcpy(bad, set, len);
    CHECK_EQ(gdl_store_load(bad, len - 1, 0), -1);
    bad[GDL_STORE_HEAD + 100] ^= 1;
    CHECK_EQ(gdl_store_load(bad, len, 0), -1);
    memcpy(bad, set, len);
    bad[8 + 5] = 9; /* an owner past the four seats */
    CHECK_EQ(gdl_store_load(bad, len, 0), -1);
    memcpy(bad, set, len);
    bad[16 + 1] = 0; /* our empty slot 1 said to come from our slot 0 */
    CHECK_EQ(gdl_store_load(bad, len, 0), -1);
    /* A joiner given a character it didn't bring, to save as its own. */
    memcpy(bad, set, len);
    bad[8 + 2] = 1;
    CHECK_EQ(gdl_store_load(bad, len, 1), -1);
    CHECK_EQ(gdl_store_active(), 0);

    /* The host plays from the set. */
    CHECK_EQ(gdl_store_load(set, len, 0), 0);
    CHECK(gdl_store_active());
    CHECK_EQ(game_list(), 1 << 0 | 1 << 2);
    CHECK(game_load(0, back));
    CHECK(memcmp(back, a, GDL_CHAR_SIZE) == 0);
    CHECK(game_load(2, back));
    CHECK_EQ(back[0x350], 9);
    CHECK(!game_load(1, back));
    {
        int opts[8];
        DWORD got;
        HANDLE h = CreateFileA("T:\\GameOptions.opt", GENERIC_READ | GENERIC_WRITE, 3, NULL, OPEN_EXISTING, 0, NULL);
        CHECK(h != INVALID_HANDLE_VALUE);
        CHECK(ReadFile(h, opts, sizeof(opts), &got, NULL) && got == sizeof(opts));
        CloseHandle(h);
        CHECK_EQ(opts[5], 2);
    }
    /* Paths that leave the drive go nowhere. */
    CHECK(CreateFileA("U:\\..\\x", GENERIC_READ, 3, NULL, OPEN_EXISTING, 0, NULL) == INVALID_HANDLE_VALUE);

    /* Its saves go to its disk: slot 2 over its own, a new one in slot 5
     * to its first free slot (1). */
    character(b, "BOB", 900);
    game_save(2, b);
    CHECK(disk_body(2, back));
    CHECK_EQ(back[0x350 + 0x30] | back[0x350 + 0x31] << 8, 900);
    character(c, "CARL", 5);
    game_save(5, c);
    CHECK(disk_body(1, back));
    CHECK(memcmp(back, c, GDL_CHAR_SIZE) == 0);
    CHECK(!disk_body(5, back));
    CHECK(game_load(5, back));
    /* A delete stays in the session. */
    {
        WCHAR zero[2] = {'0', 0};
        CHECK_EQ(XDeleteSaveGame("U:\\", zero), ERROR_SUCCESS);
        CHECK(!game_load(0, back));
        CHECK(disk_body(0, back));
    }

    /* A joiner: the same set, owning nothing; it plays and saves in the
     * session, and its disk is never written. */
    {
        char jp[GDL_PATH_MAX];
        snprintf(jp, sizeof(jp), "%s/joiner", test_root);
        test_setenv("GDL_USER_DIR", jp);
        {
            void gdl_xapi_user_dir_reset(void);
            gdl_xapi_user_dir_reset();
        }
        memcpy(bad, set, len);
        CHECK_EQ(gdl_store_load(bad, len, 1), 0);
        CHECK_EQ(game_list(), 1 << 0 | 1 << 2);
        CHECK(game_load(0, back));
        CHECK(memcmp(back, a, GDL_CHAR_SIZE) == 0);
        game_save(3, c);
        CHECK(game_load(3, back));
        snprintf(jp, sizeof(jp), "%s/joiner/U", test_root);
        CHECK(!gdl_host_is_dir(jp));
        snprintf(jp, sizeof(jp), "%s/joiner/T", test_root);
        CHECK(!gdl_host_is_dir(jp));
    }

    /* Two players: the joiner brings its own two characters (one saved over
     * by it in the session), and the host its two. */
    {
        void gdl_xapi_user_dir_reset(void);
        int jn, hn;
        unsigned char *r;

        snprintf(p, sizeof(p), "%s/user", test_root);
        test_setenv("GDL_USER_DIR", p);
        gdl_xapi_user_dir_reset();
        hn = gdl_store_mine(0, own);
        CHECK_EQ(hn, 3); /* slots 0, 1 (Carl) and 2 */
        /* The joiner's records, made on "its" disk: here the same folder,
         * read as seat 1. */
        jn = gdl_store_mine(1, jown);
        CHECK_EQ(jn, 3);
        CHECK_EQ(jown[6], 1);
        recs[0] = own;
        nrecs[0] = hn;
        recs[1] = jown;
        nrecs[1] = jn;
        /* A record of the joiner's claiming the host's seat is left out. */
        r = jown + 2 * (size_t)GDL_CHAR_RECORD;
        r[6] = 0;
        len = gdl_store_assign(two, prefs, 3, recs, nrecs);
        r[6] = 1;
        for (int i = 0; i < 4; i++) {
            CHECK_EQ(two[8 + i], 0);
            CHECK_EQ(two[8 + 4 + i], 1);
        }
        CHECK_EQ(two[6], 3 + 2);
        CHECK(two[16 + 0] != GDL_STORE_NOBODY);
        CHECK_EQ(two[16 + 3], GDL_STORE_NOBODY); /* the host's new-character slot */
        CHECK_EQ(two[16 + 6], GDL_STORE_NOBODY);
        CHECK_EQ(two[16 + 4], jown[7]);
        CHECK_EQ(two[16 + 5], jown[GDL_CHAR_RECORD + 7]);
        /* The joiner loads it (it read its characters as seat 1 last). */
        CHECK_EQ(gdl_store_load(two, len, 1), 0);
        CHECK(!gdl_store_slot_ok(0, 4));
        CHECK(gdl_store_slot_ok(1, 4));
        CHECK(gdl_store_slot_ok(0, 3));
        CHECK(!gdl_store_slot_ok(1, 8));
        /* A host that changed the joiner's character on the way. */
        memcpy(bad, two, len);
        {
            static unsigned char body[GDL_CHAR_SIZE];
            unsigned seat, slot;
            unsigned char *rec = bad + GDL_STORE_HEAD + 3 * (size_t)GDL_CHAR_RECORD; /* slot 4's */
            CHECK_EQ(gdl_char_unpack(rec, GDL_CHAR_RECORD, body, &seat, &slot), 0);
            CHECK_EQ(slot, 4);
            body[0x350 + 0x30] ^= 1;
            gdl_char_pack(rec, body, seat, slot);
        }
        CHECK_EQ(gdl_store_load(bad, len, 1), -1);
    }

    gdl_host_remove_tree(test_root);
    return check_result("xapi_store");
}
