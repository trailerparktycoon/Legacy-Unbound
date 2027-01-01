/* prefs_save.c: the game's own options read and applied as the game
 * starts, written as they change, at most every 250 ms, and not for what
 * the menu found when it opened; in a netplay session each console's own,
 * through rollbacks, resyncs and live copies; always within the game's
 * limits (charrec.c's gdl_prefs_clamp). The clock, the session, the file,
 * OptionsSetup, the menu pages and the rollback are stubs. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "../prefs_save.h"

unsigned char GamePrefs[32];
static uint64_t now_us;
static int net, store, writes, no_file, applied, local;
int gdl_net_replaying, gdl_net_catching_up;
static unsigned char file[32];

uint64_t gdl_clock_us(void)
{
    return now_us;
}
int gdl_net_active(void)
{
    return net;
}
int gdl_store_active(void)
{
    return store;
}
int gdl_save_put_real_file(const char *xbox_path, const unsigned char *data, size_t n)
{
    if (strcmp(xbox_path, "T:\\GameOptions.opt") != 0 || n != sizeof file)
        return -1;
    memcpy(file, data, n);
    writes++;
    return 0;
}

int gdl_store_own_prefs(unsigned char prefs[32])
{
    if (no_file)
        return 0;
    memcpy(prefs, file, sizeof file);
    return 1;
}
int gdl_net_local_port(void)
{
    return local;
}
void gdl_wt_mark(void *p, unsigned long n)
{
    (void)p;
    (void)n;
}
void OptionsSetup(void)
{
    applied++;
}

static int fails;
#define CHECK(c)                                                                                                       \
    do {                                                                                                               \
        if (!(c)) {                                                                                                    \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c);                                                        \
            fails++;                                                                                                   \
        }                                                                                                              \
    } while (0)

/* The menu's frames for ms milliseconds, 33 ms each: the end of the one a
 * change was just made in, then the next one's poll. */
static void frames(int ms)
{
    for (int t = 0; t < ms; t += 33) {
        gdl_game_prefs_frame_end();
        now_us += 33000;
        gdl_game_prefs_poll();
    }
}

/* Byte offsets into PREFS: effects, music, stereo, the screen's place,
 * difficulty, compass, mode. */
enum { SFX = 0, MUSIC = 4, STEREO = 8, DX = 0xC, DY = 0x10, DIFF = 0x14, COMPASS = 0x18, MODE = 0x1C };

static void put_int(unsigned char *p, int at, int v)
{
    memcpy(p + at, &v, 4);
}

static int get_int(const unsigned char *p, int at)
{
    int v;
    memcpy(&v, p + at, 4);
    return v;
}

/* Whatever is in GamePrefs, the file gets what the game could have put
 * there; the ends of the menus' own ranges go to it as they are. */
static void within_limits(void)
{
    int w;

    memset(GamePrefs, 0, sizeof GamePrefs);
    gdl_game_prefs_init();
    frames(600);
    w = writes;
    put_int(GamePrefs, SFX, 255);
    put_int(GamePrefs, MUSIC, 0);
    put_int(GamePrefs, STEREO, 1);
    put_int(GamePrefs, DX, -128);
    put_int(GamePrefs, DY, 40);
    put_int(GamePrefs, DIFF, 2);
    put_int(GamePrefs, COMPASS, 1);
    put_int(GamePrefs, MODE, 2);
    frames(600);
    CHECK(writes == w + 1 && memcmp(file, GamePrefs, sizeof file) == 0);

    /* Alone, with values no menu gives. */
    put_int(GamePrefs, DIFF, 0x7FFFFFFF);
    put_int(GamePrefs, DX, 100000);
    frames(600);
    CHECK(writes == w + 2 && get_int(file, DIFF) == 2 && get_int(file, DX) == 256 && get_int(file, SFX) == 255);

    /* In a session a live copy in the frame of this player's own change:
     * kept and saved within the limits, and put right in the game. */
    net = store = 1;
    local = 1;
    CHECK(gdl_prefs_change(1));
    put_int(GamePrefs, SFX, -7);
    put_int(GamePrefs, MUSIC, 4000);
    put_int(GamePrefs, COMPASS, 55);
    frames(600);
    CHECK(writes == w + 3 && get_int(file, SFX) == 0 && get_int(file, MUSIC) == 255 && get_int(file, COMPASS) == 1);
    CHECK(get_int(GamePrefs, SFX) == 0 && get_int(GamePrefs, MUSIC) == 255 && get_int(GamePrefs, COMPASS) == 1);
    net = store = 0;
}

static void session(void)
{
    int w;

    /* A joiner: its own file, the session's difficulty and mode. */
    memset(file, 0, sizeof file);
    file[SFX] = 40;
    file[MUSIC] = 30;
    file[DIFF] = 2;
    file[COMPASS] = 1;
    memset(GamePrefs, 0, sizeof GamePrefs);
    GamePrefs[SFX] = GamePrefs[MUSIC] = 128;
    GamePrefs[DIFF] = 1;
    net = store = 1;
    local = 1;
    gdl_game_prefs_init();
    CHECK(GamePrefs[SFX] == 40 && GamePrefs[MUSIC] == 30 && GamePrefs[COMPASS] == 1 && GamePrefs[DIFF] == 1);

    /* The game reads the host's file: this console's own come back. */
    GamePrefs[SFX] = 200;
    GamePrefs[COMPASS] = 0;
    GamePrefs[DIFF] = 0;
    applied = 0;
    gdl_game_prefs_loaded();
    CHECK(GamePrefs[SFX] == 40 && GamePrefs[COMPASS] == 1 && GamePrefs[DIFF] == 0 && applied == 1);

    /* Another player's menu changes nothing here; the session's options do change. */
    w = writes;
    CHECK(!gdl_prefs_change(0) && !gdl_prefs_mine(0));
    GamePrefs[MODE] = 2;
    frames(600);
    CHECK(writes == w && GamePrefs[MODE] == 2);

    /* This player's does, saved with the file's own difficulty and mode. */
    CHECK(gdl_prefs_change(1));
    GamePrefs[MUSIC] = 90;
    frames(600);
    CHECK(writes == w + 1 && file[MUSIC] == 90 && file[SFX] == 40 && file[DIFF] == 2 && file[MODE] == 0);

    /* A live copy (or a resync) puts other values in: undone and applied. */
    applied = 0;
    GamePrefs[MUSIC] = 180;
    GamePrefs[COMPASS] = 0;
    frames(33);
    CHECK(GamePrefs[MUSIC] == 90 && GamePrefs[COMPASS] == 1 && applied == 1);
    CHECK(writes == w + 1);

    /* Replayed and caught-up frames change nothing, even its own player's. */
    gdl_net_replaying = 1;
    CHECK(!gdl_prefs_change(1));
    gdl_net_replaying = 0;
    gdl_net_catching_up = 1;
    CHECK(!gdl_prefs_change(1));
    gdl_net_catching_up = 0;

    /* No file yet: the change goes over the game's defaults. */
    no_file = 1;
    CHECK(gdl_prefs_change(1));
    GamePrefs[SFX] = 7;
    frames(600);
    CHECK(file[SFX] == 7 && file[DIFF] == 1);
    no_file = 0;
    net = store = 0;
}

/* ---- A session whose frames are gone back over (rollback.c) ---------- */

/* What a snapshot holds of all this. */
typedef struct {
    unsigned char prefs[32];
    int page;       /* optmenu_active: 8 Audio, 12 Compass, else none open */
    int music, sfx; /* the two sliders' vol */
} State;

#define NFRAMES 4096
enum { NONE, MUSIC_DOWN, SFX_UP, PRESS_STEREO, COMPASS_ON, HARD, SHOTS };
static State slot[NFRAMES]; /* each frame end */
static int pad[NFRAMES];    /* what each frame's pad held */
static int frame_no, page, music_slider, sfx_slider, menu_player;
static int heard_music, heard_stereo; /* the sound engine's: in no snapshot */
static unsigned rng;

static void take(State *s)
{
    memcpy(s->prefs, GamePrefs, sizeof s->prefs);
    s->page = page;
    s->music = music_slider;
    s->sfx = sfx_slider;
}

static void put(const State *s)
{
    memcpy(GamePrefs, s->prefs, sizeof s->prefs);
    page = s->page;
    music_slider = s->music;
    sfx_slider = s->sfx;
}

/* DoOptions' Audio and Compass pages as src/game/patches.txt has them, and
 * two shared options, which every console and every replay changes. */
static void do_options(int key)
{
    gdl_game_prefs_poll();
    if (key == HARD)
        GamePrefs[DIFF] = 2;
    if (key == SHOTS)
        GamePrefs[MODE] = 1;
    if (page == 8) {
        if (gdl_prefs_session()) {
            music_slider = GamePrefs[MUSIC];
            sfx_slider = GamePrefs[SFX];
        }
        if (!gdl_prefs_change(menu_player))
            return;
        if (key == MUSIC_DOWN) {
            music_slider = music_slider < 2 ? 0 : music_slider - 2;
            heard_music = music_slider;
            GamePrefs[MUSIC] = (unsigned char)music_slider;
        } else if (key == SFX_UP) {
            sfx_slider = sfx_slider > 253 ? 255 : sfx_slider + 2;
            GamePrefs[SFX] = (unsigned char)sfx_slider;
        } else if (key == PRESS_STEREO) {
            GamePrefs[STEREO] ^= 1;
            heard_stereo = GamePrefs[STEREO];
        }
    } else if (page == 12 && key == COMPASS_ON) {
        if (gdl_prefs_change(menu_player))
            GamePrefs[COMPASS] = 1;
    }
}

/* One frame of the main loop, live. */
static void frame(int key)
{
    pad[frame_no] = key;
    do_options(key);
    gdl_game_prefs_frame_end();
    take(&slot[frame_no++]);
    now_us += 33000;
}

/* A wrong guess found at the newest frame's end: the state `depth` frames
 * back, then those frames again on the same pads. */
static void go_back(int depth)
{
    put(&slot[frame_no - depth - 1]);
    gdl_net_replaying = 1;
    for (int k = frame_no - depth; k < frame_no; k++) {
        do_options(pad[k]);
        gdl_game_prefs_frame_end();
        take(&slot[k]);
    }
    gdl_net_replaying = 0;
}

/* A frame a read or a load cuts short (rollback.c's barrier): the state of
 * `depth` frames before it, those again, then the frame itself, live. */
static void cut_short(int key, int depth)
{
    do_options(key);
    go_back(depth);
    frame(key);
}

static void host_values(void)
{
    GamePrefs[SFX] = 10;
    GamePrefs[MUSIC] = 20;
    GamePrefs[STEREO] = 0;
    GamePrefs[COMPASS] = 1;
    music_slider = 20;
    sfx_slider = 10;
}

/* A joiner (player 2) with its own file, `open` the page it has open. */
static void join(int open)
{
    memset(file, 0, sizeof file);
    file[SFX] = 100;
    file[MUSIC] = 200;
    file[STEREO] = 1;
    memset(GamePrefs, 0, sizeof GamePrefs);
    GamePrefs[DIFF] = 1;
    net = store = local = menu_player = 1;
    frame_no = 0;
    now_us += 10000000;
    writes = 0;
    gdl_game_prefs_init();
    page = open;
    music_slider = heard_music = GamePrefs[MUSIC];
    sfx_slider = GamePrefs[SFX];
    heard_stereo = GamePrefs[STEREO];
    for (int i = 0; i < 20; i++)
        frame(NONE);
    CHECK(writes == 0);
}

static void idle(int n)
{
    while (n-- > 0)
        frame(NONE);
}

static int chance(int percent)
{
    rng = rng * 1103515245u + 12345u;
    return (int)((rng >> 16) % 100) < percent;
}

static void rollbacks(void)
{
    /* One press, the go-back over it found 0 to 7 frames later. */
    for (int late = 0; late < 8; late++) {
        join(8);
        frame(PRESS_STEREO);
        idle(late);
        go_back(late + 1);
        idle(1);
        CHECK(GamePrefs[STEREO] == 0); /* right again by the next frame */
        idle(20);
        CHECK(GamePrefs[STEREO] == 0 && heard_stereo == 0 && file[STEREO] == 0 && writes == 1);

        join(12);
        frame(COMPASS_ON);
        idle(late);
        go_back(late + 1);
        idle(20);
        CHECK(GamePrefs[COMPASS] == 1 && file[COMPASS] == 1 && writes == 1);
    }

    /* Two presses are two, with a go-back after every frame. */
    join(8);
    for (int i = 0; i < 12; i++) {
        frame(i == 2 || i == 7 ? PRESS_STEREO : NONE);
        go_back(1 + i % 5);
    }
    idle(20);
    CHECK(GamePrefs[STEREO] == 1 && heard_stereo == 1 && file[STEREO] == 1);

    /* A frame cut short runs again live: its press counts once. */
    for (int depth = 1; depth < 4; depth++) {
        join(8);
        cut_short(PRESS_STEREO, depth);
        idle(20);
        CHECK(GamePrefs[STEREO] == 0 && heard_stereo == 0 && file[STEREO] == 0);
        join(8);
        for (int i = 0; i < 10; i++)
            cut_short(MUSIC_DOWN, depth);
        idle(20);
        CHECK(GamePrefs[MUSIC] == 180 && file[MUSIC] == 180);
    }

    /* A volume held for 60 frames, a step a frame, never jumps back: every
     * frame gone back over, one in four, and at random. */
    for (int run = 0; run < 40; run++) {
        int bad = 0;
        join(8);
        rng = (unsigned)run;
        for (int i = 0; i < 60; i++) {
            frame(MUSIC_DOWN);
            bad += music_slider != 198 - 2 * i || GamePrefs[MUSIC] != 198 - 2 * i;
            if (run == 0 || (run == 1 && i % 4 == 3) || (run > 1 && chance(30)))
                go_back(run == 0 ? 1 : run == 1 ? 3 : 1 + (int)(rng >> 16) % 8);
        }
        idle(20);
        CHECK(!bad);
        CHECK(GamePrefs[MUSIC] == 80 && music_slider == 80 && heard_music == 80 && file[MUSIC] == 80);
        CHECK(GamePrefs[SFX] == 100 && file[SFX] == 100 && file[STEREO] == 1);
    }

    /* A resync goes back much further. Both sliders, then the page closed. */
    join(8);
    for (int i = 0; i < 30; i++)
        frame(i < 20 ? MUSIC_DOWN : SFX_UP);
    page = 0;
    idle(60);
    go_back(100);
    idle(20);
    CHECK(GamePrefs[MUSIC] == 160 && GamePrefs[SFX] == 120 && file[MUSIC] == 160 && file[SFX] == 120);

    /* Another player's menu, gone back over: nothing here changes. */
    join(8);
    menu_player = 0;
    for (int i = 0; i < 30; i++) {
        frame(i % 7 ? MUSIC_DOWN : PRESS_STEREO);
        go_back(1 + i % 4);
    }
    idle(20);
    CHECK(GamePrefs[MUSIC] == 200 && GamePrefs[STEREO] == 1 && music_slider == 200 && writes == 0);

    /* Difficulty and Multiplayer Mode are the room's: a replay makes those
     * changes again, a go-back to before one takes it back, and the file
     * keeps its own. */
    join(8);
    frame(HARD);
    frame(MUSIC_DOWN);
    go_back(2);
    CHECK(GamePrefs[DIFF] == 2);
    frame(SHOTS);
    go_back(1);
    pad[frame_no - 1] = NONE; /* the real pad hadn't pressed it */
    go_back(1);
    idle(20);
    CHECK(GamePrefs[DIFF] == 2 && GamePrefs[MODE] == 0);
    CHECK(file[MUSIC] == 198 && file[DIFF] == 0 && file[MODE] == 0);
}

/* The host's whole game put in over a console's own at a frame end. */
static void live_copy(void)
{
    static const int pages[] = {8, 12, 0};

    for (int i = 0; i < 3; i++) {
        /* Nothing pressed: nothing saved, and its own are back and heard. */
        join(pages[i]);
        applied = 0;
        host_values();
        GamePrefs[DIFF] = 2;
        GamePrefs[MODE] = 1;
        idle(1);
        CHECK(GamePrefs[SFX] == 100 && GamePrefs[MUSIC] == 200 && GamePrefs[STEREO] == 1 && GamePrefs[COMPASS] == 0);
        CHECK(GamePrefs[DIFF] == 2 && GamePrefs[MODE] == 1 && applied == 1);
        CHECK(pages[i] != 8 || (music_slider == 200 && sfx_slider == 100));
        idle(40);
        CHECK(writes == 0 && file[SFX] == 100 && file[MUSIC] == 200 && file[STEREO] == 1 && file[COMPASS] == 0);
    }

    /* A volume held right through it goes on from this console's own. */
    join(8);
    for (int i = 0; i < 30; i++) {
        frame(MUSIC_DOWN);
        if (i == 14)
            host_values();
    }
    idle(20);
    CHECK(GamePrefs[MUSIC] == 140 && file[MUSIC] == 140 && file[SFX] == 100 && file[STEREO] == 1 && file[COMPASS] == 0);
    net = store = 0;
}

/* Alone: the pages do what they did, and the frame's end keeps nothing. */
static void alone(void)
{
    join(8);
    net = store = 0;
    idle(1);
    CHECK(!gdl_prefs_session());
    for (int i = 0; i < 10; i++)
        frame(MUSIC_DOWN);
    frame(PRESS_STEREO);
    frame(HARD);
    idle(20);
    CHECK(GamePrefs[MUSIC] == 180 && GamePrefs[STEREO] == 0 && GamePrefs[DIFF] == 2);
    CHECK(memcmp(file, GamePrefs, sizeof file) == 0);
}

int main(void)
{
    /* Alone: the whole file as the game starts, the difficulty too. */
    file[SFX] = 40;
    file[DIFF] = 2;
    gdl_game_prefs_init();
    CHECK(GamePrefs[SFX] == 40 && GamePrefs[DIFF] == 2);
    CHECK(gdl_prefs_mine(3) && gdl_prefs_change(2));
    now_us = 1000000;
    GamePrefs[MUSIC] = 128; /* what the game loaded */
    frames(100);
    CHECK(writes == 0); /* the menu opening writes nothing */

    GamePrefs[MUSIC] = 120; /* a volume step */
    frames(33);
    CHECK(writes == 1 && file[MUSIC] == 120);
    for (int v = 119; v > 100; v--) { /* held down: a step a frame */
        GamePrefs[MUSIC] = (unsigned char)v;
        frames(33);
    }
    CHECK(writes > 1 && writes <= 4); /* at most every 250 ms */
    frames(300);
    CHECK(file[MUSIC] == 101); /* the last one lands */
    {
        int w = writes;
        frames(1000);
        CHECK(writes == w); /* nothing changed: nothing written */
    }

    net = 1; /* a LAN or online game: nothing this console's player changed */
    GamePrefs[MUSIC] = 50;
    frames(500);
    CHECK(file[MUSIC] == 101 && GamePrefs[MUSIC] == 101);
    net = 0;
    frames(500);
    CHECK(file[MUSIC] == 101);

    now_us += 5000000; /* the menu closed, then the game loaded a save's options */
    GamePrefs[MUSIC] = 90;
    frames(500);
    CHECK(file[MUSIC] == 101);

    session();
    rollbacks();
    live_copy();
    alone();
    within_limits();

    if (fails)
        return 1;
    printf("prefs_save: PASS\n");
    return 0;
}
