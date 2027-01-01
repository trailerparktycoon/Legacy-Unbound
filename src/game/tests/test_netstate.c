/* Rollback's snapshots (src/game/netstate.c and netstate_track.c,
 * docs/netstate.md): going back to a saved frame gives back every byte the
 * game had then, and a slot that can't do that refuses and touches nothing.
 *
 * An online game goes back whenever another player's buttons weren't the ones
 * guessed. A slot that gives back wrong bytes splits the game from the other
 * consoles' or crashes it; a slot dropped for nothing leaves the go-back
 * nowhere to go, which splits it as well.
 *
 * The game here is a toy: arrays in the sections the build gathers the game's
 * data into (tools/scripts/gamedata_sections.py), a small memory pool and one
 * host block, with stand-ins for what netstate.c takes the address of. The
 * expected bytes come from the test's own copies of its own arrays, never from
 * netstate.c's list of regions. The rules are the same for both kinds of
 * slot, so most checks run on each, one process a kind (a session never
 * changes kind):
 *
 *   test_netstate dirty   the dirty-page slots (Windows, the Mac, Linux)
 *   test_netstate undo    the undo log behind a write tracker (the Switch);
 *                         the toy's stores tell the tracker first, as the page
 *                         fault does there
 *
 * The undo log copies whole 4 KB pages, the neighbours' bytes at a section's
 * edge with them, which -fsanitize=address takes for an overflow: run it with
 * ASAN_OPTIONS=replace_intrin=0. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "gdl_netstate.h"
#include "gdl_platform.h"
#include "../../platform/xdk/xapi/tests/check.h"

void gdl_netstate_set_check(unsigned n);              /* netstate.c */
const char *gdl_netstate_dwhy(void);                  /* netstate.c */
int gdl_netstate_undo(void);                          /* netstate.c */
unsigned gdl_netstate_take_marks(void);               /* netstate.c */
void gdl_netstate_mask(unsigned char *buf, uintptr_t at, size_t len);
int gdl_netstate_hole_list(uintptr_t *a, size_t *n, int max);
void gdl_netstate_put_at(void *dst, const void *src, size_t len, const uintptr_t *ha, const size_t *hn, int nh);
void gdl_wt_mark(void *p, unsigned long n);           /* netstate_track.c */
void gdl_wt_undo_stats(unsigned long long *logged, unsigned long long *lost);

#define PG 4096
#define SPARE (GDL_NET_RING - 1) /* rollback.c's spare slot; the frames take the other 15 */

/* ---- The toy game's memory --------------------------------------------- */

/* The sections gamedata_sections.py makes, by hand. */
#if defined(_MSC_VER)
#pragma section("gdld$m", read, write)
#pragma section("gdlb$m", read, write)
#define GAME_DATA __declspec(allocate("gdld$m"))
#define GAME_BSS __declspec(allocate("gdlb$m"))
#elif defined(__APPLE__)
#define GAME_DATA __attribute__((section("__DATA,__gdl_data")))
#define GAME_BSS __attribute__((section("__DATA,__gdl_bss")))
#else
#define GAME_DATA __attribute__((section("gdl_data")))
#define GAME_BSS __attribute__((section("gdl_bss")))
#endif

GAME_DATA unsigned char toy_data[3 * PG + 700] = {1};
GAME_BSS unsigned char toy_bss[6 * PG + 90] = {0};
/* The game's items, each with the sound side's handle of the sound it plays. */
typedef struct {
    int sound;
    short handle, other;
} ToyItem;
GAME_BSS ToyItem toy_item[4] = {{0, 0, 0}};
/* The memory pool's own numbers (ml_mem.c) are game memory too: they go back
 * with a snapshot. */
GAME_BSS int *lbl_00B89168 = NULL;
GAME_BSS int lbl_00B891A0 = 0;
GAME_BSS int MEM_BYTES = 0;
GAME_BSS unsigned int himem_alloced = 0;

/* In the game's sections, but the renderer's or the mixer's (netstate.c's
 * holes). */
GAME_BSS unsigned char pb_global_model[0x160] = {0};
GAME_BSS unsigned char tempTrackData[0xC00] = {0};
GAME_BSS unsigned char audioTrackData[0x800] = {0};
GAME_BSS unsigned char audQueMod[0x800] = {0};
GAME_BSS unsigned char lbl_00B884F0[4] = {0};
GAME_BSS unsigned char tex_load_page[4] = {0}, tex_draw_page[4] = {0}, HILITE_FRAC[4] = {0};
GAME_BSS unsigned char pb_do_poslights[0xDC] = {0};
GAME_BSS unsigned char lbl_0012F73C[16] = {0}, lbl_0012F74C[16] = {0}, lbl_0012F760[4] = {0};
GAME_BSS unsigned char lbl_0012F974[4] = {0}, lbl_0012F978[4] = {0}, lbl_00130498[4] = {0};
GAME_BSS int nBlit = 0;
GAME_BSS unsigned char *gBuf = NULL; /* the music's buffer, in the pool */
/* The ones netstate.c asks for: two models' texture bits and texture table
 * pointers (the last model's too), the sound side's block table, and the words
 * of the help text that name each console's own buttons. */
GAME_BSS unsigned char toy_texbits[2][9] = {{0}};
GAME_BSS void *toy_texinfo[2] = {NULL};
GAME_BSS unsigned char toy_sound_blocks[120] = {0};
GAME_DATA unsigned char toy_help[] = "Press A or START";

static const struct {
    unsigned char *at;
    size_t len;
} left_alone[] = {
    {pb_global_model, sizeof pb_global_model}, {tempTrackData, sizeof tempTrackData},
    {audioTrackData, sizeof audioTrackData},   {audQueMod, sizeof audQueMod},
    {lbl_00B884F0, sizeof lbl_00B884F0},       {tex_load_page, sizeof tex_load_page},
    {tex_draw_page, sizeof tex_draw_page},     {HILITE_FRAC, sizeof HILITE_FRAC},
    {pb_do_poslights, sizeof pb_do_poslights}, {lbl_0012F73C, sizeof lbl_0012F73C},
    {lbl_0012F74C, sizeof lbl_0012F74C},       {lbl_0012F760, sizeof lbl_0012F760},
    {lbl_0012F974, sizeof lbl_0012F974},       {lbl_0012F978, sizeof lbl_0012F978},
    {lbl_00130498, sizeof lbl_00130498},       {(unsigned char *)&nBlit, sizeof nBlit},
    {toy_texbits[0], 5},                       {toy_texbits[1], 9},
    {(unsigned char *)&toy_texinfo[0], sizeof(void *)},
    {(unsigned char *)&toy_texinfo[1], sizeof(void *)},
    {toy_sound_blocks, sizeof toy_sound_blocks},
    {&toy_help[6], 1},                         {&toy_help[11], 5},
};
#define NLEFT (sizeof left_alone / sizeof left_alone[0])

/* The pool: a room round it that is nobody's, the bottom part AllocMem hands
 * out (objects, the music's buffer, more objects), a gap, and AllocHiMem's
 * part at the top. */
#define MUSIC_BYTES 0x3F000 /* adstream_all.h's AllocMem(0x3F000) */
#define MUSIC_AT (3 * PG + 200)
#define USED_BYTES (MUSIC_AT + MUSIC_BYTES + 8 * PG + 77)
#define LOW_BYTES (96 * PG)
#define HIGH_BYTES (2 * PG + 60)
#define ROOM (2 * PG)
static unsigned char pool_room[ROOM + LOW_BYTES + HIGH_BYTES + ROOM];
#define POOL (pool_room + ROOM)

/* A bigger pool, for one that outgrows the room taken above its used part. */
#define BIG_BYTES (640 * PG)
static unsigned char big_room[ROOM + BIG_BYTES + ROOM];

/* A host block the game writes in play (world.1b.c's copies), with room round
 * it. */
#define HOST_BYTES (2 * PG + 5)
static unsigned char host_room[ROOM + HOST_BYTES + ROOM];
void *gdl_host_block_p[64];
size_t gdl_host_block_n[64];

/* ---- Stand-ins for the platform ---------------------------------------- */

GdlConfig gdl_config;
unsigned gdl_model_setups;
int lbl_00BCDF8C = 9, NumEnemies, NumItems;
void *AudioData;
void *gdl_sound_blocks = toy_sound_blocks;
int gdl_sound_blocks_len = (int)sizeof toy_sound_blocks;
void (*gdl_netstate_mark_hook)(int where);
int gdl_netstate_skip_draw_now;
unsigned int sCPUTime;
uint64_t gdl_swap_ticks[4], gdl_gpu_wait_us;
int gdl_net_catching_up, gdl_frame_unshown;
volatile int gdl_audio_mute;
void (*gdl_disc_fread_hook)(void *buf, size_t n);
void (*gdl_disc_fread_pre_hook)(void *buf, size_t n);

uint64_t SDL_GetPerformanceFrequency(void) { return 1000000; }
uint64_t SDL_GetPerformanceCounter(void) { return 0; }
uint64_t gdl_tick_spin_take(void) { return 0; }
int gdl_rt_engaged(void) { return 0; }
uint64_t gdl_rt_frame_wait_us(void) { return 0; }
uint64_t gdl_rt_wait_us(void) { return 0; }
uint64_t gdl_statehash_now(void) { return 0; }
int gdl_statehash_player_states(int out[4])
{
    out[0] = out[1] = out[2] = out[3] = 0;
    return 0;
}
/* Models 2 and 20 are loaded, of the game's 21. */
int gdl_model_texbits(int i, unsigned char **p, unsigned *n)
{
    if (i != 2 && i != 20)
        return 0;
    *p = toy_texbits[i == 20];
    *n = i == 20 ? 9 : 5;
    return 1;
}
void *gdl_model_texinfo_at(int i)
{
    return i == 2 || i == 20 ? &toy_texinfo[i == 20] : NULL;
}
int gdl_word_holes(uintptr_t *p, size_t *n, int max)
{
    if (max < 2)
        return 0;
    p[0] = (uintptr_t)&toy_help[6], n[0] = 1;
    p[1] = (uintptr_t)&toy_help[11], n[1] = 5;
    return 2;
}

/* The platform's part of the state: the clock, the timers, the pads, the open
 * files, each a different size, so a part put back at another's place shows. */
static uint64_t clock_frame;
static int sim_timers[3], sim_pads[5], sim_files[2], sim_gfx[4], sim_buttons[6];

uint64_t gdl_clock_frame(void) { return clock_frame; }
void gdl_clock_set_frame(uint64_t frame) { clock_frame = frame; }

static size_t sim_part(void *part, size_t n, void *buf, size_t cap, int restore)
{
    if (cap < n)
        return 0;
    memcpy(restore ? part : buf, restore ? buf : part, n);
    return n;
}
size_t gdl_timer_sim_state(void *buf, size_t cap, int restore)
{
    return sim_part(sim_timers, sizeof sim_timers, buf, cap, restore);
}
size_t gdl_pad_sim_state(void *buf, size_t cap, int restore)
{
    return sim_part(sim_pads, sizeof sim_pads, buf, cap, restore);
}
size_t gdl_fd_sim_state(void *buf, size_t cap, int restore)
{
    return sim_part(sim_files, sizeof sim_files, buf, cap, restore);
}
size_t gdl_gfx_menu_sim_state(void *buf, size_t cap, int restore)
{
    return sim_part(sim_gfx, sizeof sim_gfx, buf, cap, restore);
}
size_t gdl_btn_menu_sim_state(void *buf, size_t cap, int restore)
{
    return sim_part(sim_buttons, sizeof sim_buttons, buf, cap, restore);
}

/* The game's sound queue: the sound side's sections, but the game's state. */
unsigned char audioQue[2 * 16 * 0x14];
int audQuePos[2];
float audQueEndtime[2];

int gdl_netstate_item_sounds(short **field, int *sound, int max)
{
    int n = 0;
    for (int i = 0; i < 4 && n < max; i++)
        if (toy_item[i].sound) {
            field[n] = &toy_item[i].handle;
            sound[n++] = toy_item[i].sound;
        }
    return n;
}

/* The write tracker (netstate_wp.c on the Switch): on in the undo run. The
 * ranges a restore opened, since a store to a page still read-only there
 * would fault with the tracker's lock held, and the game would hang. */
static int tracker;
static struct {
    uintptr_t at;
    size_t n;
} opened[4096];
static int nopened;

/* draw_owner.c: test_draw_owner.c's */
void gdl_owner_keep(int slot) { (void)slot; }
void gdl_owner_back(int slot) { (void)slot; }
void gdl_owner_forget(void) {}

int gdl_wp_wanted(void) { return tracker; }
int gdl_wp_on(void) { return tracker; }
int gdl_wp_set_regions(const GdlNetRegion *r, int n)
{
    (void)r, (void)n;
    return 0;
}
void gdl_wp_interval(void) {}
void gdl_wp_interval_held(void) {}
void gdl_wp_lock(void) {}
void gdl_wp_unlock(void) {}
void gdl_wp_open_all_held(void) {}
void gdl_wp_open_range_held(uintptr_t a, size_t n)
{
    if (nopened < (int)(sizeof opened / sizeof opened[0])) {
        opened[nopened].at = a;
        opened[nopened++].n = n;
    }
}
void gdl_wp_stats(unsigned long long *faults, unsigned long long *foreign)
{
    *faults = *foreign = 0;
}

/* ---- The toy's stores and the test's own copies ------------------------- */

static uint32_t rnd_state = 1;

static uint32_t rnd(void)
{
    rnd_state = rnd_state * 1664525u + 1013904223u;
    return rnd_state >> 8;
}

/* A store of the game's: the tracker hears of it before it happens. */
static void store(void *at, const void *src, size_t n)
{
    gdl_wt_mark(at, (unsigned long)n);
    memcpy(at, src, n);
}

static void store_int(int *at, int v)
{
    store(at, &v, sizeof v);
}

/* Every byte of [at, at + n) changes. */
static void change(void *at, size_t n)
{
    unsigned char *p = (unsigned char *)at;
    gdl_wt_mark(at, (unsigned long)n);
    for (size_t i = 0; i < n; i++)
        p[i] = (unsigned char)(p[i] + 1 + rnd() % 255);
}

typedef struct {
    unsigned char *at;
    size_t len;
} Piece;
#define PIECES 8

/* What the game has now, by the test's own reckoning: its data, the pool's
 * used part round the music's buffer, the pool's top and the host block. */
static int pieces(Piece *p)
{
    unsigned char *pool = (unsigned char *)lbl_00B89168;
    size_t used = (size_t)lbl_00B891A0;
    int n = 0;
    p[n++] = (Piece){toy_data, sizeof toy_data};
    p[n++] = (Piece){toy_bss, sizeof toy_bss};
    if (gBuf && used > MUSIC_AT + MUSIC_BYTES) {
        p[n++] = (Piece){pool, MUSIC_AT};
        p[n++] = (Piece){pool + MUSIC_AT + MUSIC_BYTES, used - (MUSIC_AT + MUSIC_BYTES)};
    } else {
        p[n++] = (Piece){pool, used};
    }
    if (himem_alloced)
        p[n++] = (Piece){pool + MEM_BYTES, himem_alloced};
    if (gdl_host_block_p[7])
        p[n++] = (Piece){(unsigned char *)gdl_host_block_p[7], gdl_host_block_n[7]};
    return n;
}

typedef struct {
    size_t cap, len;
    uint64_t frame;
    int used;
    unsigned char *bytes;
} Copy;

static void copy_take(Copy *c)
{
    Piece p[PIECES];
    int n = pieces(p);
    size_t len = 0, at = 0;
    for (int i = 0; i < n; i++)
        len += p[i].len;
    if (len > c->cap) {
        free(c->bytes);
        c->bytes = (unsigned char *)malloc(len);
        c->cap = len;
        if (!c->bytes) {
            fprintf(stderr, "no memory\n");
            exit(1);
        }
    }
    for (int i = 0; i < n; i++) {
        memcpy(c->bytes + at, p[i].at, p[i].len);
        at += p[i].len;
    }
    c->len = len;
    c->frame = clock_frame;
    c->used = lbl_00B891A0;
}

/* Whether the game holds exactly the copy's bytes; says where not. */
static int copy_same(const Copy *c)
{
    Piece p[PIECES];
    int n = pieces(p);
    size_t at = 0;
    if (lbl_00B891A0 != c->used) {
        fprintf(stderr, "the pool's used part is %d bytes, not %d\n", lbl_00B891A0, c->used);
        return 0;
    }
    for (int i = 0; i < n; i++) {
        if (memcmp(c->bytes + at, p[i].at, p[i].len) != 0) {
            size_t k = 0;
            while (c->bytes[at + k] == p[i].at[k])
                k++;
            fprintf(stderr, "piece %d of %d: byte %zu of %zu is %02X, not %02X\n", i, n, k, p[i].len, p[i].at[k],
                    c->bytes[at + k]);
            return 0;
        }
        at += p[i].len;
    }
    return at == c->len;
}

/* What no snapshot may touch: the rooms round the pool and the host block,
 * the music's buffer and the renderer's and mixer's values. */
static unsigned char aside[4 * ROOM + MUSIC_BYTES + 0x4000];

static size_t aside_each(int take, int *same)
{
    size_t at = 0;
    Piece p[5 + NLEFT];
    int n = 0;
    p[n++] = (Piece){pool_room, ROOM};
    p[n++] = (Piece){POOL + LOW_BYTES + HIGH_BYTES, ROOM};
    p[n++] = (Piece){host_room, ROOM};
    p[n++] = (Piece){host_room + ROOM + HOST_BYTES, ROOM};
    p[n++] = (Piece){POOL + MUSIC_AT, MUSIC_BYTES};
    for (size_t i = 0; i < NLEFT; i++)
        p[n++] = (Piece){left_alone[i].at, left_alone[i].len};
    for (int i = 0; i < n; i++) {
        if (take)
            memcpy(aside + at, p[i].at, p[i].len);
        else if (memcmp(aside + at, p[i].at, p[i].len) != 0)
            *same = 0;
        at += p[i].len;
    }
    return at;
}

static void aside_take(void)
{
    CHECK(aside_each(1, NULL) <= sizeof aside);
}

static int aside_same(void)
{
    int same = 1;
    aside_each(0, &same);
    return same;
}

/* The mixer fills its buffer, the draw writes its registers, and somebody
 * else's memory next door changes, all between a save and a go-back. */
static void others_run(void)
{
    change(pool_room, ROOM);
    change(POOL + LOW_BYTES + HIGH_BYTES, ROOM);
    change(host_room, ROOM);
    change(host_room + ROOM + HOST_BYTES, ROOM);
    change(gBuf, MUSIC_BYTES);
    for (size_t i = 0; i < NLEFT; i++)
        change(left_alone[i].at, left_alone[i].len);
}

/* A level just loaded: new memory all over, and a model set up. No slot from
 * before it may be gone back to. */
static void new_level(void)
{
    store(&lbl_00B89168, &(int *){(int *)(void *)POOL}, sizeof lbl_00B89168);
    store_int(&lbl_00B891A0, USED_BYTES);
    store_int(&MEM_BYTES, LOW_BYTES);
    store(&himem_alloced, &(unsigned){HIGH_BYTES}, sizeof himem_alloced);
    store(&gBuf, &(unsigned char *){POOL + MUSIC_AT}, sizeof gBuf);
    for (int i = 0; i < 4; i++)
        store_int(&toy_item[i].sound, 0);
    memset(gdl_host_block_p, 0, sizeof gdl_host_block_p);
    memset(gdl_host_block_n, 0, sizeof gdl_host_block_n);
    gdl_host_block_p[7] = host_room + ROOM;
    gdl_host_block_n[7] = HOST_BYTES;
    gdl_model_setups++;
    change(toy_data, sizeof toy_data);
    change(toy_bss, sizeof toy_bss);
    change(POOL, LOW_BYTES + HIGH_BYTES);
    change(host_room + ROOM, HOST_BYTES);
    gdl_netstate_set_check(1); /* rollback.c's: every cold page, every checked save */
}

static int save_at(int slot, uint64_t frame, int flags)
{
    clock_frame = frame;
    return gdl_netstate_dsave(slot, flags);
}

/* Going back as rollback.c does: a checked save into the spare slot first, for
 * the pages written since the last one, then the slot. */
static int go_back(int slot)
{
    CHECK_EQ(gdl_netstate_dsave(SPARE, 0), 0);
    return gdl_netstate_drestore(slot, 0);
}

/* A restore of the slot is refused, and nothing at all has moved. */
static void check_refused(int slot)
{
    static Copy now;
    int timers[3], pads[5];
    uint64_t frame = clock_frame;
    copy_take(&now);
    aside_take();
    memcpy(timers, sim_timers, sizeof timers);
    memcpy(pads, sim_pads, sizeof pads);
    CHECK_EQ(gdl_netstate_drestore(slot, 0), GDL_NET_REFUSED);
    CHECK(copy_same(&now));
    CHECK(aside_same());
    CHECK_EQ(clock_frame, frame);
    CHECK(memcmp(timers, sim_timers, sizeof timers) == 0 && memcmp(pads, sim_pads, sizeof pads) == 0);
    CHECK(gdl_netstate_dwhy()[0] != 0);
}

/* ---- The checks -------------------------------------------------------- */

static void set_env(const char *name, const char *value) /* NULL: unset */
{
#ifdef _WIN32
    char b[64];
    snprintf(b, sizeof b, "%s=%s", name, value ? value : "");
    _putenv(b);
#else
    if (value)
        setenv(name, value, 1);
    else
        unsetenv(name);
#endif
}

/* The undo log's size, read at each new level. */
static void log_mb(const char *mb)
{
    set_env("GDL_WT_UNDO_MB", mb);
}

/* Every byte the game had comes back, whichever pages it changed since, and
 * nothing that isn't the game's moves. */
static void test_round_trip(void)
{
    static Copy was;
    Piece p[PIECES];
    int n;

    new_level();
    CHECK_EQ(save_at(0, 100, 0), 0);
    copy_take(&was);

    /* The first and last byte of each piece, and the two bytes at a page's
     * edge. */
    n = pieces(p);
    CHECK_EQ(n, 6);
    for (int i = 0; i < n; i++) {
        change(p[i].at, 1);
        change(p[i].at + p[i].len - 1, 1);
        change(p[i].at + PG - 1, 2);
    }
    others_run();
    aside_take();
    clock_frame = 104;
    CHECK_EQ(go_back(0), 0);
    CHECK(copy_same(&was));
    CHECK(aside_same());
    CHECK_EQ(clock_frame, 100);

    /* All of it, with frames saved on the way; and the same slot again after
     * another run on from it, as a second misprediction does. */
    for (int again = 0; again < 2; again++) {
        for (int f = 1; f <= 3; f++) {
            n = pieces(p);
            for (int i = 0; i < n; i++)
                change(p[i].at, p[i].len);
            others_run();
            CHECK_EQ(save_at(f, 100 + (uint64_t)f, 0), 0);
        }
        aside_take();
        nopened = 0;
        CHECK_EQ(go_back(0), 0);
        CHECK(copy_same(&was));
        CHECK(aside_same());
        for (int f = 1; f <= 3; f++)
            gdl_netstate_ddrop(f);
    }

    /* On the Switch each of those stores was to a read-only page: opened
     * first, or the game hangs. */
    if (tracker) {
        size_t bare = 0;
        n = pieces(p) - 1; /* the last one, the host block, isn't watched */
        for (int i = 0; i < n; i++)
            for (size_t k = 0; k < p[i].len; k += 64) {
                uintptr_t a = (uintptr_t)p[i].at + k;
                int open = 0;
                for (int o = 0; o < nopened && !open; o++)
                    open = a >= opened[o].at && a - opened[o].at < opened[o].n;
                bare += !open;
            }
        CHECK_EQ(bare, 0);
    }
}

/* The sound a game item plays keeps its live handle over a go-back; a place
 * that holds another sound again gets the handle it had then. */
static void test_item_sounds(void)
{
    static const short then[4] = {11, 22, 33, 0};
    new_level();
    for (int i = 0; i < 4; i++) {
        store_int(&toy_item[i].sound, i < 3 ? 500 + i : 0);
        store(&toy_item[i].handle, &then[i], sizeof(short));
        store(&toy_item[i].other, &then[i], sizeof(short));
    }
    CHECK_EQ(save_at(0, 200, 0), 0);
    /* Item 0's sound started again on another voice; item 1's place has a new
     * item's sound; item 2's sound ended. */
    store(&toy_item[0].handle, &(short){77}, sizeof(short));
    store(&toy_item[0].other, &(short){77}, sizeof(short));
    store_int(&toy_item[1].sound, 900);
    store(&toy_item[1].handle, &(short){88}, sizeof(short));
    store_int(&toy_item[2].sound, 0);
    store(&toy_item[2].handle, &(short){0}, sizeof(short));
    CHECK_EQ(go_back(0), 0);
    CHECK_EQ(toy_item[0].sound, 500);
    CHECK_EQ(toy_item[0].handle, 77);
    CHECK_EQ(toy_item[0].other, 11);
    CHECK_EQ(toy_item[1].sound, 501);
    CHECK_EQ(toy_item[1].handle, 22);
    CHECK_EQ(toy_item[2].sound, 502);
    CHECK_EQ(toy_item[2].handle, 33);
}

/* The platform's part goes back with the game, the sound queue with it: a
 * sound queued in the frame a go-back left used to stay queued, and the level
 * ended three frames early on that console alone (docs/rollback.md, "The
 * sound queue"). */
static void test_platform_part(void)
{
    static unsigned char que[sizeof audioQue];
    new_level();
    for (int i = 0; i < 5; i++) {
        sim_pads[i] = 40 + i;
        if (i < 3)
            sim_timers[i] = 30 + i;
        if (i < 2)
            sim_files[i] = 50 + i;
    }
    memset(audioQue, 0x5A, sizeof audioQue);
    memcpy(que, audioQue, sizeof que);
    audQuePos[0] = 3;
    audQuePos[1] = 4;
    audQueEndtime[0] = 1.5f;
    audQueEndtime[1] = 2.5f;
    CHECK_EQ(save_at(0, 300, 0), 0);
    for (int pass = 0; pass < 2; pass++) {
        for (int i = 0; i < 5; i++) {
            sim_pads[i] = -1;
            if (i < 3)
                sim_timers[i] = -1;
            if (i < 2)
                sim_files[i] = -1;
        }
        memset(audioQue, 0x11, sizeof audioQue);
        audQuePos[0] = audQuePos[1] = 9;
        audQueEndtime[0] = audQueEndtime[1] = 9.0f;
        clock_frame = 303;
        change(toy_bss, 10);
        CHECK_EQ(gdl_netstate_dsave(SPARE, 0), 0);
        if (pass == 0) { /* only the memory: the rest stays as it runs */
            CHECK_EQ(gdl_netstate_drestore(0, GDL_NET_MEMORY_ONLY), 0);
            CHECK_EQ(clock_frame, 303);
            CHECK(sim_timers[0] == -1 && sim_pads[4] == -1 && sim_files[1] == -1);
            CHECK(audQuePos[1] == 9 && audioQue[0] == 0x11);
        }
    }
    CHECK_EQ(gdl_netstate_drestore(0, 0), 0);
    CHECK_EQ(clock_frame, 300);
    for (int i = 0; i < 5; i++) {
        CHECK_EQ(sim_pads[i], 40 + i);
        if (i < 3)
            CHECK_EQ(sim_timers[i], 30 + i);
        if (i < 2)
            CHECK_EQ(sim_files[i], 50 + i);
    }
    CHECK(memcmp(audioQue, que, sizeof que) == 0);
    CHECK(audQuePos[0] == 3 && audQuePos[1] == 4);
    CHECK(audQueEndtime[0] == 1.5f && audQueEndtime[1] == 2.5f);
}

/* The ring as rollback.c uses it: a frame's slot is its number modulo 15, the
 * newest 15 frames are held, and a dropped slot or no slot at all refuses. */
static void test_slots(void)
{
    static Copy was[GDL_NET_RING];
    new_level();
    for (uint64_t f = 400; f < 420; f++) {
        change(toy_bss + (f % 5) * PG, 8);
        change(POOL + 40, 8);
        CHECK_EQ(save_at((int)(f % SPARE), f, 0), 0);
        copy_take(&was[f % SPARE]);
        CHECK_EQ(gdl_netstate_dslot_frame((int)(f % SPARE)), f);
    }
    /* Frame 404's slot holds 419 now, and each of the last 15 its own. */
    for (uint64_t f = 405; f < 420; f++)
        CHECK_EQ(gdl_netstate_dslot_frame((int)(f % SPARE)), f);
    CHECK_EQ(gdl_netstate_dslot_frame(SPARE), 0);

    /* The oldest frame the ring still has. */
    CHECK_EQ(go_back(405 % SPARE), 0);
    CHECK(copy_same(&was[405 % SPARE]));
    CHECK_EQ(clock_frame, 405);

    /* A dropped slot is empty and refuses, the first and the last alike; the
     * others don't notice. */
    for (uint64_t f = 405; f < 420; f++) {
        gdl_netstate_ddrop((int)(f % SPARE));
        CHECK_EQ(gdl_netstate_dslot_frame((int)(f % SPARE)), 0);
        check_refused((int)(f % SPARE));
        if (f < 419)
            CHECK_EQ(gdl_netstate_dslot_frame((int)((f + 1) % SPARE)), f + 1);
    }

    /* No such slot. */
    CHECK_EQ(gdl_netstate_dsave(GDL_NET_RING, 0), -1);
    CHECK_EQ(gdl_netstate_dsave(-1, 0), -1);
    CHECK_EQ(gdl_netstate_drestore(GDL_NET_RING, 0), -1);
    CHECK_EQ(gdl_netstate_drestore(-1, 0), -1);
    CHECK_EQ(gdl_netstate_dslot_frame(GDL_NET_RING), 0);
    CHECK_EQ(gdl_netstate_dslot_frame(-1), 0);
    gdl_netstate_ddrop(GDL_NET_RING);
    gdl_netstate_ddrop(-1);
}

/* A replay's saves don't look for pages written for the first time; its last
 * one does (rollback.c). The slots between can't be trusted with such a page:
 * they go, counted, so rollback runs the replay again. The save the replay
 * started from came before the page was written and must stay, or that go-back
 * has nowhere to go ("can't go back before frame 910", docs/rollback.md). */
static void test_first_written(void)
{
    static Copy start, last;
    unsigned long long drops;
    unsigned char *page = POOL + PG + 9; /* never written since the level's base */

    new_level();
    CHECK_EQ(save_at(5, 500, 0), 0);
    copy_take(&start);
    drops = gdl_netstate_ddropped();
    change(page, 4);
    CHECK_EQ(save_at(6, 501, GDL_NET_NO_CHECK), 0);
    change(page, 4);
    CHECK_EQ(save_at(7, 502, GDL_NET_NO_CHECK), 0);
    CHECK_EQ(gdl_netstate_ddropped(), drops);
    change(page, 4);
    CHECK_EQ(save_at(8, 503, 0), 0);
    copy_take(&last);
    CHECK_EQ(gdl_netstate_ddropped() - drops, 2);
    CHECK_EQ(gdl_netstate_dslot_frame(6), 0);
    CHECK_EQ(gdl_netstate_dslot_frame(7), 0);
    check_refused(6);
    check_refused(7);
    CHECK_EQ(gdl_netstate_dslot_frame(5), 500);
    CHECK_EQ(gdl_netstate_dslot_frame(8), 503);
    CHECK_EQ(gdl_netstate_drestore(5, 0), 0);
    CHECK(copy_same(&start));
    CHECK_EQ(gdl_netstate_drestore(8, 0), 0);
    CHECK(copy_same(&last));

    /* Run again from there, the page is known: every save has it, checked or
     * not, and none is dropped. */
    CHECK_EQ(gdl_netstate_drestore(5, 0), 0);
    drops = gdl_netstate_ddropped();
    change(page, 4);
    CHECK_EQ(save_at(6, 501, GDL_NET_NO_CHECK), 0);
    copy_take(&start);
    change(page, 4);
    CHECK_EQ(save_at(7, 502, 0), 0);
    CHECK_EQ(gdl_netstate_ddropped(), drops);
    CHECK_EQ(gdl_netstate_drestore(6, 0), 0);
    CHECK(copy_same(&start));

    /* In play every save is checked, so none is ever dropped, though each
     * frame writes a page for the first time. */
    new_level();
    drops = gdl_netstate_ddropped();
    CHECK_EQ(save_at(0, 510, 0), 0);
    copy_take(&start);
    for (int f = 1; f <= 5; f++) {
        change(toy_bss + f * PG, 4);
        change(host_room + ROOM + (f & 1) * PG, 4);
        CHECK_EQ(save_at(f, 510 + (uint64_t)f, 0), 0);
    }
    CHECK_EQ(gdl_netstate_ddropped(), drops);
    CHECK_EQ(go_back(0), 0);
    CHECK(copy_same(&start));
}

/* Each save checking a fourth of the pages (GDL_ROLLBACK_CHECK=4): four saves
 * on, a page written once has been found wherever it lies, every slot that
 * still holds a frame gives it back right, and one from before the write is
 * left to go back to. */
static void test_shared_check(void)
{
    static Copy was[8];
    Piece p[PIECES];
    int n;

    new_level();
    n = pieces(p);
    for (int i = 0; i < n * 2; i++) {
        unsigned char *at = i & 1 ? p[i / 2].at + p[i / 2].len - 1 : p[i / 2].at;
        unsigned long long drops;
        int gone = 0;
        new_level();
        gdl_netstate_set_check(4);
        for (int s = 0; s < 4; s++) {
            CHECK_EQ(save_at(s, 600 + (uint64_t)s, 0), 0);
            copy_take(&was[s]);
        }
        drops = gdl_netstate_ddropped();
        change(at, 1);
        for (int s = 4; s < 8; s++) {
            CHECK_EQ(save_at(s, 600 + (uint64_t)s, 0), 0);
            copy_take(&was[s]);
        }
        CHECK_EQ(gdl_netstate_dslot_frame(0), 600);
        CHECK_EQ(gdl_netstate_dslot_frame(7), 607);
        for (int s = 0; s < 8; s++) {
            if (!gdl_netstate_dslot_frame(s)) {
                gone++;
                continue;
            }
            CHECK_EQ(gdl_netstate_drestore(s, 0), 0);
            CHECK(copy_same(&was[s]));
        }
        CHECK_EQ(gdl_netstate_ddropped() - drops, gone);
    }
}

/* Going back first saves into the spare slot, which finds the pages written
 * since the last save (a nested loop's frames): without it the older slot
 * would keep the newer bytes of such a page. */
static void test_spare_slot(void)
{
    static Copy was, now;
    new_level();
    CHECK_EQ(save_at(3, 700, 0), 0);
    copy_take(&was);
    change(toy_data + 2 * PG, 100); /* a page nobody had written */
    copy_take(&now);
    clock_frame = 703;
    CHECK_EQ(gdl_netstate_dsave(SPARE, 0), 0);
    CHECK_EQ(gdl_netstate_dslot_frame(SPARE), 703);
    CHECK_EQ(gdl_netstate_dslot_frame(3), 700);
    CHECK_EQ(gdl_netstate_drestore(3, 0), 0);
    CHECK(copy_same(&was));
    if (tracker) {
        /* The log's later frames are another timeline's now. */
        check_refused(SPARE);
    } else {
        CHECK_EQ(gdl_netstate_drestore(SPARE, 0), 0);
        CHECK(copy_same(&now));
        CHECK_EQ(clock_frame, 703);
    }
}

/* A load in between: no slot from before it, the layout moved or not, and the
 * new level's own slots work. */
static void test_level_change(void)
{
    static Copy was;
    new_level();
    for (int s = 0; s < 4; s++) {
        change(toy_bss, 4);
        CHECK_EQ(save_at(s, 800 + (uint64_t)s, 0), 0);
    }
    gdl_model_setups++; /* a model set up: the pool's layout may have moved */
    for (int s = 0; s < 4; s++)
        check_refused(s);
    change(toy_bss, 4);
    CHECK_EQ(save_at(4, 804, 0), 0); /* the new base */
    copy_take(&was);
    for (int s = 0; s < 4; s++) {
        CHECK_EQ(gdl_netstate_dslot_frame(s), 0);
        check_refused(s);
    }
    change(toy_bss, PG);
    change(POOL, 100);
    CHECK_EQ(save_at(5, 805, 0), 0);
    CHECK_EQ(go_back(4), 0);
    CHECK(copy_same(&was));

    /* The same with no model: the pool itself is another one. */
    {
        int *big = (int *)(void *)(big_room + ROOM), *none = NULL;
        CHECK_EQ(save_at(6, 806, 0), 0);
        store(&gBuf, &none, sizeof gBuf);
        store(&lbl_00B89168, &big, sizeof big);
        check_refused(6);
    }
}

/* The pool grows in play. Inside the room taken for it the slots stay good.
 * Past it the dirty slots refuse until the next save takes a new base; the
 * undo log watches the whole pool and doesn't mind. */
static void test_pool_grows(void)
{
    static Copy was;
    int *big = (int *)(void *)(big_room + ROOM);
    unsigned char *none = NULL, *pool = big_room + ROOM;

    new_level();
    store(&gBuf, &none, sizeof gBuf);
    store(&lbl_00B89168, &big, sizeof big);
    store_int(&MEM_BYTES, BIG_BYTES);
    store(&himem_alloced, &(unsigned){0}, sizeof himem_alloced);
    store_int(&lbl_00B891A0, 10 * PG);
    CHECK_EQ(save_at(0, 900, 0), 0);
    copy_take(&was);

    store_int(&lbl_00B891A0, 200 * PG);
    change(pool + 9 * PG, 191 * PG);
    CHECK_EQ(go_back(0), 0);
    CHECK(copy_same(&was));

    store_int(&lbl_00B891A0, 600 * PG);
    change(pool + 9 * PG, 591 * PG);
    if (tracker) {
        CHECK_EQ(go_back(0), 0);
        CHECK(copy_same(&was));
        store_int(&lbl_00B891A0, 600 * PG);
        change(pool + 9 * PG, 591 * PG);
        CHECK_EQ(save_at(1, 901, 0), 0);
    } else {
        unsigned hot = 0, tracked = 0;
        check_refused(0);
        CHECK_EQ(save_at(1, 901, 0), 0);
        CHECK_EQ(gdl_netstate_dslot_frame(0), 0);
        /* What the game was writing is still known, only the base is new. */
        gdl_netstate_dpages(&hot, &tracked);
        CHECK(hot > 0 && hot < tracked);
    }
    copy_take(&was);
    change(pool, 600 * PG); /* the grown part is held as well */
    CHECK_EQ(save_at(2, 902, 0), 0);
    CHECK_EQ(go_back(1), 0);
    CHECK(copy_same(&was));
}

/* Only what a frame writes is copied: a save that kept every page a level ever
 * wrote, or a log of every store, is a slow game (and a log that is always
 * full, so no go-back at all). */
static void test_only_what_changed(void)
{
    new_level();
    CHECK_EQ(save_at(0, 950, 0), 0);
    if (tracker) {
        unsigned long long before, after, lost;
        for (int pass = 0; pass < 2; pass++) {
            gdl_wt_undo_stats(&before, &lost);
            for (int i = 0; i < 500; i++)
                change(POOL + 5000 + i % 7, 2);
            gdl_wt_undo_stats(&after, &lost);
            CHECK(after - before >= 1 && after - before <= 2); /* its page, or two if the pool isn't page aligned */
            CHECK_EQ(save_at(1 + pass, 951 + (uint64_t)pass, 0), 0);
        }
    } else {
        unsigned hot = 99, tracked = 0;
        gdl_netstate_dpages(&hot, &tracked);
        CHECK_EQ(hot, 0); /* the level before wrote every page */
        CHECK(tracked > 20 && tracked < (LOW_BYTES + HIGH_BYTES) / PG);
        for (int i = 0; i < 500; i++)
            change(POOL + 5000 + i % 7, 2);
        CHECK_EQ(save_at(1, 951, 0), 0);
        gdl_netstate_dpages(&hot, &tracked);
        CHECK_EQ(hot, 1);
    }
}

/* The pieces a live copy is made of (canon.c, docs/livecopy.md), a host's whole
 * game going to a joiner: the host blanks what is its own mixer's and
 * renderer's, and the joiner writes the rest round its own. */
static void test_live_copy(void)
{
    static unsigned char out[USED_BYTES], live[USED_BYTES], want[USED_BYTES];
    static uintptr_t ha[400];
    static size_t hn[400];
    static const struct {
        size_t from, to;
    } part[] = {
        {0, USED_BYTES},                                          /* the hole in the middle */
        {MUSIC_AT + 10, MUSIC_AT + MUSIC_BYTES + 10},             /* a piece that starts in it */
        {MUSIC_AT - 10, MUSIC_AT + 10},                           /* one that ends in it */
        {MUSIC_AT + 1, MUSIC_AT + MUSIC_BYTES - 1},               /* one wholly inside */
        {MUSIC_AT + MUSIC_BYTES, MUSIC_AT + MUSIC_BYTES + 1},     /* the byte after */
        {MUSIC_AT - 1, MUSIC_AT},                                 /* the byte before */
    };
    short handle = 0x1234;
    ToyItem items[4];
    int nh;

    new_level();
    nh = gdl_netstate_hole_list(ha, hn, 400);
    CHECK_EQ(nh, NLEFT + 1);
    CHECK_EQ(gdl_netstate_hole_list(ha, hn, 3), 3);
    nh = gdl_netstate_hole_list(ha, hn, 400);
    for (size_t i = 0; i < sizeof part / sizeof part[0]; i++) {
        size_t n = part[i].to - part[i].from;
        memcpy(out, POOL + part[i].from, n);
        gdl_netstate_mask(out, (uintptr_t)(POOL + part[i].from), n);
        memcpy(live, POOL, sizeof live);
        memcpy(want, live, sizeof want);
        for (size_t k = 0; k < n; k++) {
            size_t at = part[i].from + k;
            int music = at >= MUSIC_AT && at < MUSIC_AT + MUSIC_BYTES;
            if (out[k] != (music ? 0 : live[at])) {
                CHECK(!"the copy has the game's bytes and nothing of the mixer's");
                break;
            }
            out[k] = (unsigned char)(out[k] ^ 0x5A);
            if (!music)
                want[at] = out[k];
        }
        gdl_netstate_put_at(POOL + part[i].from, out, n, ha, hn, nh);
        CHECK(memcmp(POOL, want, sizeof want) == 0);
    }

    /* The handles of the sounds the items play are blanked too, the rest of
     * the items kept. */
    for (int i = 0; i < 4; i++) {
        store_int(&toy_item[i].sound, i < 2 ? 600 + i : 0);
        store(&toy_item[i].handle, &handle, sizeof handle);
        store(&toy_item[i].other, &handle, sizeof handle);
    }
    memcpy(items, toy_item, sizeof items);
    gdl_netstate_mask((unsigned char *)items, (uintptr_t)toy_item, sizeof items);
    for (int i = 0; i < 4; i++) {
        CHECK_EQ(items[i].handle, i < 2 ? 0 : handle);
        CHECK_EQ(items[i].other, handle);
        CHECK_EQ(items[i].sound, i < 2 ? 600 + i : 0);
    }
}

/* The full copies (rollback's resync checkpoints): the same bytes, objects
 * above the pool's mark included. A level releases its pool back to a mark and
 * keeps using what it made above it; a snapshot that left that out replayed a
 * moving node from where it had got to. */
static void test_full_copy(void)
{
    static Copy was;
    unsigned char *buf, *above = POOL + USED_BYTES - 50, node[50];
    size_t need, len;

    new_level();
    need = gdl_netstate_size();
    CHECK(need > USED_BYTES + sizeof toy_data + sizeof toy_bss + HOST_BYTES);
    buf = (unsigned char *)malloc(need);
    if (!buf)
        return;
    store_int(&lbl_00B891A0, USED_BYTES - 3 * PG); /* back to the mark */
    CHECK_EQ(gdl_netstate_size(), need);
    memcpy(node, above, sizeof node);
    sim_files[1] = 5;
    clock_frame = 1000;
    len = gdl_netstate_save(buf, need);
    CHECK(len > 0 && len <= need);
    copy_take(&was);
    CHECK_EQ(gdl_netstate_save(buf, need / 2), 0); /* no room: nothing written past it */

    change(toy_data, sizeof toy_data);
    change(toy_bss, sizeof toy_bss);
    change(POOL, USED_BYTES);
    others_run();
    aside_take();
    sim_files[1] = 6;
    clock_frame = 1007;
    CHECK_EQ(gdl_netstate_restore(buf, len), 0);
    CHECK(copy_same(&was));
    CHECK(memcmp(above, node, sizeof node) == 0);
    CHECK(aside_same());
    CHECK_EQ(sim_files[1], 5);
    CHECK_EQ(clock_frame, 1000);

    /* Not across a load, and not from something that isn't a snapshot. */
    change(toy_bss, 10);
    copy_take(&was);
    gdl_model_setups++;
    CHECK(gdl_netstate_restore(buf, len) != 0);
    gdl_model_setups--;
    CHECK(gdl_netstate_restore(buf, 16) != 0);
    buf[0] ^= 0xFF;
    CHECK(gdl_netstate_restore(buf, len) != 0);
    CHECK(copy_same(&was));
    free(buf);
}

/* The undo log is a ring too (64 MB in play, 1 here, so this runs first: the
 * log only grows). Once later frames have written over the pages a slot needs,
 * that slot refuses; it never gives back half a frame. */
static void test_log_full(void)
{
    static Copy was[4];
    Piece p[PIECES];
    log_mb("1");
    new_level();
    for (int s = 0; s < 4; s++) {
        int n = pieces(p);
        for (int i = 0; i < n; i++)
            change(p[i].at, p[i].len);
        others_run(); /* the music's buffer is logged with the rest */
        CHECK_EQ(save_at(s, 1100 + (uint64_t)s, 0), 0);
        copy_take(&was[s]);
    }
    change(toy_bss, 100);
    check_refused(0);
    CHECK_EQ(gdl_netstate_drestore(3, 0), 0);
    CHECK(copy_same(&was[3]));
    /* And on from there: the log takes up again. */
    change(toy_bss, 100);
    CHECK_EQ(save_at(4, 1104, 0), 0);
    CHECK_EQ(gdl_netstate_drestore(3, 0), 0);
    CHECK(copy_same(&was[3]));
    log_mb("16");
}

/* A frame of play: a few stores, mostly where the last ones were, now and then
 * a page nobody has written, or some more of the pool handed out. */
static void play_frame(void)
{
    Piece p[PIECES];
    int n = pieces(p);
    for (unsigned k = 1 + rnd() % 6; k; k--) {
        Piece *q = &p[rnd() % (unsigned)n];
        size_t at = rnd() % 4 ? (rnd() % 3) * 1000 : rnd() % q->len;
        size_t len = 1 + rnd() % (rnd() % 8 ? 40 : 9000);
        if (at >= q->len)
            at = 0;
        if (len > q->len - at)
            len = q->len - at;
        change(q->at + at, len);
    }
    if (rnd() % 12 == 0) {
        int used = USED_BYTES + (int)(rnd() % (LOW_BYTES - USED_BYTES));
        store_int(&lbl_00B891A0, used);
    }
    if (rnd() % 4 == 0)
        change(left_alone[rnd() % NLEFT].at, 1);
    if (rnd() % 4 == 0)
        change(gBuf + rnd() % (MUSIC_BYTES - 5000), 5000);
}

/* 1,200 frames as rollback.c runs them, from a fixed seed: live saves, go-backs
 * of a few frames with their replays' unchecked saves, a new level now and
 * then. Whatever a slot that restores gives back is the frame it says it is. */
static void test_long_play(void)
{
    static Copy was[SPARE];
    uint64_t f = 2000;
    int unchecked = 0, went_back = 0, nowhere = 0, levels = 0;

    rnd_state = 20261206;
    new_level();
    for (int step = 0; step < 1200 && !check_failures; step++) {
        unsigned what = rnd() % 100;
        play_frame();
        clock_frame = ++f;
        if (what < 1) {
            uint64_t held[SPARE];
            for (int s = 0; s < SPARE; s++)
                held[s] = gdl_netstate_dslot_frame(s);
            new_level();
            levels++;
            for (int s = 0; s < SPARE; s++)
                if (held[s])
                    check_refused(s);
            unchecked = 0;
        } else if (what < 20) {
            /* rollback.c's go_back, to a frame up to six back. */
            uint64_t back = f - 1 - rnd() % 6;
            int ok = 0;
            CHECK_EQ(gdl_netstate_dsave(SPARE, 0), 0);
            for (; back > f - (GDL_NET_RING - 2) && !ok; back--) {
                int s = (int)(back % SPARE);
                if (gdl_netstate_dslot_frame(s) != back)
                    continue;
                aside_take();
                if (gdl_netstate_drestore(s, 0) != 0)
                    continue;
                ok = 1;
                CHECK_EQ(clock_frame, back);
                CHECK_EQ(was[s].frame, back);
                CHECK(copy_same(&was[s]));
                CHECK(aside_same());
                f = back;
                for (int i = 0; i < SPARE; i++)
                    if (gdl_netstate_dslot_frame(i) > f)
                        gdl_netstate_ddrop(i);
                unchecked = (int)(rnd() % 4);
            }
            went_back += ok;
            nowhere += !ok;
        } else {
            int s = (int)(f % SPARE);
            CHECK_EQ(gdl_netstate_dsave(s, unchecked > 0 ? GDL_NET_NO_CHECK : 0), 0);
            copy_take(&was[s]);
            if (unchecked)
                unchecked--;
        }
    }
    /* The run did go back, and rarely found every slot gone (right after a
     * level's start there is nothing to go back to). */
    CHECK(went_back > 100);
    CHECK(levels > 3);
    CHECK(nowhere < went_back / 4);
}

/* Rollback goes back only to the ends of the main loop's own frames
 * (rollback.c). The loop passes four marks, the last just before its frame end;
 * a loop nested in it, a dialog's or a load's, passes none. The marks have to be
 * on with no setting, since an online game can start from the start screen, and
 * each frame end uses them up, or a dialog's would pass for the main loop's. */
static void test_marks(void)
{
    gdl_netstate_init();
    CHECK(gdl_netstate_mark_hook != NULL);
    if (!gdl_netstate_mark_hook)
        return;
    gdl_netstate_take_marks();
    for (int where = 0; where < 4; where++)
        gdl_netstate_mark_hook(where);
    CHECK_EQ(gdl_netstate_take_marks(), 0xF);
    CHECK_EQ(gdl_netstate_take_marks(), 0);
    gdl_netstate_mark_hook(0); /* a dialog opened early in a frame */
    CHECK_EQ(gdl_netstate_take_marks(), 1);
}

int main(int argc, char **argv)
{
    static const char *const vars[] = {"GDL_NETSTATE_CHECK", "GDL_NETSTATE_TRACE", "GDL_NETSTATE_NO_RENDER_HOLES",
                                       "GDL_WT_UNDO",        "GDL_WT_VERIFY",      "GDL_WT_STATS",
                                       "GDL_WT_OPEN_ALL",    "GDL_WT_CENSUS",      "GDL_NETSTATE_BENCH",
                                       "GDL_NETSTATE_TEST",  "GDL_NETSTATE_CPULOG", "GDL_ROLLBACK",
                                       "GDL_ROLLBACK_SIM"};
    for (size_t i = 0; i < sizeof vars / sizeof vars[0]; i++)
        set_env(vars[i], NULL);
    tracker = argc > 1 && strcmp(argv[1], "undo") == 0;

    {
        GdlNetRegion r[GDL_NET_MAX_REGIONS];
        new_level();
        if (!gdl_netstate_regions(r, GDL_NET_MAX_REGIONS)) {
            fprintf(stderr, "the toy's sections weren't found\n");
            return 1;
        }
    }
    CHECK_EQ(gdl_netstate_undo(), tracker);

    if (tracker)
        test_log_full();
    test_round_trip();
    test_item_sounds();
    test_platform_part();
    test_slots();
    test_spare_slot();
    test_level_change();
    test_pool_grows();
    test_only_what_changed();
    test_full_copy();
    test_live_copy();
    if (!tracker) {
        test_first_written();
        test_shared_check();
    }
    test_long_play();
    test_marks();
    return check_result(tracker ? "netstate undo slots" : "netstate dirty slots");
}
