/* net_start: a LAN or online game that fails to start, then a normal game
 * without closing the program (net.c gdl_net_start, savestore.c
 * gdl_store_end). The session's saves were loaded by then: with them still
 * served, players saw the other console's characters in their lists, and
 * what they saved was gone when the game closed. As the host and as a
 * joiner; and a start that works keeps the session's saves. The real net.c
 * against another console over loopback (net_start_peer.c). */
#include "xdk/xapi.h"

#include "../savestore.h"
#include "../xapi_internal.h"

#include <string.h>

#include "check.h"
#include "net_start_peer.h"

/* This console's user folder, fresh in each run. */
static char user[512];

static void sign(const void *data, ULONG n, XCALCSIG_SIGNATURE *sig)
{
    HANDLE h = XCalculateSignatureBegin(0);
    XCalculateSignatureUpdate(h, data, n);
    XCalculateSignatureEnd(h, sig);
}

/* Player plyr saves to slot, as the game does (_XBOX_SaveGauntletPlayer,
 * the player's U:\ around it: src/game/patches.txt). */
static void game_save(int plyr, int slot, const unsigned char *data)
{
    WCHAR name[2] = {(WCHAR)('0' + slot), 0};
    char path[MAX_PATH], file[MAX_PATH];
    XCALCSIG_SIGNATURE sig;
    DWORD put;
    HANDLE h;

    CHECK(gdl_store_slot_ok(plyr, slot));
    gdl_store_view(plyr);
    XDeleteSaveGame("U:\\", name);
    CHECK_EQ(XCreateSaveGame("U:\\", name, CREATE_NEW, 0, path, MAX_PATH), ERROR_SUCCESS);
    sign(data, GDL_CHAR_SIZE, &sig);
    snprintf(file, sizeof(file), "%sGame.xsv", path);
    h = CreateFileA(file, GENERIC_READ | GENERIC_WRITE, 3, NULL, OPEN_ALWAYS, 0x10000080, NULL);
    CHECK(h != INVALID_HANDLE_VALUE);
    CHECK(WriteFile(h, &sig, 20, &put, NULL) && put == 20);
    CHECK(WriteFile(h, data, GDL_CHAR_SIZE, &put, NULL) && put == GDL_CHAR_SIZE);
    CloseHandle(h);
    gdl_store_view(-1);
}

/* The slots with a character in player plyr's list (a mask). */
static int game_list(int plyr)
{
    XGAME_FIND_DATA fd;
    HANDLE find;
    int mask = 0;

    gdl_store_view(plyr);
    find = XFindFirstSaveGame("U:\\", &fd);
    if (find != INVALID_HANDLE_VALUE) {
        do {
            size_t n = strlen(fd.szSaveGameDirectory); /* "...0030\" */
            mask |= 1 << (fd.szSaveGameDirectory[n - 2] - '0');
        } while (XFindNextSaveGame(find, &fd));
        XFindClose(find);
    }
    gdl_store_view(-1);
    return mask;
}

/* Slot's name and gold on this console's disk, read as a file, as after
 * the game has closed; "" if there is no whole save. */
static const char *on_disk(int slot)
{
    static char said[32];
    static unsigned char xsv[20 + GDL_CHAR_SIZE];
    char path[GDL_PATH_MAX];
    XCALCSIG_SIGNATURE sig;
    size_t got = 0;
    FILE *f;

    said[0] = 0;
    snprintf(path, sizeof(path), "%s/U/0000000000%X/Game.xsv", user, slot + '0');
    if ((f = fopen(path, "rb")) != NULL) {
        got = fread(xsv, 1, sizeof(xsv), f);
        fclose(f);
    }
    sign(xsv + 20, GDL_CHAR_SIZE, &sig);
    if (got == sizeof(xsv) && memcmp(&sig, xsv, 20) == 0)
        snprintf(said, sizeof(said), "%.8s %d", (const char *)xsv + 20,
                 xsv[20 + 0x380] | xsv[20 + 0x381] << 8);
    return said;
}

static void check_disk(int slot, const char *want)
{
    const char *is = on_disk(slot);

    if (strcmp(is, want) != 0) {
        fprintf(stderr, "the disk's slot %d: \"%s\", not \"%s\"\n", slot, is, want);
        check_failures++;
    }
}

static unsigned char *character(const char *name, int gold)
{
    static unsigned char s[GDL_CHAR_SIZE];

    memset(s, 0, sizeof(s));
    memcpy(s, name, strlen(name));
    s[0x380] = (unsigned char)gold; /* class 0's */
    s[0x381] = (unsigned char)(gold >> 8);
    return s;
}

static void options(int music)
{
    int opts[8] = {128, 128, 1, 0, 0, 1, 0, 0};
    DWORD put;
    HANDLE h = CreateFileA("T:\\GameOptions.opt", GENERIC_READ | GENERIC_WRITE, 3, NULL, OPEN_ALWAYS, 0, NULL);

    opts[0] = music;
    CHECK(WriteFile(h, opts, sizeof(opts), &put, NULL) && put == sizeof(opts));
    CloseHandle(h);
}

/* A normal game with four players on this console: every one sees its
 * characters, player 2 plays ALICE on, and the others each make a new one. */
static void local_game(void)
{
    unsigned char prefs[GDL_PREFS_SIZE];

    CHECK(!gdl_store_active());
    for (int plyr = 0; plyr < 4; plyr++)
        CHECK_EQ(game_list(plyr), 1 << 0 | 1 << 2);
    game_save(0, 3, character("ONE", 1));
    game_save(1, 0, character("ALICE", 555));
    game_save(1, 4, character("TWO", 2));
    game_save(2, 5, character("THREE", 3));
    game_save(3, 6, character("FOUR", 4));
    options(77);
    check_disk(0, "ALICE 555");
    check_disk(2, "BOB 200");
    check_disk(3, "ONE 1");
    check_disk(4, "TWO 2");
    check_disk(5, "THREE 3");
    check_disk(6, "FOUR 4");
    CHECK(gdl_store_own_prefs(prefs) && prefs[0] == 77);
    for (int plyr = 0; plyr < 4; plyr++)
        CHECK_EQ(game_list(plyr), 1 << 0 | 1 << 2 | 1 << 3 | 1 << 4 | 1 << 5 | 1 << 6);
}

/* A session that started, this console player `me` (0 or 1): each player
 * has its own characters, and only this console's reach its disk. */
static void session(int me)
{
    CHECK(gdl_store_active());
    CHECK_EQ(game_list(me), 1 << 0 | 1 << 2);
    CHECK_EQ(game_list(!me), 1 << 7);
    game_save(me, 0, character("ALICE", 900));
    game_save(me, 5, character("NEW", 5));
    game_save(!me, 7, character("FRIEND", 700));
    game_save(!me, 2, character("FRIEND", 200));
    check_disk(0, "ALICE 900");
    check_disk(2, "BOB 200");
    check_disk(5, "NEW 5");
    check_disk(7, "");
}

int main(int argc, char **argv)
{
    static unsigned char as_host[GDL_CHAR_RECORD], as_joiner[GDL_CHAR_RECORD];
    const char *mode;

    if (argc < 3) {
        fprintf(stderr, "usage: xapi_net_start host|join|host-again|join-again <scratch folder>\n");
        return 2;
    }
    mode = argv[1];
    snprintf(user, sizeof(user), "%s/net_start-%s", argv[2], mode);
    gdl_host_remove_tree(user);
    CHECK_EQ(gdl_host_mkdirs(user), 0);
    peer_setenv("GDL_USER_DIR", user);
    peer_setenv("GDL_NET_BIND", "127.0.0.1");
    peer_setenv("GDL_NET_DELAY", "2"); /* no wait for pings */

    /* This console has ALICE in slot 0 and BOB in slot 2, the other one a
     * character in slot 7. */
    game_save(0, 0, character("ALICE", 100));
    game_save(0, 2, character("BOB", 200));
    options(128);
    gdl_char_pack(as_host, character("FRIEND", 7), 0, 7);
    gdl_char_pack(as_joiner, character("FRIEND", 7), 1, 7);

    if (strcmp(mode, "host") == 0) {
        CHECK(!peer_run_host(PEER_LOST, as_joiner, 1));
        local_game();
    } else if (strcmp(mode, "join") == 0) {
        CHECK(!peer_run_join(PEER_LOST, as_host, 1));
        local_game();
    } else if (strcmp(mode, "host-again") == 0) {
        /* A join that failed, then a game hosted that starts: its saves
         * need more room than the ones the join got. */
        CHECK(!peer_run_join(PEER_LOST, as_host, 1));
        CHECK(peer_run_host(PEER_FINE, as_joiner, 1));
        session(0);
    } else {
        CHECK(!peer_run_host(PEER_LOST, as_joiner, 1));
        CHECK(peer_run_join(PEER_FINE, as_host, 1));
        session(1);
    }

    gdl_host_remove_tree(user);
    return check_result("xapi_net_start");
}
