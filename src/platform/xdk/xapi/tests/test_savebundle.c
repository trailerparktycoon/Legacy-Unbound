/* savebundle: a player's saves as one .lus file (savebundle.c,
 * docs/cross-save.md). A bundle round-trips; a damaged, cut, long or
 * newer one is refused; every record is clamped; an import backs the old
 * saves up first and changes nothing when it can't; the backups are kept
 * to the newest ten; the game's own writer sees the new saves at once. */
#include "xdk/xapi.h"

#include "gdl_savebundle.h"
#include "../savestore.h"

#include <stddef.h>
#if !defined(_WIN32) && !defined(__SWITCH__) /* the Switch has no limit to set */
#include <signal.h>
#include <sys/resource.h>
#endif

#include "check.h"
#include "testfs.h"

static char user[GDL_PATH_MAX];

static void body(unsigned char *s, const char *name, int cls, int32_t exp)
{
    memset(s, 0, GDL_CHAR_SIZE);
    memcpy(s, name, strlen(name) < 8 ? strlen(name) : 8);
    s[8] = (unsigned char)cls;
    s[0xB] = 1;
    s[0x10 + cls * 0x18] = (unsigned char)exp;
    s[0x10 + cls * 0x18 + 1] = (unsigned char)(exp >> 8);
    s[0x10 + cls * 0x18 + 2] = (unsigned char)(exp >> 16);
    s[0x10 + cls * 0x18 + 3] = (unsigned char)(exp >> 24);
}

/* A save put in the user folder as the game leaves one. */
static void disk_put(int slot, const unsigned char *data)
{
    char path[GDL_PATH_MAX];
    XCALCSIG_SIGNATURE sig;
    HANDLE h;
    FILE *f;

    snprintf(path, sizeof(path), "%s/U/0000000000%X", user, slot + '0');
    CHECK_EQ(gdl_host_mkdirs(path), 0);
    snprintf(path, sizeof(path), "%s/U/0000000000%X/Game.xsv", user, slot + '0');
    h = XCalculateSignatureBegin(0);
    XCalculateSignatureUpdate(h, data, GDL_CHAR_SIZE);
    XCalculateSignatureEnd(h, &sig);
    f = fopen(path, "wb");
    CHECK(f != NULL);
    if (!f)
        return;
    fwrite(&sig, 1, 20, f);
    fwrite(data, 1, GDL_CHAR_SIZE, f);
    fclose(f);
    gdl_xapi_saves_changed();
}

/* The slots the game finds (a mask), as _XBOX_LoadSaveGameList does. */
static int game_list(void)
{
    XGAME_FIND_DATA fd;
    HANDLE find = XFindFirstSaveGame("U:\\", &fd);
    int mask = 0;

    if (find == INVALID_HANDLE_VALUE)
        return 0;
    do {
        size_t n = strlen(fd.szSaveGameDirectory);
        int slot = fd.szSaveGameDirectory[n - 2] - '0';
        if (fd.szSaveGameDirectory[n - 3] == '3' && slot >= 0 && slot < 8)
            mask |= 1 << slot;
    } while (XFindNextSaveGame(find, &fd));
    XFindClose(find);
    return mask;
}

static int mask_of(const GdlLus *b)
{
    int m = 0;
    for (int s = 0; s < 8; s++)
        m |= b->present[s] << s;
    return m;
}

static int count_files(const char *dir)
{
    GdlLusFile f[32];
    const char *dirs[2] = {dir, NULL};
    return gdl_lus_list(dirs, f, 32);
}

static GdlLus a, b, c;
static unsigned char buf[GDL_LUS_MAX + 16];

static void round_trip(void)
{
    static unsigned char s0[GDL_CHAR_SIZE], s2[GDL_CHAR_SIZE], s7[GDL_CHAR_SIZE];
    GdlLusSlotInfo info;
    size_t n;

    body(s0, "ALICE", 2, 50000);
    body(s2, "BOB", 9, 0); /* the Falconess, still locked: clamped to the Valkyrie */
    body(s7, "LONGNAME", 7, 1000000); /* one letter too many for the game */
    disk_put(0, s0);
    disk_put(2, s2);
    disk_put(7, s7);
    CHECK_EQ(gdl_lus_read(user, &a), 3);
    CHECK_EQ(mask_of(&a), 0x85);
    CHECK(a.time[0] > 0 && a.time[1] == 0);
    gdl_lus_slot_info(&a, 0, &info);
    CHECK(info.present && !strcmp(info.name, "ALICE") && !strcmp(info.class_name, "Wizard"));
    CHECK_EQ(info.level, gdl_char_level(50000));
    gdl_lus_slot_info(&a, 2, &info);
    CHECK(!strcmp(info.class_name, "Valkyrie"));
    gdl_lus_slot_info(&a, 7, &info);
    CHECK(!strcmp(info.name, "LONGNAM") && !strcmp(info.class_name, "Jester"));
    gdl_lus_slot_info(&a, 1, &info);
    CHECK(!info.present);

    n = gdl_lus_pack(&a, buf);
    CHECK_EQ(n, GDL_LUS_FIXED + 3 * GDL_CHAR_RECORD);
    CHECK(memcmp(buf, "LUSV", 4) == 0);
    CHECK_EQ(buf[6], 3);
    CHECK_EQ(buf[7], 0);
    CHECK_EQ(gdl_lus_parse(buf, n, &b), GDL_LUS_OK);
    CHECK_EQ(mask_of(&b), 0x85);
    for (int s = 0; s < 8; s++) {
        CHECK_EQ(b.time[s], a.time[s]);
        CHECK(!gdl_lus_slot_differs(&a, &b, s));
    }
    /* An empty bundle is a bundle too. */
    memset(&c, 0, sizeof c);
    n = gdl_lus_pack(&c, buf);
    CHECK_EQ(n, GDL_LUS_FIXED);
    CHECK_EQ(gdl_lus_parse(buf, n, &b), GDL_LUS_OK);
    CHECK_EQ(mask_of(&b), 0);
}

/* The check over everything after the header, made right again after a
 * change, so the field itself is what is refused. */
static void refix(unsigned char *p, size_t n)
{
    uint32_t h = 2166136261u;
    for (size_t i = 16; i < n; i++)
        h = (h ^ p[i]) * 16777619u;
    p[8] = (unsigned char)h;
    p[9] = (unsigned char)(h >> 8);
    p[10] = (unsigned char)(h >> 16);
    p[11] = (unsigned char)(h >> 24);
}

static void refused(void)
{
    size_t n = gdl_lus_pack(&a, buf), m = GDL_LUS_FIXED;
    unsigned char save;
    uint32_t seed = 12345;

    CHECK_EQ(gdl_lus_parse(buf, n - 1, &b), GDL_LUS_E_SIZE);
    CHECK_EQ(gdl_lus_parse(buf, n + 1, &b), GDL_LUS_E_SIZE);
    CHECK_EQ(gdl_lus_parse(buf, 15, &b), GDL_LUS_E_SIZE);
    CHECK_EQ(gdl_lus_parse(NULL, n, &b), GDL_LUS_E_SIZE);
    CHECK_EQ(gdl_lus_parse(buf, GDL_LUS_MAX + 1, &b), GDL_LUS_E_SIZE);
    buf[0] = 'X';
    CHECK_EQ(gdl_lus_parse(buf, n, &b), GDL_LUS_E_MAGIC);
    buf[0] = 'L';
    buf[4] = 2;
    CHECK_EQ(gdl_lus_parse(buf, n, &b), GDL_LUS_E_VERSION);
    buf[4] = 1;
    buf[6] = 9; /* more records than slots */
    CHECK_EQ(gdl_lus_parse(buf, n, &b), GDL_LUS_E_SIZE);
    buf[6] = 3;
    /* A byte of a character changed: damaged. */
    save = buf[n - 100];
    buf[n - 100] ^= 0x40;
    CHECK_EQ(gdl_lus_parse(buf, n, &b), GDL_LUS_E_CHECK);
    /* ... and with the bundle's check made to match, the record's own
     * check still refuses it. */
    refix(buf, n);
    CHECK_EQ(gdl_lus_parse(buf, n, &b), GDL_LUS_E_RECORD);
    buf[n - 100] = save;
    refix(buf, n);
    CHECK_EQ(gdl_lus_parse(buf, n, &b), GDL_LUS_OK);
    /* Unknown flags, padding, options without their flag. */
    buf[7] = 2;
    CHECK_EQ(gdl_lus_parse(buf, n, &b), GDL_LUS_E_FIELD);
    buf[7] = 0;
    buf[13] = 1;
    CHECK_EQ(gdl_lus_parse(buf, n, &b), GDL_LUS_E_FIELD);
    buf[13] = 0;
    buf[20] = 1;
    refix(buf, n);
    CHECK_EQ(gdl_lus_parse(buf, n, &b), GDL_LUS_E_FIELD);
    buf[20] = 0;
    /* A time for an empty slot (slot 1). */
    buf[16 + 32 + 8] = 1;
    refix(buf, n);
    CHECK_EQ(gdl_lus_parse(buf, n, &b), GDL_LUS_E_FIELD);
    buf[16 + 32 + 8] = 0;
    /* The second record in the first one's slot. */
    buf[GDL_LUS_FIXED + GDL_CHAR_RECORD + 7] = buf[GDL_LUS_FIXED + 7];
    refix(buf, n);
    CHECK_EQ(gdl_lus_parse(buf, n, &b), GDL_LUS_E_RECORD);
    /* A record from another seat (its own check refuses nothing else). */
    n = gdl_lus_pack(&a, buf);
    buf[GDL_LUS_FIXED + 6] = 1;
    refix(buf, n);
    CHECK_EQ(gdl_lus_parse(buf, n, &b), GDL_LUS_E_RECORD);

    /* Random bytes and random changes: refused or read, never more. */
    for (int round = 0; round < 2000; round++) {
        n = gdl_lus_pack(&a, buf);
        for (int k = 0; k < 1 + round % 20; k++) {
            seed = seed * 1103515245u + 12345u;
            buf[(seed >> 8) % n] = (unsigned char)(seed >> 3);
        }
        if (round & 1)
            refix(buf, n);
        seed = seed * 1103515245u + 12345u;
        m = round % 3 == 0 ? (seed >> 4) % (GDL_LUS_MAX + 2) : n;
        gdl_lus_parse(buf, m, &b);
    }
}

static void clamped(void)
{
    static unsigned char s[GDL_CHAR_SIZE];
    size_t n;

    memset(&c, 0, sizeof c);
    body(s, "CLAMP", 3, 0);
    s[0xA] = 9;                              /* a colour past the four */
    s[0x350 + 3 * 0x254 + 0x30] = 0xFF;      /* gold far past 99,999 */
    s[0x350 + 3 * 0x254 + 0x30 + 1] = 0xFF;
    s[0x350 + 3 * 0x254 + 0x30 + 2] = 0x7F;
    memcpy(c.body[4], s, sizeof s);
    c.present[4] = 1;
    /* gdl_char_pack clamps what it sends; this sends the bytes as they
     * are, as a hand-made file would. */
    n = gdl_lus_pack(&c, buf);
    memcpy(buf + GDL_LUS_FIXED + GDL_CHAR_HEADER, s, sizeof s);
    {
        uint32_t h = 2166136261u;
        for (size_t i = 0; i < GDL_CHAR_SIZE; i++)
            h = (h ^ s[i]) * 16777619u;
        buf[GDL_LUS_FIXED + 12] = (unsigned char)h;
        buf[GDL_LUS_FIXED + 13] = (unsigned char)(h >> 8);
        buf[GDL_LUS_FIXED + 14] = (unsigned char)(h >> 16);
        buf[GDL_LUS_FIXED + 15] = (unsigned char)(h >> 24);
    }
    refix(buf, n);
    CHECK_EQ(gdl_lus_parse(buf, n, &b), GDL_LUS_OK);
    CHECK_EQ(b.body[4][0xA], 0);
    CHECK_EQ(b.body[4][0x350 + 3 * 0x254 + 0x30] | b.body[4][0x350 + 3 * 0x254 + 0x31] << 8 |
                 b.body[4][0x350 + 3 * 0x254 + 0x32] << 16,
             99999);
}

static int fail_slot = -1;
static int busy_now;

static int io_writes;

static int test_busy(void *ctx)
{
    (void)ctx;
    return busy_now;
}

static int io_write(void *ctx, const char *u, int slot, const unsigned char *meta, size_t meta_n,
                      const unsigned char *xsv, size_t xsv_n)
{
    (void)ctx;
    (void)u;
    io_writes++;
    if (slot == fail_slot) {
        fail_slot = -1; /* the putting back goes through */
        return -1;
    }
    return gdl_xapi_save_io()->write(NULL, u, slot, meta, meta_n, xsv, xsv_n);
}

static int test_remove(void *ctx, const char *u, int slot)
{
    (void)ctx;
    return gdl_xapi_save_io()->remove(NULL, u, slot);
}

static void import(void)
{
    static unsigned char s1[GDL_CHAR_SIZE], s3[GDL_CHAR_SIZE];
    const GdlSaveIo test_io = {NULL, test_busy, io_write, test_remove};
    char backups[GDL_PATH_MAX], backup[GDL_LUS_PATH], err[300], path[GDL_PATH_MAX];

    gdl_lus_backup_dir(user, backups, sizeof backups);
    CHECK_EQ(game_list(), 0x85);
    /* The incoming saves: slots 1 and 3. */
    memset(&b, 0, sizeof b);
    body(s1, "CAROL", 4, 2000);
    body(s3, "DAVE", 5, 3000);
    memcpy(b.body[1], s1, sizeof s1);
    memcpy(b.body[3], s3, sizeof s3);
    b.present[1] = b.present[3] = 1;
    b.time[1] = 1700000000;
    b.time[3] = 1700000100;

    /* During a session: refused, nothing changed. */
    busy_now = 1;
    CHECK_EQ(gdl_lus_apply(user, &b, &test_io, backup, sizeof backup, err, sizeof err), -1);
    busy_now = 0;
    CHECK_EQ(game_list(), 0x85);
    CHECK_EQ(count_files(backups), 0);

    /* No backup can be written (its folder is a file): refused, nothing
     * changed. */
    {
        FILE *f = fopen(backups, "wb");
        CHECK(f != NULL);
        if (f)
            fclose(f);
    }
    CHECK_EQ(gdl_lus_apply(user, &b, gdl_xapi_save_io(), backup, sizeof backup, err, sizeof err), -1);
    CHECK(strstr(err, "backed up") != NULL);
    CHECK_EQ(game_list(), 0x85);
    CHECK_EQ(gdl_lus_read(user, &c), 3);
    remove(backups);

    /* A slot that can't be written: the old saves go back. */
    fail_slot = 3;
    CHECK_EQ(gdl_lus_apply(user, &b, &test_io, backup, sizeof backup, err, sizeof err), -1);
    CHECK(strstr(err, "put back") != NULL);
    CHECK_EQ(gdl_lus_read(user, &c), 3);
    for (int s = 0; s < 8; s++)
        CHECK(!gdl_lus_slot_differs(&a, &c, s));
    CHECK_EQ(count_files(backups), 1);

    /* The import: every slot replaced, the old ones in a backup first. */
    CHECK_EQ(gdl_lus_apply(user, &b, gdl_xapi_save_io(), backup, sizeof backup, err, sizeof err), 0);
    CHECK(strstr(backup, "/backups/saves-") != NULL);
    CHECK_EQ(game_list(), 0x0A); /* the game's kept list saw it at once */
    CHECK_EQ(gdl_lus_read(user, &c), 2);
    CHECK(!gdl_lus_slot_differs(&b, &c, 1) && !gdl_lus_slot_differs(&b, &c, 3));
    CHECK_EQ(count_files(backups), 1); /* the one of the try before holds the same */
    CHECK_EQ(gdl_lus_load(backup, &c), GDL_LUS_OK);
    for (int s = 0; s < 8; s++)
        CHECK(!gdl_lus_slot_differs(&a, &c, s));
    /* SaveMeta.xbx holds the character's name. */
    {
        unsigned char m[64];
        FILE *f;
        size_t got = 0;
        snprintf(path, sizeof path, "%s/U/000000000031/SaveMeta.xbx", user);
        f = fopen(path, "rb");
        CHECK(f != NULL);
        if (f) {
            got = fread(m, 1, sizeof m, f);
            fclose(f);
        }
        CHECK(got == 2 + 2 * 12 && m[0] == 0xFF && m[1] == 0xFE && m[2] == 'N' && m[12] == 'C' && m[20] == 'L');
    }

    /* Restoring that backup is an import too (and backs up first). */
    CHECK_EQ(gdl_lus_load(backup, &c), GDL_LUS_OK);
    CHECK_EQ(gdl_lus_apply(user, &c, NULL, backup, sizeof backup, err, sizeof err), 0);
    gdl_xapi_saves_changed(); /* the C library's writer: the game wasn't told */
    CHECK_EQ(game_list(), 0x85);
    CHECK_EQ(count_files(backups), 2);

    /* The same again: nothing to write, no slot and no backup but one of
     * these saves. */
    io_writes = 0;
    for (int i = 0; i < 12; i++)
        CHECK_EQ(gdl_lus_apply(user, &c, &test_io, backup, sizeof backup, err, sizeof err), 0);
    CHECK_EQ(io_writes, 0);
    CHECK_EQ(count_files(backups), 3);

    /* Twelve that differ: the newest ten are kept. */
    for (int i = 0; i < 12; i++)
        CHECK_EQ(gdl_lus_apply(user, i & 1 ? &c : &b, gdl_xapi_save_io(), backup, sizeof backup, err, sizeof err), 0);
    CHECK_EQ(count_files(backups), GDL_LUS_KEEP);
    CHECK(strstr(backup, "/backups/saves-") != NULL);
    {
        FILE *f = fopen(backup, "rb");
        CHECK(f != NULL); /* the newest is one of them */
        if (f)
            fclose(f);
    }
    /* Export: a bundle beside, the same saves. */
    CHECK_EQ(gdl_lus_write_saves(user, user, "saves", path, sizeof path), 0);
    CHECK_EQ(gdl_lus_load(path, &c), GDL_LUS_OK);
    for (int s = 0; s < 8; s++)
        CHECK(!gdl_lus_slot_differs(&a, &c, s));
}

/* The cases after this in <name>, so the shared folder stays as it was. */
static void use_user(const char *name)
{
    void gdl_xapi_user_dir_reset(void);

    snprintf(user, sizeof user, "%s/%s", test_root, name);
    gdl_host_mkdirs(user);
    test_setenv("GDL_USER_DIR", user);
    gdl_xapi_user_dir_reset();
    gdl_xapi_saves_changed();
}

/* Backups dated after now (the clock was set back): the one just written
 * is kept all the same. */
static void clock_back(void)
{
    char u[GDL_PATH_MAX], dir[GDL_PATH_MAX + 16], p[GDL_LUS_PATH], err[300];

    snprintf(u, sizeof u, "%s/clock", test_root);
    gdl_lus_backup_dir(u, dir, sizeof dir);
    gdl_host_mkdirs(dir);
    for (int i = 0; i < 10; i++) {
        snprintf(p, sizeof p, "%s/saves-209912%02d-120000.lus", dir, 1 + i);
        test_write(p, "x", 1);
    }
    CHECK_EQ(gdl_lus_apply(u, &a, NULL, p, sizeof p, err, sizeof err), 0);
    CHECK(gdl_host_is_file(p));
    CHECK_EQ(gdl_lus_apply(u, &b, NULL, p, sizeof p, err, sizeof err), 0);
    CHECK_EQ(gdl_lus_load(p, &c), GDL_LUS_OK);
    CHECK_EQ(mask_of(&c), mask_of(&a));
    CHECK_EQ(count_files(dir), 10);
}

/* A slot an import emptied stays empty, also when a new character's first
 * save there is cut off; and a save changed outside the game's limits is
 * put back byte for byte when an import fails. */
static void emptied_and_put_back(void)
{
    static unsigned char odd[GDL_CHAR_SIZE], before[20 + GDL_CHAR_SIZE], after[20 + GDL_CHAR_SIZE];
    const GdlSaveIo failing = {NULL, NULL, io_write, test_remove};
    char p[GDL_PATH_MAX + 64], err[300];
    FILE *f;

    memset(&c, 0, sizeof c);
    CHECK_EQ(gdl_lus_apply(user, &c, gdl_xapi_save_io(), NULL, 0, err, sizeof err), 0);
    CHECK_EQ(game_list(), 0);
    snprintf(p, sizeof p, "%s/U/000000000030", user);
    CHECK(!gdl_host_is_dir(p));
    gdl_host_mkdirs(p);
    gdl_xapi_saves_changed();
    CHECK_EQ(gdl_lus_read(user, &c), 0);

    body(odd, "ODD", 2, 50000);
    memset(odd + 0x400, 0xEE, 64);
    disk_put(0, odd);
    snprintf(p, sizeof p, "%s/U/000000000030/Game.xsv", user);
    f = fopen(p, "rb");
    CHECK(f && fread(before, 1, sizeof before, f) == sizeof before);
    if (f)
        fclose(f);
    memset(&c, 0, sizeof c);
    body(c.body[0], "NEW", 1, 9);
    c.present[0] = 1;
    c.present[4] = 1;
    body(c.body[4], "NEW", 1, 9);
    fail_slot = 4;
    CHECK_EQ(gdl_lus_apply(user, &c, &failing, NULL, 0, err, sizeof err), -1);
    f = fopen(p, "rb");
    CHECK(f && fread(after, 1, sizeof after, f) == sizeof after);
    if (f)
        fclose(f);
    CHECK(memcmp(before, after, sizeof before) == 0);
    CHECK_EQ(gdl_lus_read(user, &c), 1);
}

/* A slot whose Game.xsv is damaged, its character still whole in the .bak:
 * taking the same character again writes the file anew. */
static void damaged_made_whole(void)
{
    static unsigned char xsv[GDL_XSV_SIZE + 1];
    char p[GDL_PATH_MAX + 64], bak[GDL_PATH_MAX + 72], from[GDL_PATH_MAX + 80], err[300];
    FILE *f;

    memset(&c, 0, sizeof c);
    body(c.body[6], "WHOLE", 3, 77);
    c.present[6] = 1;
    CHECK_EQ(gdl_lus_apply(user, &c, gdl_xapi_save_io(), NULL, 0, err, sizeof err), 0);
    snprintf(p, sizeof p, "%s/U/000000000036/Game.xsv", user);
    snprintf(bak, sizeof bak, "%s.bak", p);
    remove(bak);
    CHECK_EQ(rename(p, bak), 0);
    f = fopen(p, "wb");
    CHECK(f && fwrite("cut short", 1, 9, f) == 9);
    if (f)
        fclose(f);
    gdl_xapi_saves_changed();
    CHECK_EQ(gdl_save_newest(p, from, sizeof from, xsv), GDL_SAVE_BAK);
    CHECK_EQ(gdl_lus_apply(user, &c, gdl_xapi_save_io(), NULL, 0, err, sizeof err), 0);
    CHECK_EQ(gdl_save_newest(p, from, sizeof from, xsv), GDL_SAVE_FILE);
    CHECK(memcmp(xsv + 20, c.body[6], GDL_CHAR_SIZE) == 0);
}

#if !defined(_WIN32) && !defined(__SWITCH__) /* the Switch has no limit to set */
/* No room for the new saves (no file may pass a size): nothing changes,
 * and the words say what to do. */
static void no_room(void)
{
    char u[GDL_PATH_MAX], p[GDL_LUS_PATH], err[300];
    struct rlimit r;
    rlim_t was;

    signal(SIGXFSZ, SIG_IGN);
    snprintf(u, sizeof u, "%s/room", test_root);
    CHECK_EQ(gdl_lus_apply(u, &a, NULL, p, sizeof p, err, sizeof err), 0);
    CHECK_EQ(gdl_lus_write_saves(u, u, "mine", p, sizeof p), 0);
    /* Its backup is there already, so the first thing to fail is the room. */
    CHECK_EQ(gdl_lus_backup(u, &a, NULL, 0), 0);
    getrlimit(RLIMIT_FSIZE, &r);
    was = r.rlim_cur;
    r.rlim_cur = 12000; /* one save fits, all of them don't */
    setrlimit(RLIMIT_FSIZE, &r);
    CHECK_EQ(gdl_lus_apply(u, &b, NULL, NULL, 0, err, sizeof err), -1);
    CHECK(strstr(err, "Free some space") != NULL);
    /* An export over a file of the same name leaves that one alone. */
    CHECK_EQ(gdl_lus_save_file(&a, p), -1);
    r.rlim_cur = was;
    setrlimit(RLIMIT_FSIZE, &r);
    CHECK_EQ(gdl_lus_load(p, &c), GDL_LUS_OK);
    gdl_lus_read(u, &c);
    for (int s = 0; s < 8; s++)
        CHECK(!gdl_lus_slot_differs(&a, &c, s));
}
#endif

static void prune(void)
{
    char dir[GDL_PATH_MAX], p[GDL_PATH_MAX];
    const char *dirs[2] = {dir, NULL};
    GdlLusFile f[32];
    int n;

    snprintf(dir, sizeof dir, "%s/prune", test_root);
    gdl_host_mkdirs(dir);
    for (int i = 0; i < 13; i++) {
        snprintf(p, sizeof p, "%s/saves-202612%02d-120000.lus", dir, 1 + i);
        test_write(p, "x", 1);
    }
    snprintf(p, sizeof p, "%s/saves-20261213-120000-2.lus", dir);
    test_write(p, "x", 1);
    snprintf(p, sizeof p, "%s/other.lus", dir); /* not a backup: never pruned */
    test_write(p, "x", 1);
    CHECK_EQ(gdl_lus_prune(dir, 10), 4);
    n = gdl_lus_list(dirs, f, 32);
    CHECK_EQ(n, 11);
    snprintf(p, sizeof p, "%s/saves-20261204-120000.lus", dir);
    CHECK(fopen(p, "rb") == NULL);
    snprintf(p, sizeof p, "%s/saves-20261213-120000-2.lus", dir);
    {
        FILE *h = fopen(p, "rb");
        CHECK(h != NULL);
        if (h)
            fclose(h);
    }
}

/* A character with everything 0.9.8 cut: 250 crystals in all nine of a
 * class's counts, vibration on High, counts and an amount past its limits,
 * and the mark of a first save. An export, an import and the backup before
 * an import all keep them. */
static void far_on(void)
{
    static unsigned char s[GDL_CHAR_SIZE];
    const float amount = 2000.0f;
    const int32_t kills = 250000000;
    char other[GDL_PATH_MAX], backup[GDL_LUS_PATH], path[GDL_LUS_PATH], err[300];

    body(s, "FAR", 6, 250000000);
    s[0xB] = 0xFF;
    memcpy(s + 0x190 + 6 * 0x1C, &kills, 4);
    for (int w = 0; w < 9; w++)
        s[0x350 + 6 * 0x254 + 0x1E + 2 * w] = 250;
    s[0x350 + 6 * 0x254 + 0x34 + 4] = 7; /* powerup 0: speed */
    memcpy(s + 0x350 + 6 * 0x254 + 0x34 + 8, &amount, 4);
    s[0x2971] = 3;
    disk_put(5, s);
    snprintf(other, sizeof other, "%s/other", test_root);
    gdl_host_mkdirs(other);

    CHECK_EQ(gdl_lus_write_saves(user, user, "far", path, sizeof path), 0);
    CHECK_EQ(gdl_lus_load(path, &b), GDL_LUS_OK);
    CHECK(memcmp(b.body[5], s, sizeof s) == 0);
    CHECK_EQ(gdl_lus_apply(other, &b, NULL, backup, sizeof backup, err, sizeof err), 0);
    CHECK_EQ(gdl_lus_read(other, &c), 4);
    CHECK(memcmp(c.body[5], s, sizeof s) == 0);
    memset(&c, 0, sizeof c);
    CHECK_EQ(gdl_lus_apply(other, &c, NULL, backup, sizeof backup, err, sizeof err), 0);
    CHECK_EQ(gdl_lus_load(backup, &c), GDL_LUS_OK);
    CHECK(memcmp(c.body[5], s, sizeof s) == 0);

    /* The hash 0.9.6, 0.9.7 and 0.9.8 gave this save, which they cut (made
     * with each one's own code); for saves they left alone it is today's. */
    memset(&b, 0, sizeof b);
    memcpy(b.body[5], s, sizeof s);
    b.present[5] = 1;
    CHECK_EQ(gdl_lus_hash_098(&b), 0xB67C18A7ul);
    CHECK(gdl_lus_hash(&b) != gdl_lus_hash_098(&b));
    CHECK_EQ(gdl_lus_hash_098(&a), gdl_lus_hash(&a));
    memset(&c, 0, sizeof c);
    CHECK_EQ(gdl_lus_hash_098(&c), 0);
}

/* Linux names the Downloads folder in the player's language
 * (gdl_xdg_folder.h). */
static void downloads(void)
{
#ifdef __linux__
    static const char french[] = "XDG_DESKTOP_DIR=\"$HOME/Bureau\"\nXDG_DOWNLOAD_DIR=\"$HOME/T\xc3\xa9l\xc3\xa9s\"\n";
    static const char none[] = "XDG_DOWNLOAD_DIR=\"$HOME/\"\n";
    char home[GDL_PATH_MAX - 64], path[GDL_PATH_MAX], want[GDL_PATH_MAX];

    snprintf(home, sizeof home, "%.900s/player", user);
    snprintf(path, sizeof path, "%s/.config", home);
    CHECK_EQ(gdl_host_mkdirs(path), 0);
    test_setenv("HOME", home);
    unsetenv("XDG_CONFIG_HOME");
    CHECK(strcmp(gdl_lus_downloads(), "") == 0);
    snprintf(want, sizeof want, "%s/Downloads", home);
    CHECK_EQ(gdl_host_mkdirs(want), 0);
    CHECK(strcmp(gdl_lus_downloads(), want) == 0);
    snprintf(path, sizeof path, "%s/.config/user-dirs.dirs", home);
    test_write(path, none, sizeof none - 1);
    CHECK(strcmp(gdl_lus_downloads(), want) == 0);
    test_write(path, french, sizeof french - 1);
    snprintf(want, sizeof want, "%s/T\xc3\xa9l\xc3\xa9s", home);
    CHECK_EQ(gdl_host_mkdirs(want), 0);
    CHECK(strcmp(gdl_lus_downloads(), want) == 0);
#endif
}

int main(void)
{
    test_make_root("xapi-savebundle");
    snprintf(user, sizeof user, "%s/user", test_root);
    gdl_host_mkdirs(user);
    test_setenv("GDL_USER_DIR", user);
    {
        void gdl_xapi_user_dir_reset(void);
        gdl_xapi_user_dir_reset();
    }
    round_trip();
    refused();
    clamped();
    import();
    use_user("more");
    round_trip();
    clock_back();
#if !defined(_WIN32) && !defined(__SWITCH__) /* the Switch has no limit to set */
    no_room();
#endif
    emptied_and_put_back();
    damaged_made_whole();
    use_user("user");
    prune();
    far_on();
    downloads();
    gdl_host_remove_tree(test_root);
    return check_result("savebundle");
}
