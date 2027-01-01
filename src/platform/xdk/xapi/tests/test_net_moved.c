/* net_moved: an online game whose host left, so that another player's
 * console is its host now (net.c, "Host migration"), and consoles that want
 * to join it (late_hello):
 *
 *   back    the player who first joined mid-game and dropped before the
 *           host left. It gets in as someone new and plays the session from
 *           its start, its own old game in it. That game's saves stay in
 *           memory: its characters on its disk stay as they are.
 *   closed  someone new, the game closed to new players: it hears so.
 *   new     someone new, at a place nobody has had: it gets in.
 *
 * The real net.c on both sides over loopback, the new host in a process of
 * its own (net_moved_peer.c), and the real saves (savestore.c). */
#include "xdk/xapi.h"

#include "../savestore.h"
#include "../xapi_internal.h"
#include "gdl_net.h"

#include <string.h>

#include "check.h"
#include "net_moved_peer.h"

/* This console's user folder, fresh in each run. */
static char user[512];

static void sign(const void *data, ULONG n, XCALCSIG_SIGNATURE *sig)
{
    HANDLE h = XCalculateSignatureBegin(0);
    XCalculateSignatureUpdate(h, data, n);
    XCalculateSignatureEnd(h, sig);
}

/* Player plyr's character, ALICE with this much gold, to slot 0, as the
 * game saves it (_XBOX_SaveGauntletPlayer, the player's U:\ around it:
 * src/game/patches.txt). */
static void game_save(int plyr, int gold)
{
    static unsigned char data[GDL_CHAR_SIZE] = "ALICE";
    static const WCHAR slot[] = {'0', 0}; /* not L"0": wchar_t is wider off Windows */
    char path[MAX_PATH], file[MAX_PATH];
    XCALCSIG_SIGNATURE sig;
    DWORD put;
    HANDLE h;

    data[0x380] = (unsigned char)gold; /* class 0's */
    data[0x381] = (unsigned char)(gold >> 8);
    gdl_store_view(plyr);
    XDeleteSaveGame("U:\\", slot);
    CHECK_EQ(XCreateSaveGame("U:\\", slot, CREATE_NEW, 0, path, MAX_PATH), ERROR_SUCCESS);
    sign(data, sizeof(data), &sig);
    snprintf(file, sizeof(file), "%sGame.xsv", path);
    h = CreateFileA(file, GENERIC_READ | GENERIC_WRITE, 3, NULL, OPEN_ALWAYS, 0x10000080, NULL);
    CHECK(h != INVALID_HANDLE_VALUE);
    CHECK(WriteFile(h, &sig, 20, &put, NULL) && put == 20);
    CHECK(WriteFile(h, data, sizeof(data), &put, NULL) && put == sizeof(data));
    CloseHandle(h);
    gdl_store_view(-1);
}

/* ALICE's gold on this console's disk, read as a file, as after the game
 * has closed; -1 if there is no whole save. */
static int gold_on_disk(void)
{
    static unsigned char xsv[20 + GDL_CHAR_SIZE];
    char path[GDL_PATH_MAX];
    XCALCSIG_SIGNATURE sig;
    size_t got = 0;
    FILE *f;

    snprintf(path, sizeof(path), "%s/U/000000000030/Game.xsv", user);
    if ((f = fopen(path, "rb")) != NULL) {
        got = fread(xsv, 1, sizeof(xsv), f);
        fclose(f);
    }
    sign(xsv + 20, GDL_CHAR_SIZE, &sig);
    if (got != sizeof(xsv) || memcmp(&sig, xsv, 20) != 0 || memcmp(xsv + 20, "ALICE", 6) != 0)
        return -1;
    return xsv[20 + 0x380] | xsv[20 + 0x381] << 8;
}

int main(int argc, char **argv)
{
    const char *mode, *line = NULL, *said;
    int in, saves = 0;

    if (argc > 1 && strncmp(argv[1], "host-", 5) == 0)
        return moved_host(argv[1] + 5);
    if (argc < 3) {
        fprintf(stderr, "usage: xapi_net_moved back|closed|new <scratch folder>\n");
        return 2;
    }
    mode = argv[1];
    /* The new host's folder: its saves never leave its memory here. */
    snprintf(user, sizeof(user), "%s/net_moved-%s-host", argv[2], mode);
    moved_setenv("GDL_USER_DIR", user);
    moved_start(argv[0], mode);
    snprintf(user, sizeof(user), "%s/net_moved-%s", argv[2], mode);
    gdl_host_remove_tree(user);
    CHECK_EQ(gdl_host_mkdirs(user), 0);
    moved_setenv("GDL_USER_DIR", user);

    game_save(0, 900);
    CHECK_EQ(gold_on_disk(), 900);

    in = moved_join();
    said = gdl_net_refused(&line);
    if (in == 1) {
        /* The game, from its start; each player's save where it was. */
        for (unsigned n = 0; n <= MOVED_LAST && moved_frame(n); n++)
            for (int port = 0; port < 4; port++)
                if (moved_saves(port)) {
                    game_save(port, 111);
                    saves++;
                }
    }
    if (in < 0)
        fprintf(stderr, "no answer that this console takes: it stays at \"Joining...\"\n");
    if (strcmp(mode, "closed") != 0) {
        CHECK_EQ(in, 1);
        CHECK(said == NULL);
        CHECK(saves > 0); /* player 3's old game did save */
    } else {
        CHECK_EQ(in, 0);
        CHECK(said && strcmp(said, "The host closed this game") == 0);
    }
    CHECK_EQ(gold_on_disk(), 900);

    moved_stop();
    gdl_host_remove_tree(user);
    return check_result("xapi_net_moved");
}
