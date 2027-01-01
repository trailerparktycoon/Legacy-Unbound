/* Loads an old release's saves with today's code (docs/old-saves.md): one
 * start of the game in GDL_USER_DIR, a copy of a folder that play.c left.
 * tools/scripts/old_saves.py runs it on every release's folders.
 *
 *   old_load <scene> <as> cut|whole
 *
 *   alone     as the game does offline: the list, every character, the
 *             options, and one character saved over
 *   host      an online game with these saves, as its host
 *   guest     the same as a guest
 *   moved     to another device: Export, Import, the release's own saves
 *             files, and what its last sync noted
 *   cut_off   the last save of a slot was cut off: its .bak is left
 *   deleted   cut off sooner: the slot's folder.old is left
 *
 * cut: the release held a character to limits of its own on its way into an
 * online game or a saves file, as those before 0.9.9 did
 * (gdl_char_cut_098). */
#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "gdl_savebundle.h"
#include "gdl_sync.h"
#include "xdk/xapi/savestore.h"
#include "xdk/xapi/tests/check.h"

#include "characters.h"
#include "game_saves.h"

/* What a folder should hold: who is in each slot (-1: no one), made again
 * from characters.c. */
typedef struct Saves {
    int who[GDL_CHAR_SLOTS];
    unsigned char rec[GDL_CHAR_SLOTS][GDL_CHAR_SIZE];
} Saves;

static const char *user, *scene;
static int cuts;

static void none(Saves *s)
{
    int i;

    memset(s, 0, sizeof *s);
    for (i = 0; i < GDL_CHAR_SLOTS; i++)
        s->who[i] = -1;
}

static void put(Saves *s, int slot, int who)
{
    s->who[slot] = who;
    old_character(who, s->rec[slot]);
}

static void cut(Saves *s)
{
    int i;

    for (i = 0; cuts && i < GDL_CHAR_SLOTS; i++)
        if (s->who[i] >= 0)
            gdl_char_cut_098(s->rec[i]);
}

/* The slot play.c plays on in a scene. */
static int played(const char *in)
{
    return strcmp(in, "host") == 0 ? 0 : 3;
}

/* The scene's folder, by what play.c does in it. */
static void made(const char *in, Saves *s)
{
    int taken = strcmp(in, "taken") == 0, slot;

    if (taken)
        in = "host"; /* another device's saves, imported here */
    slot = played(in);
    none(s);
    put(s, 0, OLD_EVERY);
    put(s, 1, strcmp(in, "host") == 0 ? OLD_HOST : strcmp(in, "guest") == 0 ? OLD_GUEST : OLD_NEW);
    put(s, 3, OLD_VETERAN);
    put(s, 7, OLD_HIDDEN);
    if (cuts && strcmp(in, "alone") != 0)
        gdl_char_cut_098(s->rec[slot]);
    old_play(s->rec[slot]);
    if (taken)
        cut(s);
}

/* got is the character as it was saved. */
static void same(const char *in, int slot, const unsigned char *got, const unsigned char *want)
{
    unsigned i, n = 0, at = 0;

    for (i = 0; i < GDL_CHAR_SIZE; i++)
        if (got[i] != want[i] && n++ == 0)
            at = i;
    if (n) {
        fprintf(stderr, "%s, slot %d: %u bytes are not as saved, the first at 0x%X: %02X, not %02X\n", in, slot, n, at,
                got[at], want[at]);
        check_failures++;
    }
}

/* The character select's list and every load in it. */
static void game_has(int plyr, const Saves *want)
{
    static unsigned char got[GDL_CHAR_SIZE];
    char names[GDL_CHAR_SLOTS][9];
    unsigned over;
    int s;

    gdl_store_view(plyr);
    game_list(names);
    for (s = 0; s < GDL_CHAR_SLOTS; s++) {
        const char *name = want->who[s] < 0 ? "Empty" : old_name(want->who[s]);
        int r = game_load(s, got);

        if (strcmp(names[s], name) != 0 || r != (want->who[s] < 0 ? -1 : 1)) {
            fprintf(stderr, "the game, slot %d: \"%s\" (load %d), not \"%s\"\n", s, names[s], r, name);
            check_failures++;
        } else if (r == 1) {
            same("the game", s, got, want->rec[s]);
            if ((over = gdl_char_clamp(got)) != 0) {
                fprintf(stderr, "the game, slot %d: %u fields are over today's limits (charrec.c)\n", s, over);
                check_failures++;
            }
        }
    }
    gdl_store_view(-1);
}

static void bundle_has(const char *in, const GdlLus *b, const Saves *want)
{
    int s;

    for (s = 0; s < GDL_CHAR_SLOTS; s++) {
        GdlLusSlotInfo info;

        gdl_lus_slot_info(b, s, &info);
        if (info.present != (want->who[s] >= 0) || (info.present && strcmp(info.name, old_name(want->who[s])) != 0)) {
            fprintf(stderr, "%s, slot %d: \"%s\", not \"%s\"\n", in, s, info.present ? info.name : "",
                    want->who[s] < 0 ? "" : old_name(want->who[s]));
            check_failures++;
        } else if (info.present) {
            same(in, s, b->body[s], want->rec[s]);
        }
    }
}

/* The disk's saves, as Export and a sync read them. */
static void disk_has(const char *folder, const Saves *want)
{
    static GdlLus b;

    gdl_lus_read(folder, &b);
    bundle_has("the disk", &b, want);
}

/* The options in the folder: the guest never saved its host's. */
static void options(int *want)
{
    old_options(strcmp(scene, "guest") != 0, want);
}

static void game_has_options(void)
{
    int want[8], got[8], i;

    options(want);
    game_load_options(got);
    for (i = 0; i < 8; i++)
        if (i != 2) /* mono or stereo is the console's own setting */
            CHECK_EQ(got[i], want[i]);
}

/* A character played on and saved over, by player plyr (-1: alone). */
static void play_on(int plyr, Saves *want)
{
    int prefs[8], slot = 3;

    options(prefs);
    old_play(want->rec[slot]);
    CHECK(gdl_store_slot_ok(plyr < 0 ? 0 : plyr, slot));
    gdl_store_view(plyr);
    CHECK(game_save_options(prefs));
    CHECK(game_save(slot, want->rec[slot]));
    gdl_store_view(-1);
    game_has(plyr, want);
    disk_has(user, want);
}

/* An online game of two, up to where the game reads the saves (net.c): this
 * console at `seat` with the folder's, the other with a new character. */
static void online(int seat, Saves *want)
{
    static unsigned char set[GDL_STORE_MAX], recs[2][GDL_CHAR_SLOTS * GDL_CHAR_RECORD], rec[GDL_CHAR_SIZE];
    const unsigned char *r[4] = {recs[0], recs[1], NULL, NULL};
    int n[4] = {0, 0, 0, 0}, prefs[8], own[8], s, count = 0;

    for (s = 0; s < GDL_CHAR_SLOTS; s++)
        count += want->who[s] >= 0;
    old_character(OLD_NEW, rec);
    gdl_char_pack(recs[!seat], rec, (unsigned)!seat, 0);
    n[!seat] = 1;
    n[seat] = gdl_store_mine((unsigned)seat, recs[seat]);
    CHECK_EQ(n[seat], count);
    options(prefs);
    CHECK(gdl_store_own_prefs((unsigned char *)own));
    CHECK(memcmp(own, prefs, sizeof own) == 0);
    CHECK_EQ(gdl_store_load(set, gdl_store_assign(set, (unsigned char *)own, 3, r, n), (unsigned)seat), 0);
    game_has_options();
    game_has(seat, want);
    play_on(seat, want);
}

/* What the last sync noted: the server has the saves this device sent, or
 * the ones it took, which are the folder's now. */
static void synced(const GdlLus *here, const GdlLus *sent)
{
    GdlSyncState st;
    GdlSyncHash h, server;
    int took = strcmp(scene, "taken") == 0;

    gdl_sync_state_load(user, &st);
    CHECK_EQ(st.rev, took ? 2 : 1);
    h.hash = gdl_lus_hash(here);
    h.hash_098 = gdl_lus_hash_098(here);
    server.hash = gdl_lus_hash(took ? here : sent);
    server.hash_098 = gdl_lus_hash_098(took ? here : sent);
    /* Before 0.9.9 the server was sent a cut copy, which the whole saves
     * go over. */
    CHECK_EQ(gdl_sync_decide(&st, st.rev, server, h), cuts && !took ? GDL_SYNC_DO_PUSH : GDL_SYNC_DO_NOTHING);
}

static void moved(const Saves *want)
{
    static GdlLus here, b;
    static Saves then;
    GdlLusFile files[4];
    char dir[GDL_LUS_PATH], other[GDL_LUS_PATH], path[GDL_LUS_PATH], backup[GDL_LUS_PATH], err[256] = "";
    const char *dirs[3] = {user, dir, NULL};
    int n;

    gdl_lus_backup_dir(user, dir, sizeof dir);
    n = gdl_lus_list(dirs, files, 4);

    /* Exported, and imported by the launcher of a device with no saves. */
    disk_has(user, want);
    gdl_lus_read(user, &here);
    snprintf(other, sizeof other, "%s/other device", user);
    CHECK_EQ(gdl_lus_write_saves(user, other, "saves", path, sizeof path), 0);
    CHECK_EQ(gdl_lus_load(path, &b), GDL_LUS_OK);
    bundle_has("the export", &b, want);
    CHECK_EQ(gdl_lus_apply(other, &b, NULL, backup, sizeof backup, err, sizeof err), 0);
    disk_has(other, want);

    /* The release's own saves file, imported by the game: its Export of
     * the saves played alone, or the backup its own Import kept of them. */
    if (n == 0)
        return;
    CHECK_EQ(n, 1);
    CHECK_EQ(gdl_lus_load(files[0].path, &b), GDL_LUS_OK);
    made("alone", &then);
    cut(&then);
    bundle_has("the saves file", &b, &then);
    synced(&here, &b);
    CHECK_EQ(gdl_lus_apply(user, &b, gdl_xapi_save_io(), backup, sizeof backup, err, sizeof err), 0);
    game_has(-1, &then);
    CHECK_EQ(gdl_lus_load(backup, &b), GDL_LUS_OK);
    bundle_has("the backup", &b, want);
}

/* path without the file, if there is one. */
static int lose(const char *path)
{
    return remove(path) == 0;
}

static int there(const char *path)
{
    FILE *f = fopen(path, "rb");

    if (f)
        fclose(f);
    return f != NULL;
}

/* Every slot with a copy from before its last save has lost that save: the
 * game takes the copy. */
static void lost(int deleted, Saves *want)
{
    static Saves before;
    char dir[1024], xsv[1100], bak[1100], old[1100];
    int s;

    none(&before);
    if (strcmp(scene, "taken") == 0 && !deleted)
        made("alone", &before);
    else
        put(&before, played(scene), played(scene) == 0 ? OLD_EVERY : OLD_VETERAN);
    for (s = 0; s < GDL_CHAR_SLOTS; s++) {
        snprintf(dir, sizeof dir, "%s/U/00000000003%d", user, s);
        snprintf(xsv, sizeof xsv, "%s/Game.xsv", dir);
        snprintf(bak, sizeof bak, "%s/Game.xsv.bak", dir);
        snprintf(old, sizeof old, "%s.old/Game.xsv", dir);
        if (!there(deleted ? old : bak))
            continue;
        CHECK(lose(xsv));
        if (deleted)
            CHECK(lose(bak));
        CHECK(before.who[s] >= 0);
        want->who[s] = before.who[s];
        memcpy(want->rec[s], before.rec[s], GDL_CHAR_SIZE);
    }
    game_has(-1, want);
    disk_has(user, want);
}

int main(int argc, char **argv)
{
    static Saves want;
    const char *as = argc > 2 ? argv[2] : "";

    user = getenv("GDL_USER_DIR");
    if (argc != 4 || !user || !*user) {
        fprintf(stderr, "old_load <scene> <as> cut|whole, in GDL_USER_DIR (tools/scripts/old_saves.py)\n");
        return 2;
    }
    scene = argv[1];
    cuts = strcmp(argv[3], "cut") == 0;
    made(scene, &want);
    if (strcmp(as, "alone") == 0) {
        game_has_options();
        game_has(-1, &want);
        disk_has(user, &want);
        play_on(-1, &want);
    } else if (strcmp(as, "host") == 0 || strcmp(as, "guest") == 0) {
        online(as[0] == 'g', &want);
    } else if (strcmp(as, "moved") == 0) {
        moved(&want);
    } else if (strcmp(as, "cut_off") == 0 || strcmp(as, "deleted") == 0) {
        lost(as[0] == 'd', &want);
    } else {
        return 2;
    }
    return check_result("old_load");
}
