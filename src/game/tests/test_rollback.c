/* rollback.c (docs/rollback.md), run for real under a toy game: a small
 * state stepped from the four pads by a main loop shaped like
 * GauntletMain's, with message boxes (nested loops), loads, saves and a map
 * screen in it. What rollback.c calls is stood in for here: netstate.c's
 * slots (a whole copy each, or a model of its dirty pages), net.c's final,
 * own and mesh pads, the frame clock, and the sound, picture, smoothing and
 * rumble hooks. Every run is compared frame by frame with the same game run
 * with every pad known at once, as ci.py's rollback checks do with the real
 * game's state hashes. No game files, network or real time.
 *
 * Numbers: a pass of the main loop that starts at clock f reads the pads of
 * frame f and ends as frame end f + 1, as in the game (platform.c moves the
 * clock before the frame hook). */
#include <setjmp.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "gdl_net.h"
#include "gdl_netstate.h"
#include "gdl_platform.h"
#include "../../platform/xdk/xapi/tests/check.h"

/* rollback.c's settings come from a table here, and what it says is kept
 * instead of printed; the summary it leaves for the exit isn't run. */
static const char *t_getenv(const char *name);
static int t_printf(const char *fmt, ...);
static int t_atexit(void (*fn)(void));
#undef printf
#define getenv t_getenv
#define printf t_printf
#define atexit t_atexit
#include "../rollback.c"
#undef getenv
#undef printf
#undef atexit

/* net.c's, pad.c's, platform.c's and netstate_mark.c's variables. */
int gdl_net_run_ahead, gdl_net_replaying, gdl_net_rollback_window, gdl_net_catching_up;
int gdl_net_resync_want;
uint32_t gdl_net_resync_from, gdl_net_copy_at;
uint64_t (*gdl_net_hash_at)(uint32_t frame);
GdlPadBotFn gdl_pad_rollback_hook;
GdlPadPresenceFn gdl_pad_presence_hook;
int gdl_rollback_top_set;
void (*gdl_rollback_barrier_hook)(void);
void (*gdl_file_write_barrier_hook)(void);
int gdl_netstate_skip_draw_now, gdl_frame_replaying;
int lbl_00BCDF8C; /* main_state: 9 as a gameplay pass ends, 6 in the menus, 8 inside game_main's own loops */

/* The settings and the log. */
static struct {
    const char *name, *value;
} t_sets[8];
static int t_nsets;
static char t_said[1 << 16];
static size_t t_said_n;

static const char *t_getenv(const char *name)
{
    for (int i = 0; i < t_nsets; i++)
        if (strcmp(t_sets[i].name, name) == 0)
            return t_sets[i].value;
    return NULL;
}

static void t_set(const char *name, const char *value)
{
    t_sets[t_nsets].name = name;
    t_sets[t_nsets++].value = value;
}

static int t_printf(const char *fmt, ...)
{
    va_list ap;
    int n;

    if (sizeof t_said - t_said_n < 1024)
        t_said_n = 0;
    va_start(ap, fmt);
    n = vsnprintf(t_said + t_said_n, sizeof t_said - t_said_n, fmt, ap);
    va_end(ap);
    if (n > 0)
        t_said_n += (size_t)n < sizeof t_said - t_said_n ? (size_t)n : 0;
    return n;
}

static int t_heard(const char *text)
{
    return strstr(t_said, text) != NULL;
}

static int t_atexit(void (*fn)(void))
{
    (void)fn;
    return 0;
}

/* The toy game --------------------------------------------------------------- */

#define T_PORTS 4
#define T_MAX 3600 /* frames kept */
#define T_COLD 12  /* pages the game writes only now and then */
#define T_THINGS 20
enum { T_MENU, T_PLAY };

typedef struct {
    int32_t pos[T_PORTS][2], hp[T_PORTS];
    int32_t thing[T_THINGS][3];                 /* where it is and its life */
    uint32_t seed, chain, steps, spawned, level;
    int32_t scene, left, box, cursor;
    int32_t load_in, save_in, end_in, open_in;  /* passes until a load, a save, the level's end, a file opened */
    int32_t stream;                             /* reads left of a file loading in the background */
    uint8_t in[T_PORTS];                        /* the players in */
    uint8_t cold[T_COLD][64];
} Toy;

static Toy toy;
static uint32_t toy_clock;                      /* the platform's frame clock */
static uint32_t t_loads;                        /* gdl_model_setups: no slot from before a load goes back */
static uint32_t t_closed;                       /* files closed: a slot from while one was read can't read it on */

/* What the players do: every port's own pads, held 1 to 8 frames, and
 * whether each is in the game. The reference run plays exactly this. */
static GdlNetPad t_script[T_PORTS][T_MAX + 64];
static uint8_t t_in[T_PORTS][T_MAX + 64];
static Toy t_ref_state[T_MAX + 64];
static uint64_t t_ref_hash[T_MAX + 64], t_hash[T_MAX + 64];
typedef struct {
    uint32_t frame, kind;
    uint64_t hash;
} Side; /* what the game did outside its state: a load, a save written */
static Side t_side[2][T_MAX];
static int t_nside[2], t_in_replay; /* and how many of them within a replay */

static const char *t_name;  /* the run, for what is said */
static int t_playing;       /* 1 the run with rollback, 0 the reference */
static int t_ready;         /* rollback.c has seen a frame end */
static int t_bad;           /* things found wrong in this run */
static uint32_t t_end, t_passes;
static int t_events;        /* message boxes, loads, saves, files and level ends at random */
static int32_t t_delay;     /* passes from what sets off a load, a save or a file to it: at 0 some are first
                             * come to within a replay */
static uint32_t t_load_at, t_box_at, t_box_len;
static int t_local;         /* the port played on this console */
static uint32_t t_window, t_ahead;
static int t_calm;          /* frames shown in a row outside gameplay, since the last go-back */
static uint32_t t_shown;    /* the newest main-loop frame shown */
static int t_pass_replays;  /* the pass now ends as a frame shown before */
static jmp_buf t_top;
static int t_jumps, t_resets;

static void bad(const char *what, unsigned long long a, unsigned long long b)
{
    if (t_bad++ < 4)
        fprintf(stderr, "  %s, frame %u: %s (%llu, %llu)\n", t_name, (unsigned)toy_clock, what, a, b);
}

static uint64_t t_state_hash(void)
{
    uint64_t h = 1469598103934665603ull ^ toy_clock;
    const unsigned char *p = (const unsigned char *)&toy;
    size_t i;

    for (i = 0; i + 8 <= sizeof toy; i += 8) {
        uint64_t w;
        memcpy(&w, p + i, 8);
        h = (h ^ w) * 1099511628211ull;
        h ^= h >> 29;
    }
    for (; i < sizeof toy; i++)
        h = (h ^ p[i]) * 1099511628211ull;
    return h;
}

/* Sounds, pictures, rumble and smoothing: whether each is held or let go
 * while frames are run again, and with the frames they are given. */
static int t_rumble_held, t_ds_open, t_smooth_open, t_rewalk_owed;
static uint64_t t_ds_label, t_ds_from, t_ds_to;
static uint32_t t_ds_count;
static unsigned t_smooth_live, t_live_ends, t_rewalks;

void gdl_pad_rumble_hold(int hold)
{
    t_rumble_held = hold;
}

void gdl_ds_frame_begin(uint64_t frame)
{
    t_ds_label = frame;
}

void gdl_ds_replay_begin(uint64_t from, uint64_t live)
{
    if (from != (uint64_t)toy_clock + 1)
        bad("a replay's sounds from another frame than it starts at", from, toy_clock);
    t_ds_open = 1;
    t_ds_from = from;
    t_ds_to = live;
    t_ds_count = 0;
}

void gdl_ds_replay_end(void)
{
    if (!t_ds_open)
        bad("a replay's sounds ended without a beginning", 0, 0);
    if (toy_clock != t_ds_to || t_ds_count != t_ds_to - t_ds_from + 1)
        bad("a replay didn't run exactly the frames since it went back", t_ds_count, t_ds_to - t_ds_from + 1);
    t_ds_open = 0;
}

void gdl_ds_replay_stats(unsigned long long *first, unsigned long long *kept, unsigned long long *added,
                         unsigned long long *cut)
{
    *first = *kept = *added = *cut = 0;
}

static void t_take_slots(void);

void gdl_smooth_shown(void)
{
    t_smooth_open = 1;
    t_take_slots(); /* the first thing a go-back does, before it looks for its slot */
}

void gdl_smooth_cancel(void)
{
    t_smooth_open = 0;
}

void gdl_smooth_put_right(unsigned long long frame)
{
    if (frame != toy_clock)
        bad("the characters put right at another frame", frame, toy_clock);
    t_smooth_open = 0;
}

void gdl_smooth_frame_end(int replayed_)
{
    if (!!replayed_ != t_pass_replays)
        bad("a frame's slide counted as the wrong kind", (unsigned)replayed_, (unsigned)t_pass_replays);
    if (!replayed_)
        t_smooth_live++;
}

int gdl_netstate_tracked(void)
{
    return 1;
}

int gdl_netstate_undo(void)
{
    return 0;
}

void gdl_mb_rewalk(void)
{
    t_rewalk_owed = 0;
    t_rewalks++;
}

/* Whether rollback.c predicts in this run: not with GDL_ROLLBACK=0, nor in
 * a session whose window is 0. */
static int t_active(void)
{
    return gdl_pad_rollback_hook && !(gdl_net_active() && gdl_net_rollback_window <= 0);
}

/* The checks a pass must pass, at its start and at its end: a frame shown
 * before is run again without a picture, a draw, a rumble or a new sound;
 * a frame shown for the first time has them all back. */
static void t_check(uint32_t n)
{
    int again = n <= t_shown;

    t_pass_replays = again;
    if (!t_playing || !t_ready || !t_active())
        return;
    if (!!gdl_frame_replaying != again)
        bad(again ? "a frame run again would make a picture" : "a frame shown runs as a replay", n, t_shown);
    if (!!gdl_netstate_skip_draw_now != again)
        bad(again ? "a frame run again is drawn" : "a frame shown isn't drawn", n, t_shown);
    if (!!t_rumble_held != again)
        bad(again ? "a frame run again would rumble" : "the rumble stays held after a replay", n, t_shown);
    if (t_ds_open != again)
        bad(again ? "a frame run again plays its sounds anew" : "the sounds are still a replay's", n, t_shown);
    if (gdl_net_active() && !!gdl_net_replaying != again)
        bad(again ? "a frame run again waits for the network" : "a frame shown is off the network", n, t_shown);
    if (!again && t_smooth_open)
        bad("a frame shown with a go-back's slide still open", n, t_shown);
    if (t_rewalk_owed)
        bad("a frame runs on nodes the walk wrote in the frames gone back from", n, t_shown);
    if (t_ds_label != n)
        bad("the frame's sounds are counted for another", t_ds_label, n);
}

/* The network ---------------------------------------------------------------- */

static struct {
    int on, active;
    int local;
    uint32_t delay;
    uint32_t lat, jit, burst, burst_len; /* how late the merged pads come, in frames */
    int hints;                           /* the joiners' own pads, straight (the mesh) */
    uint32_t tick;                       /* wall time, a frame each */
    uint32_t final, own, hint[T_PORTS];
    int waits, wait_calls, wait_fails;
} tnet;

static uint32_t t_net_late(uint32_t f)
{
    uint32_t l = tnet.lat + (tnet.jit ? (f * 2654435761u >> 16) % (tnet.jit + 1) : 0);

    if (tnet.burst && f % tnet.burst < tnet.burst_len)
        l += tnet.burst_len - f % tnet.burst; /* nothing for a while, then all of it at once */
    return l;
}

static void t_net_pump(void)
{
    while (tnet.tick >= tnet.final + 1 + t_net_late(tnet.final + 1))
        tnet.final++;
    for (int p = 0; p < T_PORTS; p++)
        while (tnet.tick >= tnet.hint[p] + 2)
            tnet.hint[p]++;
}

/* gdl_net_frame: once the clock moved on, the frame waits for the pads it
 * may not run ahead of. */
static void t_net_frame(uint32_t n)
{
    uint32_t guard = 0;

    if (!t_playing || !tnet.on || !tnet.active || gdl_net_replaying)
        return;
    tnet.tick = n; /* the others wait for this console in turn: a wait doesn't put it behind for good */
    t_net_pump();
    while (tnet.final + (uint32_t)gdl_net_run_ahead < n) {
        tnet.tick++;
        tnet.waits++;
        t_net_pump();
        if (++guard > 100000) {
            bad("a frame waits for its pads for good", tnet.final, n);
            break;
        }
    }
    tnet.own = n + tnet.delay;
}

int gdl_net_configured(void)
{
    return tnet.on;
}

int gdl_net_active(void)
{
    return tnet.on && tnet.active;
}

int gdl_net_local_port(void)
{
    return tnet.local;
}

uint32_t gdl_net_final_through(void)
{
    return tnet.final;
}

int gdl_net_final_pad(uint32_t f, int port, GdlNetPad *st)
{
    memset(st, 0, sizeof *st);
    if (port < 0 || port >= T_PORTS)
        return -1;
    if (f > tnet.final) {
        /* Another joiner's own pad, sent here straight; a player the host
         * dropped still sends for a while. */
        uint32_t h = f < tnet.hint[port] ? f : tnet.hint[port];
        if (!tnet.hints || port == tnet.local || port == 0 || h <= tnet.final ||
            !(t_in[port][h] || (h > 20 && t_in[port][h - 20])))
            return -1;
        *st = t_script[port][h];
        return 1;
    }
    if (tnet.final - f >= 256)
        return -1; /* out of net.c's ring */
    if (!t_in[port][f])
        return 0;
    *st = t_script[port][f];
    return 1;
}

int gdl_net_own_pad(uint32_t f, GdlNetPad *st)
{
    memset(st, 0, sizeof *st);
    if (f > tnet.own || tnet.own - f > 60)
        return -1;
    *st = t_script[tnet.local][f];
    return 1;
}

void gdl_net_wait_final(uint32_t f)
{
    tnet.wait_calls++;
    if (tnet.wait_fails)
        return; /* 5 s went by and they never came */
    while (tnet.final < f) {
        tnet.tick++;
        t_net_pump();
    }
}

/* Resyncs and the live copy: what net.c asks for, and what it is told. */
static uint32_t t_ask_at, t_ask_from, t_expect_ck, t_restored_ck;
static int t_resync_calls, t_resync_ok;
static uint32_t t_copy_at, t_copied;
static int t_reopens; /* gdl_io_reopen: after a resync or a copy, once */
static int t_copy_calls, t_copy_settled, t_trust = 1; /* the states should be the reference's */

void gdl_net_resync_result(int ok)
{
    gdl_net_resync_want = 0;
    t_resync_calls++;
    t_resync_ok = ok;
    if (ok ? !t_expect_ck || t_restored_ck != t_expect_ck : t_expect_ck != 0)
        bad("resynced from another checkpoint than the newest one that counts by then", t_restored_ck, t_expect_ck);
    if (ok)
        t_trust = 1;
}

int gdl_net_copy_point(uint32_t f, int settled)
{
    gdl_net_copy_at = 0;
    t_copy_calls++;
    t_copy_settled = settled;
    if (!settled)
        return 0;
    toy = t_ref_state[f]; /* the host's game */
    toy_clock = f;
    t_copied = f;
    t_trust = 1;
    return 1;
}

/* netstate.c's slots ---------------------------------------------------------- */

typedef struct {
    int valid;
    uint32_t frame, loads, closed, seq, gen, hot;
    Toy s;
} TSlot;
static TSlot t_slot[GDL_NET_RING];
static unsigned long long t_drops;
static int t_pages; /* model the dirty pages: a page written for the first time is found by a checked save */
static uint32_t t_seq, t_gen, t_base_loads, t_hot, t_seen[T_COLD];
static uint8_t t_base[T_COLD][64];
static int t_restoring, t_restores;
static const char *t_why = "";
static int t_drop_one, t_drop_all, t_drop_replays; /* what a case takes away */
static uint32_t t_lost_frame;
static int t_files_open = 1;

static void t_bring_page_base(void)
{
    memcpy(t_base, toy.cold, sizeof t_base);
    t_hot = 0;
    t_base_loads = t_loads;
    t_gen++;
    for (int p = 0; p < T_COLD; p++)
        t_seen[p] = t_seq;
}

int gdl_netstate_dsave(int slot, int flags)
{
    TSlot *s;

    if (slot < 0 || slot >= GDL_NET_RING)
        return -1;
    s = &t_slot[slot];
    s->valid = 0;
    if (t_pages) {
        if (t_base_loads != t_loads || !t_gen)
            t_bring_page_base();
        t_seq++;
        for (int p = 0; p < T_COLD && !(flags & GDL_NET_NO_CHECK); p++) {
            if (t_hot & (1u << p))
                continue;
            if (memcmp(toy.cold[p], t_base[p], sizeof t_base[p]) == 0) {
                t_seen[p] = t_seq;
                continue;
            }
            /* Slots saved since the page was last seen unchanged miss it. */
            t_hot |= 1u << p;
            for (int i = 0; i < GDL_NET_RING; i++)
                if (i != slot && t_slot[i].valid && t_slot[i].gen == t_gen && t_slot[i].seq > t_seen[p]) {
                    t_slot[i].valid = 0;
                    t_drops++;
                }
        }
    }
    if (t_drop_replays && gdl_frame_replaying && !(flags & GDL_NET_NO_CHECK))
        t_drops++; /* a page first written in every replay, for ever */
    s->s = toy;
    s->hot = t_pages ? t_hot : ~0u;
    s->frame = toy_clock;
    s->loads = t_loads;
    s->closed = t_closed;
    s->seq = t_seq;
    s->gen = t_gen;
    s->valid = 1;
    return 0;
}

/* The slot a go-back wants is taken away from it now and then, or all of
 * them once. */
static void t_take_slots(void)
{
    static unsigned n;

    if (t_drop_one && ++n % (unsigned)t_drop_one == 0)
        t_slot[(pending - 1) % (GDL_NET_RING - 1)].valid = 0;
    if (t_drop_all && pending > (uint64_t)t_drop_all) {
        for (int i = 0; i < GDL_NET_RING; i++)
            t_slot[i].valid = 0;
        t_lost_frame = (uint32_t)pending;
        t_drop_all = 0;
        t_trust = 0;
    }
}

void gdl_netstate_ddrop(int slot)
{
    if (slot >= 0 && slot < GDL_NET_RING)
        t_slot[slot].valid = 0;
}

uint64_t gdl_netstate_dslot_frame(int slot)
{
    return slot >= 0 && slot < GDL_NET_RING && t_slot[slot].valid ? t_slot[slot].frame : 0;
}

unsigned long long gdl_netstate_ddropped(void)
{
    return t_drops;
}

const char *gdl_netstate_dwhy(void)
{
    return t_why;
}

/* The files a restore puts back where they were (fakelib_files.c) are
 * sought through file.c, whose seeks are barriers. */
static void t_restore_files(void)
{
    if (t_files_open && gdl_rollback_barrier_hook)
        gdl_rollback_barrier_hook();
}

int gdl_netstate_drestore(int slot, int flags)
{
    TSlot *s = slot >= 0 && slot < GDL_NET_RING ? &t_slot[slot] : NULL;
    uint8_t cold[T_COLD][64];

    (void)flags;
    if (t_restoring) {
        bad("a go-back inside a restore, which ran out of stack", toy_clock, 0);
        return GDL_NET_REFUSED;
    }
    if (!s || !s->valid || s->loads != t_loads) {
        t_why = !s || !s->valid ? "slot dropped" : "a model set up since";
        return GDL_NET_REFUSED;
    }
    /* Frame n's pads are read after frame end n: that slot is still right,
     * the next one isn't. */
    if (pending && s->frame > pending)
        bad("gone back to a frame that ran on the wrong pad", s->frame, pending);
    if (s->s.stream > 0 && s->closed != t_closed)
        bad("gone back to read a file closed since", s->frame, s->closed);
    if (t_copied && s->frame < t_copied)
        bad("gone back to the game from before the host's came", s->frame, t_copied);
    t_restores++;
    t_calm = 0;
    t_restoring = 1;
    memcpy(cold, toy.cold, sizeof cold);
    toy = s->s;
    for (int p = 0; p < T_COLD; p++)
        if (!(s->hot & (1u << p))) /* not in the slot: the base's if known written, else as it is */
            memcpy(toy.cold[p], t_hot & (1u << p) ? t_base[p] : cold[p], sizeof cold[p]);
    t_rewalk_owed = 1;
    t_restore_files();
    toy_clock = s->frame;
    t_restoring = 0;
    return 0;
}

/* The checkpoints: a whole copy, growing as a level's pool fills. */
typedef struct {
    uint32_t frame, loads;
} THead;

size_t gdl_netstate_size(void)
{
    return sizeof(THead) + sizeof(Toy) + (toy.spawned % 64) * 40;
}

size_t gdl_netstate_save(void *buf, size_t cap)
{
    THead h;
    size_t need = gdl_netstate_size();

    if (need > cap)
        return 0;
    h.frame = toy_clock;
    h.loads = t_loads;
    memcpy(buf, &h, sizeof h);
    memcpy((char *)buf + sizeof h, &toy, sizeof toy);
    memset((char *)buf + sizeof h + sizeof toy, 0xEE, need - sizeof h - sizeof toy);
    return need;
}

int gdl_netstate_restore(const void *buf, size_t len)
{
    THead h;

    if (len < sizeof h + sizeof toy)
        return -1;
    memcpy(&h, buf, sizeof h);
    if (h.loads != t_loads)
        return -2;
    t_restored_ck = h.frame;
    t_calm = 0;
    memcpy(&toy, (const char *)buf + sizeof h, sizeof toy);
    t_rewalk_owed = 1;
    t_restore_files();
    toy_clock = h.frame;
    return 0;
}

/* patches.txt, ml_mem.c: a checkpoint or the host's game brings the files it
 * had open, so they are opened again, and that is no barrier. */
void gdl_io_reopen(void)
{
    t_reopens++;
    if (!restoring)
        bad("the files were opened again outside a restore", t_reopens, 0);
}

void gdl_netstate_set_check(unsigned n)
{
    (void)n;
}

uint64_t gdl_clock_frame(void)
{
    return toy_clock;
}

uint64_t gdl_statehash_now(void)
{
    return t_state_hash();
}

void gdl_statehash_spoil(void)
{
    toy.hp[0] += 1000; /* player 1's armour, and nothing else ever puts it back */
    t_trust = 0;
}

void gdl_debug_item_chain(unsigned long long frame)
{
    (void)frame;
}

static unsigned t_marks;

unsigned gdl_netstate_take_marks(void)
{
    unsigned m = t_marks;
    t_marks = 0;
    return m;
}

void gdl_timer_wait_reset(void)
{
    t_resets++;
}

void gdl_rollback_jump(void)
{
    t_jumps++;
    longjmp(t_top, 1);
}

/* The game ------------------------------------------------------------------- */

/* The frames shown may use a remote player's pad only as old as the window,
 * and none but the real one a frame or two out of gameplay; this console's
 * own pad is always the one pressed. */
static void t_look(int p, const GdlNetPad *st)
{
    uint32_t f = toy_clock, k;

    if (!t_playing || !t_ready || !gdl_pad_rollback_hook || f + 1 <= t_shown)
        return;
    if (p == t_local) {
        if (memcmp(st, &t_script[p][f], sizeof *st) != 0)
            bad("this console's player isn't played as pressed", (unsigned)p, f);
        return;
    }
    if (tnet.on && f > tnet.final + t_window)
        bad("a frame shown runs further ahead of the pads than the window", f, tnet.final);
    if (t_calm >= 2) {
        if (memcmp(st, &t_script[p][f], sizeof *st) != 0)
            bad("a menu or a message box runs on a predicted pad", (unsigned)p, f);
        return;
    }
    for (k = 0; k <= t_window && k <= f; k++)
        if (memcmp(st, &t_script[p][f - k], sizeof *st) == 0)
            break;
    if (k > t_window)
        bad("a frame shown plays a pad older than the window", (unsigned)p, f);
    else if (k > t_ahead)
        t_ahead = k;
}

static int t_present(int p)
{
    uint32_t f = toy_clock;
    int in = t_in[p][f];

    if (!t_playing)
        return in;
    if (tnet.on && f > tnet.final)
        in = t_in[p][0]; /* the session's start mask, for a frame not final */
    if (gdl_pad_presence_hook)
        in = gdl_pad_presence_hook(p, f, in);
    return in;
}

static GdlNetPad t_pad(int p)
{
    uint32_t f = toy_clock;
    GdlNetPad st = t_script[p][f];

    if (!t_playing)
        return st;
    if (tnet.on && (f > tnet.final || !t_in[p][f]))
        memset(&st, 0, sizeof st);
    if (gdl_pad_rollback_hook)
        gdl_pad_rollback_hook(p, f, &st.buttons, st.analog, &st.lx, &st.ly, &st.rx, &st.ry);
    t_look(p, &st);
    return st;
}

/* The pads as PlayerControls reads them, at the pass's start: presence for
 * every port before each pad (pad.c's refresh_connections). */
static void t_pads(int menu)
{
    for (int p = 0; p < T_PORTS; p++) {
        GdlNetPad st;
        int in = 0;
        for (int q = 0; q < T_PORTS; q++) {
            int i = t_present(q);
            if (q == p)
                in = i;
        }
        if (in != toy.in[p]) { /* a player comes or goes */
            toy.in[p] = (uint8_t)in;
            toy.pos[p][0] = toy.pos[p][1] = in ? 10 * p : 0;
            toy.hp[p] = in ? 100 : 0;
        }
        if (!in) {
            toy.chain = toy.chain * 33u + 7u;
            continue;
        }
        st = t_pad(p);
        if (menu) {
            toy.cursor += ((st.buttons >> 1) & 1) - (st.buttons & 1);
            if ((st.buttons & 0x10) && toy.box > 1 && toy.box < 100)
                toy.box = 1; /* START closes a message box, but for the longest */
        } else {
            toy.pos[p][0] += (st.buttons & 1) - ((st.buttons >> 1) & 1) + st.lx / 12000;
            toy.pos[p][1] += ((st.buttons >> 2) & 1) - ((st.buttons >> 3) & 1);
            if (st.analog[0] > 200)
                toy.hp[p]--;
        }
        toy.seed = toy.seed * 1664525u + 1013904223u + st.buttons + st.analog[0] * 257u + (uint16_t)st.ly;
        toy.chain = (toy.chain << 5 | toy.chain >> 27) ^ (st.buttons * 2654435761u + (uint32_t)p + (uint16_t)st.rx);
    }
    toy.steps++;
}

static void t_side_effect(uint32_t kind)
{
    Side *s = &t_side[t_playing][t_nside[t_playing]];

    if (t_nside[t_playing] == T_MAX)
        return;
    t_nside[t_playing]++;
    t_in_replay += gdl_frame_replaying;
    s->frame = toy_clock;
    s->kind = kind;
    s->hash = t_state_hash();
}

/* A level's load, as SetupModel's: the barrier first, since nothing goes
 * back across it. */
static void t_load(void)
{
    if (gdl_rollback_barrier_hook && t_playing)
        gdl_rollback_barrier_hook();
    t_loads++;
    toy.level++;
    memset(toy.cold[toy.level % T_COLD], (int)(toy.level & 0xFF), sizeof toy.cold[0]);
    t_side_effect(1);
}

static void t_save_game(void)
{
    if (gdl_file_write_barrier_hook && t_playing)
        gdl_file_write_barrier_hook();
    t_side_effect(2);
}

static void t_end_frame(int main_loop);

/* A message box: its own loop of frames inside the game's. */
static void t_box(uint32_t n)
{
    toy.box = (int32_t)n;
    while (toy.box > 0) {
        t_check(toy_clock + 1);
        t_pads(1);
        if (toy.box == 2 && (int32_t)n > t_delay + 2)
            t_load(); /* a picture for a long one */
        toy.box--;
        t_end_frame(0);
    }
}

static void t_world(void)
{
    uint32_t r = toy.seed >> 16;

    for (int i = 0; i < T_THINGS; i++)
        if (toy.thing[i][2] > 0) {
            int p = i % T_PORTS;
            toy.thing[i][0] += (toy.pos[p][0] > toy.thing[i][0]) - (toy.pos[p][0] < toy.thing[i][0]);
            toy.thing[i][1] += (toy.pos[p][1] > toy.thing[i][1]) - (toy.pos[p][1] < toy.thing[i][1]);
            toy.thing[i][2]--;
            if (toy.thing[i][0] == toy.pos[p][0] && toy.thing[i][1] == toy.pos[p][1])
                toy.hp[p] -= 2;
        }
    if (r % 17 == 0) { /* a monster comes out of a generator */
        int32_t *t = toy.thing[toy.spawned++ % T_THINGS];
        t[0] = toy.pos[r & 3][0] + (int32_t)(r % 9) - 4;
        t[1] = toy.pos[r & 3][1] + (int32_t)(r % 7) - 3;
        t[2] = 40 + (int32_t)(r % 40);
    }
    if (r % 29 == 3) {
        uint8_t *page = toy.cold[(r >> 4) % T_COLD];
        page[(r >> 2) % 64] = (uint8_t)(toy.spawned + r);
        page[0]++;
    }
}

/* One pass of the main loop. */
static void t_pass(void)
{
    int play = toy.scene == T_PLAY;
    uint32_t r = 0;

    t_check(toy_clock + 1);
    t_pads(!play);
    if (play) {
        t_world();
        r = toy.seed >> 16;
        lbl_00BCDF8C = 8;
        if (toy_clock == t_box_at && t_box_at)
            t_box(t_box_len);
        else if (t_events && r % 89 == 1)
            t_box(4 + r % 8);
        else if (t_events && r % 331 == 1)
            t_box(20 + r % 8);
        /* What can't be undone (a load, a save, a level's end, a file's
         * reads) comes t_delay passes after what sets it off. */
        if (t_events && r % 127 == 2 && !toy.load_in)
            toy.load_in = 1 + t_delay + (int32_t)(r % 5);
        if (t_events && r % 101 == 3 && !toy.save_in)
            toy.save_in = 1 + t_delay + (int32_t)(r % 9);
        if (t_events && r % 397 == 4 && !toy.end_in)
            toy.end_in = 1 + t_delay;
        if (t_events && r % 53 == 5 && !toy.open_in && !toy.stream)
            toy.open_in = 1 + t_delay;
        if ((toy_clock == t_load_at && t_load_at) || (toy.load_in && --toy.load_in == 0))
            t_load();
        if (toy.save_in && --toy.save_in == 0)
            t_save_game();
        if (toy.end_in && --toy.end_in == 0) { /* the map screen */
            toy.scene = T_MENU;
            toy.left = 12;
        }
        lbl_00BCDF8C = 9;
    } else {
        /* The map screen's first load: in its first frame, whose pads are
         * predicted as gameplay's are, or in its second, whose pads may be
         * too though the session no longer runs ahead. */
        if (toy.left == 11 + (int32_t)(toy.level & 1))
            t_load();
        if (--toy.left <= 0) {
            t_load();
            toy.scene = T_PLAY;
        }
        lbl_00BCDF8C = 6;
    }
    if (toy.open_in && --toy.open_in == 0) { /* a file opened to load as play goes on */
        if (gdl_rollback_barrier_hook && t_playing)
            gdl_rollback_barrier_hook(); /* gdl_fopen's (file.c, io_barrier) */
        toy.stream = 8 + (int32_t)(r % 20);
    }
    t_marks |= 8u; /* gdl_netstate_mark(3), only in the main loop */
    t_end_frame(1);
    /* serve_io after MBEndFrame: 32 KB a frame, each read a barrier. A
     * go-back found inside a frame goes to the loop's top without it, for
     * the frame it went back to; no read is lost by that, since a frame
     * with one before it had all its pads. (FrameCounter, counted here too,
     * falls behind then; only the fly-by's frame rate reads it.) */
    if (toy.stream > 0) {
        if (gdl_rollback_barrier_hook && t_playing)
            gdl_rollback_barrier_hook();
        if (--toy.stream == 0) { /* read, and closed: the game goes on with it */
            t_closed++;
            toy.seed ^= 0x5A5A5A5Au;
            toy.level += 100;
            t_side_effect(3);
        }
    }
}

static void t_check_kept(void)
{
    uint32_t sure = (uint32_t)known + 1; /* every pad up to this frame end was the real one */

    if (!t_trust)
        return;
    for (int i = 0; i < GDL_NET_RING - 1 && !t_pages; i++) {
        const TSlot *s = &t_slot[i];
        if (s->valid && s->loads == t_loads && s->frame <= sure && s->frame <= toy_clock &&
            memcmp(&s->s, &t_ref_state[s->frame], sizeof(Toy)) != 0)
            bad("a slot kept holds a game that never was", s->frame, (unsigned)i);
    }
    for (int i = 0; i < CKS; i++)
        if (ck[i].state == 2 && ck[i].frame <= sure && ck[i].len >= sizeof(THead) + sizeof(Toy) &&
            memcmp(ck[i].buf + sizeof(THead), &t_ref_state[ck[i].frame], sizeof(Toy)) != 0)
            bad("a checkpoint that counts holds a game that never was", ck[i].frame, (unsigned)i);
}

/* A frame shown, after rollback.c's say. */
static void t_live_end(uint32_t n, int main_loop, int replayed_)
{
    int play = main_loop && lbl_00BCDF8C == 9;

    /* A replay that ends in a menu or a box left the session's wait as it
     * was: the frame after it is as the first one out of gameplay. */
    t_calm = play || replayed_ ? 0 : t_calm + 1;
    if (replayed_ || n % 16 == 0)
        t_check_kept();
    if (!gdl_net_active() || !gdl_pad_rollback_hook || gdl_net_rollback_window <= 0)
        return;
    if (!replayed_ && gdl_net_run_ahead != (play ? (int)t_window : 0))
        bad("the session runs ahead by another window", (unsigned)gdl_net_run_ahead, (unsigned)play);
    /* The desync check's state hash: right once the frame's pads are all
     * real, and never one of a predicted frame. */
    if (gdl_net_hash_at && t_trust && first_frame) {
        uint32_t m = n / 30 * 30, ask = m >= 30 && n % 30 == 0 ? m - 30 : 0;
        uint64_t h = m > first_frame ? gdl_net_hash_at(m) : 0;
        if (h && m >= t_copied && h != t_ref_hash[m])
            bad("the state hash of a frame not final yet was given out", m, known);
        if (ask > first_frame && ask >= t_copied && gdl_net_hash_at(ask) != t_ref_hash[ask])
            bad("a final frame's state hash is wrong or missing", ask, known);
    }
}

/* What net.c asks for at a frame end. */
static void t_ask(uint32_t n, int main_loop)
{
    if (t_copy_at && n == t_copy_at - 20)
        gdl_net_copy_at = t_copy_at;
    if (t_ask_at && n >= t_ask_at && main_loop && !gdl_frame_replaying) {
        t_ask_at = 0;
        if (t_state_hash() == t_ref_hash[n])
            bad("the game had come together again before the resync", n, 0);
        gdl_net_resync_want = 1;
        gdl_net_resync_from = t_ask_from;
    }
    if (gdl_net_resync_want && main_loop && !gdl_frame_replaying) {
        t_expect_ck = 0;
        for (int i = 0; i < CKS; i++) {
            THead h;
            if (ck[i].state != 2 || ck[i].frame > gdl_net_resync_from || ck[i].frame >= n)
                continue;
            memcpy(&h, ck[i].buf, sizeof h);
            if (ck[i].frame > t_expect_ck)
                t_expect_ck = n - ck[i].frame <= 200 && h.loads == t_loads ? (uint32_t)ck[i].frame : 0;
        }
    }
}

static void t_end_frame(int main_loop)
{
    uint32_t n = toy_clock + 1;
    int again = n <= t_shown;

    t_check(n);
    if (main_loop && n > t_shown)
        t_shown = n;
    toy_clock = n;
    t_net_frame(n);
    if (n >= T_MAX + 64) {
        bad("the run went past its end", n, 0);
        longjmp(t_top, 2);
    }
    if (!t_playing) {
        t_ref_hash[n] = t_state_hash();
        t_ref_state[n] = toy;
        return;
    }
    t_ask(n, main_loop);
    if (gdl_frame_replaying)
        t_ds_count++;
    if (!again)
        t_live_ends++;
    t_pass_replays = again;
    gdl_rollback_frame(n);
    t_ready = 1;
    if (toy_clock != n)
        return; /* gone back: the frame runs again */
    t_hash[n] = t_state_hash();
    if (!gdl_frame_replaying)
        t_live_end(n, main_loop, again);
}

/* Runs ------------------------------------------------------------------------ */

static uint32_t t_rand;

static uint32_t t_rnd(uint32_t n)
{
    t_rand = t_rand * 1664525u + 1013904223u;
    return (t_rand >> 16) % n;
}

/* rollback.c's own state lasts as long as the process: here each run starts
 * as a fresh one would. */
static void t_reset_core(void)
{
    for (int i = 0; i < CKS; i++)
        free(ck[i].buf);
    memset(ck, 0, sizeof ck);
    on = -1;
    memset(hist_hash, 0, sizeof hist_hash);
    memset(hist_hash_frame, 0, sizeof hist_hash_frame);
    latency = jitter = window = 0;
    head = replay_to = known = first_frame = pending = predicted_to = replay_from = 0;
    predicting = replay_again = 0;
    replay_drops = 0;
    memset(used, 0, sizeof used);
    memset(used_frame, 0, sizeof used_frame);
    memset(truth, 0, sizeof truth);
    memset(truth_frame, 0, sizeof truth_frame);
    memset(used_in, 0, sizeof used_in);
    memset(truth_in, 0, sizeof truth_in);
    memset(used_in_frame, 0, sizeof used_in_frame);
    memset(truth_in_frame, 0, sizeof truth_in_frame);
    memset(saved_at, 0, sizeof saved_at);
    memset(depth_hist, 0, sizeof depth_hist);
    rollbacks = replayed = refused = stalls = mispredicts = further = lost = barriers = rechecked = gone = 0;
    presence_mispredicts = copies = ck_taken = ck_dropped = resyncs = resync_fails = 0;
    rng_state = 12345;
    ck_cap = 0;
    ck_on = -1;
    ck_due = 0;
    memset(spoil_at, 0, sizeof spoil_at);
    sim_local = restoring = 0;
}

/* A new run: the players' pads for its seed, everything else as it starts. */
static void t_new(const char *name, uint32_t seed, uint32_t frames)
{
    t_name = name;
    t_rand = seed;
    for (int p = 0; p < T_PORTS; p++)
        for (uint32_t f = 0; f < T_MAX + 64;) {
            GdlNetPad st;
            memset(&st, 0, sizeof st);
            st.buttons = (uint16_t)(t_rnd(16) | (t_rnd(12) == 0 ? 0x10 : 0));
            st.analog[0] = (uint8_t)t_rnd(256);
            st.lx = (int16_t)(t_rnd(5) * 12000 - 24000);
            st.ly = (int16_t)t_rnd(1000);
            st.rx = (int16_t)t_rnd(1000);
            for (uint32_t hold = 1 + t_rnd(8); hold && f < T_MAX + 64; hold--, f++) {
                t_script[p][f] = st;
                t_in[p][f] = 1;
            }
        }
    t_reset_core();
    gdl_pad_rollback_hook = NULL;
    gdl_pad_presence_hook = NULL;
    gdl_rollback_barrier_hook = gdl_file_write_barrier_hook = NULL;
    gdl_net_hash_at = NULL;
    gdl_net_run_ahead = gdl_net_replaying = gdl_net_rollback_window = gdl_net_catching_up = 0;
    gdl_net_resync_want = 0;
    gdl_net_resync_from = gdl_net_copy_at = 0;
    gdl_netstate_skip_draw_now = gdl_frame_replaying = gdl_rollback_top_set = 0;
    memset(&tnet, 0, sizeof tnet);
    memset(t_slot, 0, sizeof t_slot);
    memset(t_hash, 0, sizeof t_hash);
    t_nsets = 0;
    t_said_n = 0;
    t_said[0] = 0;
    t_drops = 0;
    t_pages = 0;
    t_seq = t_gen = t_base_loads = t_hot = 0;
    memset(t_seen, 0, sizeof t_seen);
    t_restoring = t_restores = t_drop_one = t_drop_all = t_drop_replays = 0;
    t_lost_frame = 0;
    t_files_open = 1;
    t_events = 1;
    t_delay = 20;
    t_load_at = t_box_at = t_box_len = 0;
    t_local = 0;
    t_window = 4;
    t_ahead = 0;
    t_ask_at = t_ask_from = t_expect_ck = t_restored_ck = 0;
    t_resync_calls = t_resync_ok = 0;
    t_copy_at = t_copied = 0;
    t_reopens = 0;
    t_copy_calls = t_copy_settled = 0;
    t_trust = 1;
    t_bad = 0;
    t_end = frames;
}

static void t_start_game(int playing)
{
    memset(&toy, 0, sizeof toy);
    toy.scene = T_MENU;
    toy.left = 20;
    toy.seed = t_rand;
    toy_clock = 0;
    t_loads = t_closed = 0;
    t_nside[playing] = 0;
    t_in_replay = 0;
    t_playing = playing;
    t_ready = 0;
    t_calm = 0;
    t_shown = 0;
    t_passes = 0;
    t_marks = 0;
    t_jumps = t_resets = 0;
    t_rumble_held = t_ds_open = t_smooth_open = t_rewalk_owed = 0;
    t_ds_label = 0;
    tnet.tick = tnet.waits = tnet.wait_calls = 0;
    tnet.final = tnet.own = tnet.delay;
    memset(tnet.hint, 0, sizeof tnet.hint);
    t_smooth_live = t_live_ends = t_rewalks = 0;
    lbl_00BCDF8C = 0;
}

static void t_run(int playing)
{
    t_start_game(playing);
    if (setjmp(t_top) == 2)
        return; /* t_end_frame gave up */
    gdl_rollback_top_set = 1; /* gdl_rollback_set_top, at the main loop's top */
    while (toy_clock < t_end || gdl_frame_replaying) {
        if (++t_passes > t_end * 40u) {
            bad("the game doesn't get on", t_passes, 0);
            break;
        }
        t_pass();
    }
}

/* Every frame that ran on its real pads by the end ended up as in the
 * reference, and what the game did outside its state (saves, loads) too. */
static void t_compare(uint32_t from)
{
    uint32_t to = !t_active() || known + 1 >= t_end ? t_end : (uint32_t)known + 1;

    if (to + 60 < t_end)
        bad("the pads known stop short", to, t_end);
    for (uint32_t f = from; f <= to; f++)
        if (t_hash[f] != t_ref_hash[f]) {
            bad("a frame ended up another game than with every pad known", f, to);
            break;
        }
    for (int i = 0; from <= 1; i++) {
        /* Not those of the last frames, whose pads aren't all known. */
        const Side *a = i < t_nside[0] && t_side[0][i].frame < to ? &t_side[0][i] : NULL;
        const Side *b = i < t_nside[1] && t_side[1][i].frame < to ? &t_side[1][i] : NULL;
        if (!a && !b)
            break;
        if (!a || !b || a->frame != b->frame || a->kind != b->kind || a->hash != b->hash) {
            bad("a load or a save on pads that weren't real", b ? b->frame : 0, a ? a->frame : 0);
            break;
        }
    }
}

/* The reference, then the same with rollback; `settle` 0 when the case
 * compares for itself. */
static int t_play(int settle)
{
    t_run(0);
    t_run(1);
    if (settle)
        t_compare(1);
    if (t_active() && t_smooth_live != t_live_ends)
        bad("the slides wear down once for each frame shown", t_smooth_live, t_live_ends);
    if (t_resets != t_jumps)
        bad("a jump to the main loop's top leaves the frame's wait running", (unsigned)t_resets, (unsigned)t_jumps);
    if (gdl_frame_replaying || gdl_netstate_skip_draw_now || t_rumble_held || t_ds_open)
        bad("a replay never ended", 0, 0);
    return t_bad == 0;
}

static void t_net_session(int local, uint32_t window_, uint32_t lat, uint32_t jit)
{
    tnet.on = tnet.active = 1;
    tnet.local = t_local = local;
    tnet.delay = 2;
    tnet.lat = lat;
    tnet.jit = jit;
    tnet.final = tnet.own = tnet.delay;
    gdl_net_rollback_window = (int)window_;
    t_window = window_;
}

static void t_leave(int p, uint32_t from, uint32_t to)
{
    for (uint32_t f = from; f < to && f < T_MAX + 64; f++)
        t_in[p][f] = 0;
}

/* Cases ----------------------------------------------------------------------- */

/* GDL_ROLLBACK_SIM: remote pads a few frames late, with and without jitter,
 * at several windows, on whole-copy slots and on the dirty-page model. */
static void case_sim(void)
{
    static const struct {
        const char *name, *sim, *window;
        int pages;
    } c[] = {
        {"sim 1", "1", NULL, 0},           {"sim 2 pages", "2", NULL, 1},   {"sim 3:1 pages", "3:1", NULL, 1},
        {"sim 4:2", "4:2", NULL, 0},       {"sim 6:3 window 3", "6:3", "3", 1}, {"sim 8 window 2", "8", "2", 0},
        {"sim 8:4 window 6", "8:4", "6", 1}, {"sim 1:0 window 1", "1:0", "1", 0}, {"sim 5 window 40", "5", "40", 1},
        {"sim 7:1 window 4", "7:1", "4", 0},
    };
    int again = 0;

    for (int i = 0; i < (int)(sizeof c / sizeof c[0]); i++) {
        const char *colon = strchr(c[i].sim, ':');
        uint32_t late = (uint32_t)atoi(c[i].sim) + (colon ? (uint32_t)atoi(colon + 1) : 0);
        t_new(c[i].name, 1000u + (uint32_t)i, 2500);
        t_set("GDL_ROLLBACK_SIM", c[i].sim);
        if (c[i].window)
            t_set("GDL_ROLLBACK_WINDOW", c[i].window);
        t_window = c[i].window ? (uint32_t)atoi(c[i].window) : 4;
        if (t_window > GDL_NET_RING - 2)
            t_window = GDL_NET_RING - 2; /* no more slots than that to go back to */
        t_pages = c[i].pages;
        t_delay = 0;
        CHECK(t_play(1));
        CHECK(rollbacks > 200);
        CHECK(lost == 0 && refused == 0 && gone == 0);
        /* The prediction reaches as far as the pads are late, no further
         * than the window: past it a frame waits. */
        CHECK_EQ(t_ahead, late < t_window ? late : t_window);
        CHECK((stalls > 0) == (late > t_window));
        again += (int)rechecked;
        CHECK(!t_heard("can't go back before frame"));
    }
    /* A page first written in a replay (docs/rollback.md, "Saving"). */
    CHECK(again > 0);
}

/* A player who leaves or joins is gone, or there, from the frame the pads
 * say so, on every replay; port 0 can be the one gone (a host migration). */
static void case_presence(void)
{
    t_new("sim presence, port 0 remote", 77, 2400);
    t_leave(0, 700, 1100);
    t_leave(2, 900, T_MAX + 64);
    t_leave(3, 0, 400);
    t_set("GDL_ROLLBACK_SIM", "3:1");
    t_set("GDL_ROLLBACK_SIM_LOCAL", "1");
    t_local = 1;
    CHECK(t_play(1));
    CHECK(presence_mispredicts > 0);
    CHECK(lost == 0);
    t_new("sim presence, pages", 78, 1800);
    t_leave(1, 500, 900);
    t_leave(3, 1200, T_MAX + 64);
    t_set("GDL_ROLLBACK_SIM", "2");
    t_set("GDL_ROLLBACK_SIM_LOCAL", "9"); /* no such port: 0 */
    t_pages = 1;
    CHECK(t_play(1));
    CHECK(presence_mispredicts > 0);
    CHECK(lost == 0);
}

/* A netplay session: the merged pads late, in bursts and past the window,
 * the joiners' own pads straight (the mesh) and wrong for a dropped player,
 * players leaving and joining, a window of 2 with a Switch in it. */
static void case_net(void)
{
    t_new("a joiner, late pads, the mesh", 201, 2500);
    t_net_session(2, 4, 3, 2);
    tnet.hints = 1;
    t_leave(1, 800, T_MAX + 64); /* dropped by the host; its pads still come straight for a while */
    t_leave(3, 0, 600);          /* joins mid-game */
    CHECK(t_play(1));
    CHECK(rollbacks > 100 && lost == 0 && gone == 0);
    CHECK(presence_mispredicts > 0);
    CHECK(ck_taken > 10);

    t_new("a joiner, pads in bursts, the host gone", 202, 2500);
    t_net_session(1, 4, 2, 1);
    tnet.burst = 60;
    tnet.burst_len = 14;
    t_leave(0, 1300, T_MAX + 64); /* port 0 leaves after a host migration */
    CHECK(t_play(1));
    CHECK(rollbacks > 100 && lost == 0 && gone == 0);
    CHECK(tnet.waits > 100); /* a burst longer than the window makes frames wait */
    CHECK_EQ(t_ahead, 4);

    t_new("the host, a window of 2", 203, 2500);
    t_net_session(0, 2, 1, 3);
    t_leave(3, 900, 1500);
    CHECK(t_play(1));
    CHECK(rollbacks > 100 && lost == 0 && gone == 0);
    CHECK_EQ(t_ahead, 2);

    /* With everything it can say in the log. */
    t_new("a joiner, dirty pages", 204, 2500);
    t_net_session(3, 4, 2, 2);
    tnet.hints = 1;
    t_pages = 1;
    t_set("GDL_ROLLBACK_LOG", "1");
    t_set("GDL_ROLLBACK_PADLOG", "1");
    CHECK(t_play(1));
    CHECK(rollbacks > 100 && lost == 0 && gone == 0);
}

/* A load, a save or a file's reads that only the real pads lead to are
 * first come to within a replay, whose later frames may still have predicted
 * pads. No go-back can cross them afterwards, so they must wait for those
 * pads as they would in a frame shown: a console that didn't was left with
 * another game than the others ("can't go back before frame"). */
static void case_in_replay(void)
{
    for (uint32_t i = 0; i < 6; i++) {
        t_new("a load or a file within a replay", 2001 + i, 1500);
        if (i % 3 == 2) {
            t_net_session(1, 4, 2, 1);
            tnet.burst = 60;
            tnet.burst_len = 14;
            t_leave(0, 700, T_MAX + 64);
        } else {
            t_net_session(3 - (int)(i % 3), 4, 2 + i % 3, 2);
            tnet.hints = 1;
            t_pages = i % 3 == 0; /* a load writes pages for the first time too */
        }
        t_delay = 0;
        CHECK(t_play(1));
        CHECK(lost == 0 && refused == 0);
        CHECK(t_in_replay > 0);
    }
}

/* A console that has rollback off plays in lockstep: nothing predicted or
 * saved, and rollback.c changes no pad. */
static void case_lockstep(void)
{
    t_new("a session with a window of 0", 301, 900);
    t_net_session(1, 0, 3, 1);
    CHECK(t_play(1));
    CHECK(rollbacks == 0 && t_restores == 0);
    CHECK(t_slot[0].valid == 0 && t_slot[7].valid == 0);

    t_new("GDL_ROLLBACK=0", 302, 900);
    t_net_session(1, 4, 3, 1);
    t_set("GDL_ROLLBACK", "0");
    gdl_rollback_init(); /* entry.c's, before a session's lobby */
    CHECK_EQ(on, 0);
    CHECK(t_play(1));
    CHECK(rollbacks == 0 && t_restores == 0 && gdl_pad_rollback_hook == NULL);
}

/* Remote pads that don't change round frame s: a state spoiled there stays
 * spoiled (a go-back across it would put it right by itself). */
static void t_quiet(uint32_t s)
{
    for (int p = 0; p < T_PORTS; p++)
        for (uint32_t f = s - 12; f <= s + 6; f++)
            t_script[p][f] = t_script[p][s - 12];
}

/* A desync: this console's game spoiled at 1000 (GDL_NET_SPOIL); the host
 * asks it to resync from frame 990, the last hash that matched. */
static void t_desync(const char *name, uint32_t seed, uint32_t ask_at)
{
    t_new(name, seed, 1500);
    t_net_session(1, 4, 3, 1);
    t_events = 0;
    t_quiet(1000);
    t_set("GDL_NET_SPOIL", "1000");
    t_ask_at = ask_at;
    t_ask_from = 990;
}

static void case_resync(void)
{
    /* Back to the newest checkpoint that counts by then, the frames since
     * run again on the final pads: every frame is right again. */
    t_desync("resync", 401, 1040);
    CHECK(t_play(1));
    CHECK(t_resync_calls == 1 && t_resync_ok && t_reopens == 1);
    CHECK_EQ(resyncs, 1);
    CHECK(t_restored_ck > 800 && t_restored_ck <= 990);

    /* The same with no file open: the restore meets no barrier. */
    t_desync("resync, no file open", 402, 1052);
    t_files_open = 0;
    CHECK(t_play(1));
    CHECK(t_resync_calls == 1 && t_resync_ok && t_reopens == 1);
    CHECK_EQ(resyncs, 1);

    /* A load since the last hash that matched: refused, and said so; the
     * game carries on (the host then copies its own game in). */
    t_desync("resync across a load", 403, 1040);
    t_load_at = 1020;
    t_run(0);
    t_run(1);
    CHECK(t_bad == 0);
    CHECK(t_resync_calls == 1 && !t_resync_ok && t_reopens == 0);
    CHECK_EQ(resync_fails, 1);
    CHECK(t_heard("can't be restored (a load since)"));
    CHECK(toy_clock >= 1500 && t_hash[1500] != t_ref_hash[1500]);

    /* A checkpoint more than 200 frames back, with no pads left for them. */
    t_desync("resync after a long message box", 404, 1010);
    t_box_at = 1008;
    t_box_len = 260;
    t_run(0);
    t_run(1);
    CHECK(t_bad == 0);
    CHECK(t_resync_calls == 1 && !t_resync_ok && t_reopens == 0);
    CHECK(t_heard("is too old to replay from"));

    /* GDL_ROLLBACK_CK=0 keeps no checkpoints. */
    t_desync("resync without checkpoints", 405, 1040);
    t_set("GDL_ROLLBACK_CK", "0");
    t_run(0);
    t_run(1);
    CHECK(t_bad == 0);
    CHECK(t_resync_calls == 1 && !t_resync_ok && ck_taken == 0);
}

/* The live copy: the host's game put in at a settled frame end; what was
 * kept of the old game goes, and nothing goes back to it. */
static void case_copy(void)
{
    t_desync("the host's game copied in", 501, 0);
    t_copy_at = 1100;
    t_run(0);
    t_run(1);
    CHECK_EQ(t_copy_calls, 1);
    CHECK(t_copy_settled && copies == 1 && t_copied == 1100 && t_reopens == 1);
    t_compare(1100);
    CHECK(t_bad == 0);
    CHECK(rollbacks > 20 && lost == 0);

    /* The pads never come: the copy is told it isn't settled, after 6
     * waits of 5 s at most, instead of waiting for good. */
    t_desync("a copy without its pads", 502, 0);
    t_copy_at = 1100;
    t_run(0);
    tnet.wait_fails = 1;
    t_run(1);
    CHECK_EQ(t_copy_calls, 1);
    CHECK(!t_copy_settled && copies == 0 && t_reopens == 0);
    CHECK(tnet.wait_calls <= 6);
    CHECK(t_bad == 0);
}

/* A go-back whose slot is gone goes further back for the same result; one
 * with no slot left says so and plays on. */
static void case_slots(void)
{
    t_new("a slot gone", 601, 2000);
    t_set("GDL_ROLLBACK_SIM", "3:1");
    t_events = 0;
    t_drop_one = 4;
    CHECK(t_play(1));
    CHECK(further > 0 && gone > 0 && lost == 0);

    /* A frame with no slot of its own (a message box's), whose place in the
     * ring still holds a frame from a turn before: passed over. */
    t_new("a slot from a turn before", 603, 400);
    t_set("GDL_ROLLBACK_SIM", "1");
    t_events = 0;
    CHECK(t_play(1));
    CHECK_EQ(toy_clock, 400);
    t_slot[395 % (GDL_NET_RING - 1)].frame -= GDL_NET_RING - 1;
    pending = 396;
    CHECK(go_back(400, 400) == 1);
    CHECK_EQ(toy_clock, 394);

    t_new("every slot gone", 602, 2000);
    t_set("GDL_ROLLBACK_SIM", "3:1");
    t_events = 0;
    t_drop_all = 1500;
    t_run(0);
    t_run(1);
    /* Once, and again for the frames it takes until there are slots as old
     * as the pads are late. */
    CHECK(lost >= 1 && lost <= 5);
    CHECK(t_lost_frame > 1500);
    CHECK(t_heard("can't go back before frame"));
    CHECK(toy_clock >= 2000);
    for (uint32_t f = 1; f < t_lost_frame; f++)
        if (t_hash[f] != t_ref_hash[f]) {
            CHECK_EQ(f, t_lost_frame);
            break;
        }
}

/* A page first written in a replay sends it back again, at most twice, even
 * when every replay finds one: it ends. */
static void case_again(void)
{
    t_new("a page written in every replay", 701, 1500);
    t_set("GDL_ROLLBACK_SIM", "3:1");
    t_events = 0; /* a go-back at a barrier needs no second run */
    t_drop_replays = 1;
    CHECK(t_play(1));
    CHECK(rechecked > 0 && lost == 0);
    CHECK_EQ(rechecked, 2 * (rollbacks - rechecked));
}

int main(void)
{
    case_sim();
    case_presence();
    case_net();
    case_in_replay();
    case_lockstep();
    case_resync();
    case_copy();
    case_slots();
    case_again();
    return check_result("rollback");
}
