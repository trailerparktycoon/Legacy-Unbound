/* Makes the old saves: plays with a release's own code and leaves its files
 * in GDL_USER_DIR (docs/old-saves.md).
 * tools/scripts/old_saves.py builds this inside the release's own source
 * (release.cmake), so the game's save code, the port's files, its online
 * store and its saves files are all that release's. One scene a run, as
 * one start of the game is:
 *
 *   first          three new characters, played, and the options
 *   again          one of them played on and saved over, and a new one
 *   host, guest    an online game of two: one character played on, and a
 *                  new one, on this console
 *   export         Saves > Export
 *   import <file>  Saves > Import
 *   synced <rev>   what a sync notes once this device's saves are the server's */
#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "savestore.h"
#if __has_include("gdl_savebundle.h")
#include "gdl_savebundle.h"
#include "gdl_sync.h"
#define HAVE_BUNDLES
#endif

#include "characters.h"
#include "game_saves.h"

#define NEED(what)                                                      \
    do {                                                                \
        if (!(what)) {                                                  \
            fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #what);  \
            exit(1);                                                    \
        }                                                               \
    } while (0)

/* The clock the saves files are named by, so making them again gives the
 * same names: 2026-12-10 12:00:00 UTC, whatever the time is. */
time_t time(time_t *t)
{
    if (t)
        *t = 1796904000;
    return 1796904000;
}

static unsigned char rec[GDL_CHAR_SIZE];
static unsigned char prefs[GDL_PREFS_SIZE];

/* Before 0.9.2 the two players share one list of eight. */
static void view(int plyr)
{
#if GDL_STORE_VERSION >= 2
    gdl_store_view(plyr);
#else
    (void)plyr;
#endif
}

/* A character into a slot as the save page does it: the options first. */
static void save(int plyr, int slot)
{
    NEED(gdl_store_slot_ok(plyr, slot));
    view(plyr);
    NEED(game_save_options(prefs));
    NEED(game_save(slot, rec));
    view(-1);
}

static int slot_named(int plyr, const char *name)
{
    char names[8][9];
    int s;

    view(plyr);
    game_list(names);
    view(-1);
    for (s = 0; s < 8; s++)
        if (strcmp(names[s], name) == 0 && gdl_store_slot_ok(plyr, s))
            return s;
    fprintf(stderr, "no %s for player %d\n", name, plyr + 1);
    exit(1);
}

static void play_on(int plyr, int who)
{
    int slot = slot_named(plyr, old_name(who));

    view(plyr);
    NEED(game_load(slot, rec) == 1);
    view(-1);
    old_play(rec);
    save(plyr, slot);
}

static void first(void)
{
    old_options(0, prefs);
    old_character(OLD_EVERY, rec);
    save(0, 0);
    old_character(OLD_VETERAN, rec);
    save(0, 3);
    old_character(OLD_HIDDEN, rec);
    save(0, 7);
}

static void again(void)
{
    old_options(1, prefs);
    play_on(0, OLD_VETERAN);
    old_character(OLD_NEW, rec);
    save(0, 1);
}

/* An online game of two, on the console at `seat`: every console runs the
 * whole game, so both players' saves happen here, and this console's disk
 * takes its own player's. */
static void online(int seat)
{
    static unsigned char set[GDL_STORE_MAX], recs[2][GDL_CHAR_SLOTS * GDL_CHAR_RECORD];
    const unsigned char *r[4] = {recs[0], recs[1], NULL, NULL};
    int n[4] = {0, 0, 0, 0};
    size_t len;

    old_character(OLD_NEW, rec);
    gdl_char_pack(recs[!seat], rec, (unsigned)!seat, 0);
    n[!seat] = 1;
    n[seat] = gdl_store_mine((unsigned)seat, recs[seat]);
    NEED(n[seat] == 3);
    if (seat == 0)
        NEED(gdl_store_own_prefs(prefs));
    else
        old_options(1, prefs);
    len = gdl_store_assign(set, prefs, 3, r, n);
    NEED(gdl_store_load(set, len, (unsigned)seat) == 0);

    play_on(!seat, OLD_NEW);
    if (seat == 0)
        old_options(1, prefs);
    play_on(seat, seat == 0 ? OLD_EVERY : OLD_VETERAN);
    old_character(seat == 0 ? OLD_HOST : OLD_GUEST, rec);
    save(seat, slot_named(seat, "Empty"));
}

#ifdef HAVE_BUNDLES
static void import(const char *user, const char *from)
{
    static GdlLus b;
    char backup[GDL_LUS_PATH], err[256];

    NEED(gdl_lus_load(from, &b) == GDL_LUS_OK);
    NEED(gdl_lus_apply(user, &b, gdl_xapi_save_io(), backup, sizeof backup, err, sizeof err) == 0);
}

static void synced(const char *user, long long rev)
{
    static GdlLus b;
    GdlSyncState st;

    gdl_lus_read(user, &b);
    st.rev = rev;
    st.hash = gdl_lus_hash(&b);
    NEED(gdl_sync_state_save(user, &st) == 0);
}
#endif

int main(int argc, char **argv)
{
    const char *scene = argc > 1 ? argv[1] : "", *user = getenv("GDL_USER_DIR");

    NEED(user && *user);
    if (strcmp(scene, "first") == 0)
        first();
    else if (strcmp(scene, "again") == 0)
        again();
    else if (strcmp(scene, "host") == 0 || strcmp(scene, "guest") == 0)
        online(scene[0] == 'g');
#ifdef HAVE_BUNDLES
    else if (strcmp(scene, "export") == 0)
        NEED(gdl_lus_write_saves(user, user, "saves", NULL, 0) == 0);
    else if (strcmp(scene, "import") == 0 && argc == 3)
        import(user, argv[2]);
    else if (strcmp(scene, "synced") == 0 && argc == 3)
        synced(user, atoll(argv[2]));
#endif
    else
        return 2; /* not in this release */
    return 0;
}
