/* The game's own options (GamePrefs: music and effects volume, stereo,
 * screen position, difficulty, compass, multiplayer): read as the game
 * starts, saved as they change, and each player's own in a LAN or online
 * game (docs/pc-settings.md, docs/netplay.md "Each player's own options").
 *
 * The game reads T:\GameOptions.opt only once there is a character's save,
 * never applies the volumes it read, and writes the file only when a
 * character's save is made. So init_prefs calls gdl_game_prefs_init, which
 * reads this console's file before OptionsSetup applies it, and DoOptions
 * calls gdl_game_prefs_poll each frame (src/game/patches.txt): when
 * GamePrefs differs from what was last written it goes to the file through
 * the store's crash-safe write. A slider held down writes at most every
 * WRITE_US.
 *
 * In a session the difficulty and the multiplayer mode are the session's
 * (gdl_net_session_prefs). The rest changes only what a console shows and
 * plays, so it is the console's own (`own`): the menus run on every console
 * on the same pads, and a change counts only where the menu's player is
 * (gdl_prefs_mine). It is made once, in the frame that player's console runs
 * live, and kept in `own` at that frame's end (gdl_game_prefs_frame_end),
 * before a rollback can go back over it: the replay doesn't make it again.
 * The host's options file, a live copy of the host's game and the older
 * state of a rollback or a resync can all put other values in GamePrefs:
 * the next poll puts this console's back. What goes to the file is within
 * the game's limits (gdl_prefs_clamp) whatever GamePrefs holds: the game
 * reads the file unchecked. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "gdl_charrec.h"
#include "gdl_net.h"
#include "gdl_platform.h"
#include "prefs_save.h"

struct PREFS;
extern struct PREFS GamePrefs;
extern int gdl_net_replaying, gdl_net_catching_up;                                       /* net.c */
int gdl_save_put_real_file(const char *xbox_path, const unsigned char *data, size_t n); /* save.c */
int gdl_store_active(void);                                                              /* savestore.c */
int gdl_store_own_prefs(unsigned char prefs[GDL_PREFS_SIZE]);                            /* savestore.c */
void gdl_wt_mark(void *p, unsigned long n);                                              /* netstate_track.c */
void OptionsSetup(void); /* the game's: the volumes, stereo and screen position in GamePrefs applied */

#define WRITE_US 250000u
/* Longer than this since the last poll: the menu was closed meanwhile, so
 * what GamePrefs holds now is taken as written (the game loads it). */
#define AWAY_US 500000u

/* PREFS (decomp include/game/memcard.h): both volumes, stereo and the
 * screen position, then the difficulty, the compass, the multiplayer mode. */
#define DIFFICULTY 0x14
#define COMPASS 0x18
#define MULTIPLAYER 0x1C

static unsigned char written[GDL_PREFS_SIZE];
static unsigned char own[GDL_PREFS_SIZE]; /* this console's; its personal fields count */
static int have_own, unsaved;
static int touched; /* this frame may have changed them: its end keeps what they are */
static uint64_t last_poll, last_write;

static void copy_personal(unsigned char *to, const unsigned char *from)
{
    memcpy(to, from, DIFFICULTY);
    memcpy(to + COMPASS, from + COMPASS, 4);
}

static int same_personal(const unsigned char *a, const unsigned char *b)
{
    return memcmp(a, b, DIFFICULTY) == 0 && memcmp(a + COMPASS, b + COMPASS, 4) == 0;
}

static int in_session(void)
{
    return gdl_net_active() || gdl_store_active();
}

int gdl_prefs_mine(int pidx)
{
    if (!gdl_net_active())
        return 1;
    /* A replayed frame, or one a late joiner catches up on, was played
     * before: what it changed is already kept. */
    if (gdl_net_replaying || gdl_net_catching_up)
        return 0;
    return (pidx < 0 ? 0 : pidx) == gdl_net_local_port();
}

int gdl_prefs_change(int pidx)
{
    if (!gdl_prefs_mine(pidx))
        return 0;
    touched = 1;
    return 1;
}

int gdl_prefs_session(void)
{
    return in_session();
}

void gdl_game_prefs_init(void)
{
    unsigned char *now = (unsigned char *)&GamePrefs;
    unsigned char file[GDL_PREFS_SIZE];

    if (gdl_store_own_prefs(file)) {
        if (in_session())
            copy_personal(now, file);
        else
            memcpy(now, file, sizeof file);
        gdl_wt_mark(now, GDL_PREFS_SIZE);
    }
    memcpy(own, now, sizeof own);
    have_own = 1;
}

void gdl_game_prefs_loaded(void)
{
    if (!have_own)
        return;
    copy_personal((unsigned char *)&GamePrefs, own);
    gdl_wt_mark(&GamePrefs, GDL_PREFS_SIZE);
    OptionsSetup();
}

void gdl_game_prefs_frame_end(void)
{
    const unsigned char *now = (const unsigned char *)&GamePrefs;

    if (!touched || !have_own || !in_session() || gdl_net_replaying || gdl_net_catching_up)
        return;
    touched = 0;
    if (same_personal(now, own))
        return;
    copy_personal(own, now);
    /* A live copy can have come in since the player's change. */
    gdl_prefs_clamp(own);
    unsaved = 1;
}

/* A session's frame: this console's own values over whatever else GamePrefs
 * holds by now, and what its player changed saved over the personal fields
 * of its own file, whose difficulty and multiplayer mode stay. */
static void session_poll(uint64_t t)
{
    unsigned char *now = (unsigned char *)&GamePrefs;
    unsigned char file[GDL_PREFS_SIZE];

    if (!have_own || gdl_net_replaying || gdl_net_catching_up)
        return;
    /* `touched` still set: that frame was cut short, its change undone with
     * it, and it runs again (rollback.c's barrier). */
    if (touched || !same_personal(now, own))
        gdl_game_prefs_loaded();
    touched = 0;
    if (!unsaved || t - last_write < WRITE_US)
        return;
    last_write = t;
    if (!gdl_store_own_prefs(file)) {
        memset(file, 0, sizeof file);
        file[DIFFICULTY] = 1; /* the game's defaults (init_prefs) */
    }
    copy_personal(file, own);
    if (gdl_save_put_real_file("T:\\GameOptions.opt", file, sizeof file) != 0)
        fprintf(stderr, "gdl: options: the game's options weren't saved\n");
    else
        unsaved = 0;
}

void gdl_game_prefs_poll(void)
{
    const unsigned char *now = (const unsigned char *)&GamePrefs;
    unsigned char file[GDL_PREFS_SIZE];
    uint64_t t = gdl_clock_us();
    int away = !last_poll || t - last_poll > AWAY_US;

    last_poll = t;
    if (in_session()) {
        session_poll(t);
        memcpy(written, now, sizeof written);
        return;
    }
    touched = 0;
    memcpy(own, now, sizeof own);
    if (away) {
        memcpy(written, now, sizeof written);
        return;
    }
    if (memcmp(written, now, sizeof written) == 0 || t - last_write < WRITE_US)
        return;
    last_write = t;
    memcpy(file, now, sizeof file);
    gdl_prefs_clamp(file);
    if (gdl_save_put_real_file("T:\\GameOptions.opt", file, sizeof file) != 0) {
        fprintf(stderr, "gdl: options: the game's options weren't saved\n");
        return;
    }
    memcpy(written, now, sizeof written);
}
