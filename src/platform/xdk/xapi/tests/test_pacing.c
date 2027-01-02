/* pacing: the frame clock's state machine (timer.c) over seconds of play.
 *
 * The game's own loop runs here on a clock the test moves: its work, its
 * wait for 34 ticks of GetTickCount (MBEndFrame, as src/game/patches.txt
 * has it), its draws and its swap, against a display with vblanks of its
 * own. What is checked is what a player sees: how long the frames are, when
 * each picture is on the screen, and what a slow frame, a freeze, a late
 * sleep or a count about to wrap does to them (docs/frame-pacing.md).
 *
 * Built twice: as this host's timer.c, and with GDL_TEST_SWITCH as the
 * Switch's, whose swaps return at once (SWAP_NO_VBLANK). */
#include "gdl_net.h"
#include "gdl_platform.h"
#include "xdk/xapi.h"

#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "check.h"

/* Setup's last field is left out where it is 0. */
#if defined(__GNUC__)
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#endif

/* After every header, so only timer.c's own choices change. */
#ifdef GDL_TEST_SWITCH
#define __SWITCH__ 1
#endif
#include "../timer.c"

/* ---- The world ---- */

#define MAX_FRAMES 2048
#define MAX_PICTURES 4096
#define SPIN_STEP_US 20u   /* one turn of the game's wait */
#define SPIN_MOST 1000000u /* turns before the wait counts as hung: 20 s */
#define NOT_WRAPPING 5000000u

/* How a swap ends. */
enum {
    SWAP_FREE,   /* vsync off: at once, and its picture is on the screen */
    SWAP_WAITS,  /* once no more than `depth` pictures wait for their vblanks (a PC, the Switch) */
    SWAP_THREAD, /* on the render thread, which waits for the vblank (Android, a Mac) */
    SWAP_GPU     /* there too, and it doesn't wait: the screen has the picture once the GPU is done (the Switch) */
};

typedef struct Setup {
    const char *name;
    int interpolate;
    unsigned hz, vblanks; /* the display under vsync, and a frame's vblanks; 0: vsync off */
    int swap;
    unsigned depth;       /* SWAP_WAITS: the pictures the driver queues ahead */
    int known;            /* the display's vblanks are known to the clock (a Mac, the Switch) */
    int sleeps;           /* GDL_FRAME_SLEEP */
    unsigned first_us;    /* the game's first look at the count, from the frame's start */
    unsigned logic_us;    /* its work before the wait */
    unsigned draw_us;     /* and after it, up to the swap */
    unsigned gl_us;       /* SWAP_THREAD: the thread's work on a frame before its swap */
    unsigned gpu_us;      /* SWAP_GPU: the GPU's, from half way through the thread's */
} Setup;

typedef struct Picture {
    uint64_t frame;
    uint64_t asked, sent, shown; /* the clock asked for it, its swap began, the screen has it */
    char kind;                   /* 'e' a frame end's, 'm' the held one */
} Picture;

GdlConfig gdl_config;

static Setup S;
static struct {
    uint64_t now, frame;
    uint64_t phase;               /* the first vblank */
    uint64_t late_us;             /* how late a sleep wakes */
    uint64_t read_us;             /* and how long a look at the clock takes */
    uint64_t slept_us, sleeps, longest_us;
    uint64_t end[MAX_FRAMES];     /* when each frame ended, */
    DWORD ticks[MAX_FRAMES];      /* the ticks it counted, */
    uint64_t skip_at[MAX_FRAMES]; /* and the time skipped by then */
    int frames;
    Picture pic[MAX_PICTURES];
    int npic, since;              /* since: the first since the clock was skipped */
    uint64_t next_vblank;         /* the first one still free */
    uint64_t thread_free;         /* when the render thread is done with all it has, */
    uint64_t thread_end;          /* and with the last frame end */
    uint64_t sent_at, sent_frame; /* a frame end's picture still to go out there */
    int sending;
    uint64_t rt_waited;           /* the game's waits for it at a frame end */
    uint64_t gpu_free, gpu_last;  /* SWAP_GPU: when the GPU is done with all it has, and with the last frame end's */
    unsigned probes;              /* the thread's waits to see if there is room */
    uint64_t window_waited;       /* and for a picture to draw in: not work */
    DWORD last_frame, pulse;      /* MBEndFrame's LastFrame, pbFrameTime */
    unsigned back;                /* times the count went back */
    int hung;
    int net;
    uint64_t polled, skipped;     /* the freeze check's (platform.c), on the Switch */
    int freeze_check;
    int holds, held, made;        /* holding: a frame end makes a picture in between only once the held one is out */
} W;

static uint64_t vblank_at(uint64_t k)
{
    return W.phase + k * 1000000u / S.hz;
}

/* The first vblank after t. */
static uint64_t vblank_after(uint64_t t)
{
    uint64_t k = t < W.phase ? 0 : (t - W.phase) * S.hz / 1000000u;

    while (vblank_at(k) <= t)
        k++;
    return k;
}

static uint64_t period_us(void)
{
    return S.hz ? 1000000u * (uint64_t)S.vblanks / S.hz : 0;
}

/* Time goes by; the render thread sends its picture on the way. */
static void spend(uint64_t us)
{
    uint64_t to = W.now + us;

    if (W.sending && W.sent_at <= to) {
        W.sending = 0;
        W.now = W.sent_at > W.now ? W.sent_at : W.now;
        gdl_timer_picture_sent(W.sent_frame);
    }
    W.now = to;
}

uint64_t gdl_clock_us(void)
{
    if (gdl_config.fixed_clock)
        return gdl_clock_frame_start_us(W.frame);
    if (W.read_us)
        spend(W.read_us);
    return W.now;
}

uint64_t gdl_clock_frame(void)
{
    return W.frame;
}

/* The fixed clock at netplay's step, the game's own frame. */
uint64_t gdl_clock_frame_start_us(uint64_t frame)
{
    return frame * 34000u;
}

uint64_t gdl_clock_vsync_us(void)
{
    return period_us();
}

/* A Mac's display link gives it; the Switch's doesn't. */
uint64_t gdl_clock_vblank_interval_us(void)
{
    return S.known && !SWAP_NO_VBLANK ? 1000000u / S.hz : 0;
}

int gdl_clock_last_vblank_us(uint64_t *us)
{
    if (!S.known)
        return 0;
    *us = vblank_at(vblank_after(W.now) - 1);
    return 1;
}

void gdl_sleep_us(uint64_t us)
{
    W.sleeps++;
    W.slept_us += us;
    W.longest_us = us > W.longest_us ? us : W.longest_us;
    spend(us + W.late_us);
}

uint64_t gdl_rt_frame_wait_us(void)
{
    return W.rt_waited;
}

int gdl_rt_engaged(void)
{
    return S.swap == SWAP_THREAD || S.swap == SWAP_GPU;
}

/* The Switch's swap on the render thread: a window of three pictures, each
 * on the screen at the first free vblank once the GPU is done with it. The
 * thread waits for the GPU at a frame end (platform.c): for this frame, or
 * while frames keep coming late for the one before. */
static void swap_gpu(Picture *p, char kind)
{
    uint64_t at = W.thread_free > W.now ? W.thread_free : W.now, probe_us = 0, drawn = 0, k;

    if (kind == 'e') {
        /* The thread draws along with the game, and half its work, the
         * picture in between, comes once the frame is whole. */
        uint64_t from = W.now - S.draw_us > W.thread_free ? W.now - S.draw_us : W.thread_free;
        uint64_t half = from + S.gl_us / 2, gpu;
        int whole = !W.holds || W.made;
        at = (half > W.now ? half : W.now) + (whole ? S.gl_us / 2 : 0);
        gpu = (W.gpu_free > half ? W.gpu_free : half) + (whole ? S.gpu_us : S.gpu_us / 2);
        W.gpu_free = gpu > at ? gpu : at;
        drawn = at;
        if (gdl_vsync_behind())
            probe_us = gdl_vsync_probe_us(gdl_vsync_behind(), S.gl_us);
        gpu = gdl_vsync_behind() ? W.gpu_last : gdl_vsync_lead_us() ? W.gpu_free : 0;
        W.gpu_last = W.gpu_free;
        at = gpu > at ? gpu : at;
    } else {
        W.gpu_free = (W.gpu_free > at ? W.gpu_free : at) + 300u;
    }
    /* A picture to draw in: the third last is off the screen. */
    if (W.npic - 1 - W.since >= 2 && W.pic[W.npic - 3].shown > at)
        W.window_waited += W.pic[W.npic - 3].shown - at, at = W.pic[W.npic - 3].shown;
    p->sent = at;
    k = vblank_after(W.gpu_free > at ? W.gpu_free : at);
    if (k < W.next_vblank)
        k = W.next_vblank;
    W.next_vblank = k + (S.interpolate ? S.vblanks / 2 : S.vblanks);
    p->shown = vblank_at(k);
    if (probe_us) {
        /* The scene may have room to wait for this frame's too. */
        uint64_t until = drawn + probe_us;
        gdl_vsync_probed(W.gpu_last <= until);
        W.probes++;
        until = W.gpu_last < until ? W.gpu_last : until;
        at = until > at ? until : at;
    }
    W.thread_free = at;
    if (kind == 'e') {
        W.thread_end = at;
        W.sending = 1;
        W.sent_at = p->sent;
        W.sent_frame = p->frame;
    }
}

int gdl_net_active(void)
{
    return W.net;
}

/* A swap begins: finds when its picture is on the screen, and leaves the
 * clock at the swap's end. */
static void swap(char kind, uint64_t frame)
{
    Picture *p = &W.pic[W.npic < MAX_PICTURES ? W.npic++ : MAX_PICTURES - 1];
    /* The swap interval: a frame's pictures share its vblanks
     * (gdl_platform_set_vsync). */
    unsigned interval = S.interpolate && S.vblanks > 1 ? S.vblanks / 2 : S.vblanks;
    uint64_t k;

    if (kind == 'e')
        W.held = W.made = !W.held && !gdl_vsync_single(); /* gl_d3d.c's present_body */
    p->kind = kind;
    p->frame = frame;
    p->asked = p->sent = p->shown = W.now;
    if (S.swap == SWAP_GPU) {
        swap_gpu(p, kind);
        return;
    }
    if (S.swap == SWAP_THREAD) {
        /* In order, each after the one before and its own GL work. */
        p->sent = (W.thread_free > W.now ? W.thread_free : W.now) + (kind == 'e' ? S.gl_us : 0);
        p->shown = p->sent;
        if (kind == 'e') {
            W.sending = 1;
            W.sent_at = p->sent;
            W.sent_frame = frame;
        }
    }
    if (S.hz) {
        k = vblank_after(p->sent);
        if (k < W.next_vblank)
            k = W.next_vblank;
        W.next_vblank = k + interval;
        p->shown = vblank_at(k);
    }
    if (S.swap == SWAP_THREAD) {
        W.thread_free = p->shown;
        if (kind == 'e')
            W.thread_end = p->shown;
    } else if (S.swap != SWAP_FREE && W.npic - W.since > (int)S.depth) {
        uint64_t until = W.pic[W.npic - 1 - (int)S.depth].shown + 50u;
        if (until > W.now)
            spend(until - W.now);
    }
}

void gdl_platform_mid_frame(void)
{
    /* The frame that ended last, held since. */
    if (W.holds && !W.held)
        return;
    W.held = 0;
    swap('m', W.frame - 1);
}

/* ---- The game ---- */

/* The start of a run, timer.c's state as the program starts with it. */
static void fresh(const Setup *s)
{
    S = *s;
    memset(&W, 0, sizeof(W));
    memset(&gdl_config, 0, sizeof(gdl_config));
    gdl_config.interpolate = s->interpolate;
    W.now = NOT_WRAPPING;
    W.phase = 1234u;
    memset(timers, 0, sizeof(timers));
    next_id = 1;
    mid_wait = 0;
    mid_tick = 0;
    mid_end_us = mid_end_frame = sent_us = 0;
    sent_frame = UINT64_MAX;
    vsync_game_us = vsync_start_us = 0;
    vsync_lead_us = VSYNC_LEAD_US;
    tail_us = mid_due_us = deadline_us = wait_end_us = wait_end_rt_us = 0;
    vblank_paced = 0;
    behind = 0;
    new_scene = 0;
    single = playing = 0;
    slow_end_us = 0;
#if SWAP_NO_VBLANK
    memset(&slow, 0, sizeof(slow));
    late_frames = 0;
    scene_starts = 0;
#endif
    held_late = 0;
    spin_us = spin_last_us = 0;
    sleep_env = s->sleeps;
    wait_armed = wait_known = 0;
    sleep_worst_us = SLEEP_START_US;
    sleep_margin_us = SLEEP_START_US + SLEEP_PAD_US;
    sleep_count = sleep_total_us = 0;
    tick_last_frame = (uint64_t)-1;
    tick_last_ms = 0;
    waits_env = 0;
    wait_spin = 0;
    hold_depth = 0;
}

/* pbPulseTime. */
static void pulse(void)
{
    DWORD t = GetTickCount();

    if ((int32_t)(t - W.pulse) < 0)
        W.back++;
    W.pulse = t;
}

static void frame_end(void)
{
    if (gdl_rt_engaged()) {
        /* One frame in flight: the thread is done with the last one first
         * (rt.c's gdl_rt_frame). */
        if (W.thread_end > W.now) {
            W.rt_waited += W.thread_end - W.now;
            spend(W.thread_end - W.now);
        }
    } else {
        gdl_timer_picture_sent(W.frame);
    }
    swap('e', W.frame);
    gdl_timer_frame();
    W.frame++;
    /* The Switch's check_freeze (platform.c), at the poll: over a second
     * since the last one is a freeze, and the clock skips all but a frame
     * of it. The display goes on in its own time. */
    if (W.freeze_check && W.polled && W.now - W.polled > 1000000u) {
        uint64_t us = W.now - W.polled - 1000000u / GDL_FRAME_RATE;
        W.now -= us;
        W.skipped += us;
        W.sent_at -= W.sending ? us : 0;
        W.next_vblank = 0;
        W.thread_free = W.thread_end = W.gpu_free = W.gpu_last = 0;
        W.since = W.npic;
        gdl_timer_clock_skipped(us);
    }
    W.polled = W.now;
    if (W.frames < MAX_FRAMES) {
        W.end[W.frames] = W.now;
        W.skip_at[W.frames++] = W.skipped;
    }
}

/* A frame of the main loop, extra_us of it more work than usual. */
static void play(uint64_t extra_us)
{
    uint32_t spins = 0;
    DWORD start = W.last_frame;

    spend(S.first_us);
    pulse();
    spend(S.logic_us + extra_us);
    /* MBEndFrame. */
    gdl_timer_frame_wait(W.last_frame + 34);
    while (W.pulse - W.last_frame < 34 && !W.hung) {
        pulse();
        spend(SPIN_STEP_US);
        W.hung = ++spins > SPIN_MOST;
    }
    W.last_frame = W.pulse;
    spend(S.draw_us);
    if (W.frames < MAX_FRAMES)
        W.ticks[W.frames] = W.last_frame - start;
    frame_end();
}

static void play_frames(int n)
{
    while (n--)
        play(0);
}

/* A run that is already playing steadily: the count starts at the first
 * frame end, and the game's first wait after it. */
#define SETTLED 40

static void settled(const Setup *s)
{
    fresh(s);
    play_frames(SETTLED);
    W.back = 0;
}

/* The same with the count so many ticks short of its 32-bit wrap. */
static void settled_near_wrap(const Setup *s, uint32_t ticks)
{
    fresh(s);
    W.now = ((uint64_t)UINT32_MAX + 1 - ticks) * 1000u;
    W.next_vblank = 0;
    if (s->hz) {
        vsync_start_us = W.now;
        vsync_game_us = W.now;
    }
    W.last_frame = W.pulse = GetTickCount();
}

/* ---- What a player sees ---- */

/* How far a frame end may be from its time: turns of the wait. The
 * pictures' vblanks are exact. */
#define WOBBLE_US 150u

static const char *failing; /* the setup a check is on, for the message */

#define SEEN(cond)                                                                                     \
    do {                                                                                               \
        if (!(cond)) {                                                                                 \
            fprintf(stderr, "%s:%d: %s: not so: %s\n", __FILE__, __LINE__, failing, #cond);            \
            check_failures++;                                                                          \
        }                                                                                              \
    } while (0)

/* From this frame on, but for the last one (its held picture goes out in the
 * frame after it), play is steady: each frame counts the game's 34 ticks,
 * lasts the display's period (the game's own 34 ms with vsync off) and shows
 * its pictures once, in order and evenly spaced. */
static void steady(int from)
{
    int to = W.frames - 1;
    uint64_t period = S.hz ? period_us() : 34000u, whole = W.end[to - 1] - W.end[from - 1], due;
    unsigned off = 0, uneven = 0, wrong = 0;
    int i, n = 0, count = to - from;
    /* Half a frame's vblanks, and the other half. */
    uint64_t least = 16900, most = 17200;

    SEEN(!W.hung);
    SEEN(W.back == 0);
    for (i = from; i < to; i++) {
        uint64_t len = W.end[i] - W.end[i - 1];
        off += W.ticks[i] != 34;
        uneven += len + WOBBLE_US < period || len > period + WOBBLE_US;
    }
    SEEN(off == 0);
    SEEN(uneven == 0);
    /* No drift against the display: within a frame's wobble, and the
     * microsecond a frame the period is rounded by, over the whole run. */
    due = S.hz ? (uint64_t)count * S.vblanks * 1000000u / S.hz : period * (uint64_t)count;
    SEEN(whole + WOBBLE_US + (unsigned)count > due && whole < due + WOBBLE_US + (unsigned)count);
    if (S.hz) {
        least = 1000000u * (uint64_t)(S.vblanks / 2) / S.hz - 1;
        most = 1000000u * (uint64_t)((S.vblanks + 1) / 2) / S.hz + 2;
    }
    if (!S.interpolate) {
        least = period - WOBBLE_US;
        most = period + WOBBLE_US;
    }
    for (i = 1; i < W.npic; i++) {
        const Picture *p = &W.pic[i], *q = p - 1;
        if (p->frame < (uint64_t)from || p->frame >= (uint64_t)to)
            continue;
        n++;
        /* The frame end's (the one in between), then the game's own. */
        wrong += S.interpolate ? p->kind == q->kind || p->frame != q->frame + (p->kind == 'e')
                               : p->kind != 'e' || p->frame != q->frame + 1;
        wrong += p->shown - q->shown < least || p->shown - q->shown > most;
    }
    SEEN(wrong == 0);
    SEEN(n == (S.interpolate ? 2 * count : count));
}

#ifndef GDL_TEST_SWITCH
/* The speed the docs give (docs/frame-pacing.md), in hundredths of a frame
 * a second. */
static void speed(unsigned fps100)
{
    uint64_t us = W.end[W.frames - 1] - W.end[SETTLED];
    unsigned got = (unsigned)(((uint64_t)(W.frames - 1 - SETTLED) * 100000000u + us / 2) / us);

    SEEN(got == fps100);
}

/* Steady play in every way a desktop or a phone shows it. */
static void steady_play(void)
{
    /* name, 60 fps, display, vblanks, swap, depth, known, sleeps, first
     * look, logic, draws, render thread; frames a second */
    static const struct {
        Setup s;
        unsigned fps100;
    } runs[] = {
        /* The game's own rate, 29.4, on any display. */
        {{"vsync off, spinning", 0, 0, 0, SWAP_FREE, 0, 0, 0, 0, 9000, 3000, 0}, 2941},
        {{"vsync off", 0, 0, 0, SWAP_FREE, 0, 0, 1, 0, 9000, 3000, 0}, 2941},
        /* The held picture is timed from its frame's end, not from the
         * game's first look at the count 12 ms in: it went out 29 ms after
         * the one before and 5 before the next (LU #6). */
        {{"vsync off, 60 fps, spinning", 1, 0, 0, SWAP_FREE, 0, 0, 0, 12000, 2000, 5000, 0}, 2941},
        {{"vsync off, 60 fps", 1, 0, 0, SWAP_FREE, 0, 0, 1, 12000, 2000, 5000, 0}, 2941},
        {{"vsync off, 60 fps, render thread", 1, 0, 0, SWAP_THREAD, 0, 0, 1, 12000, 2000, 5000, 4000}, 2941},
        /* The table in docs/frame-pacing.md, on a PC. */
        {{"60 Hz", 0, 60, 2, SWAP_WAITS, 1, 0, 1, 0, 9000, 2000, 0}, 3000},
        {{"90 Hz", 0, 90, 3, SWAP_WAITS, 1, 0, 1, 0, 9000, 2000, 0}, 3000},
        {{"120 Hz", 0, 120, 4, SWAP_WAITS, 1, 0, 1, 0, 9000, 2000, 0}, 3000},
        {{"144 Hz", 0, 144, 5, SWAP_WAITS, 1, 0, 1, 0, 9000, 2000, 0}, 2880},
        {{"240 Hz", 0, 240, 8, SWAP_WAITS, 1, 0, 1, 0, 9000, 2000, 0}, 3000},
        {{"60 Hz, 60 fps", 1, 60, 2, SWAP_WAITS, 1, 0, 1, 0, 9000, 2000, 0}, 3000},
        {{"90 Hz, 60 fps", 1, 90, 3, SWAP_WAITS, 1, 0, 1, 0, 9000, 2000, 0}, 3000},
        {{"120 Hz, 60 fps", 1, 120, 4, SWAP_WAITS, 1, 0, 1, 0, 9000, 2000, 0}, 3000},
        {{"144 Hz, 60 fps", 1, 144, 5, SWAP_WAITS, 1, 0, 1, 0, 9000, 2000, 0}, 2880},
        {{"240 Hz, 60 fps", 1, 240, 8, SWAP_WAITS, 1, 0, 1, 0, 9000, 2000, 0}, 3000},
        /* Nothing on the game's thread waits for the vblank: every frame
         * was the wait's lead short, 30.3 ms, and a picture was dropped
         * three times a second (LU #6). */
        {{"Android at 60 Hz, 30 fps", 0, 60, 2, SWAP_THREAD, 0, 0, 0, 0, 9000, 2000, 4000}, 3000},
        {{"Android at 60 Hz", 1, 60, 2, SWAP_THREAD, 0, 0, 0, 12000, 2000, 2000, 4000}, 3000},
        {{"Android at 120 Hz", 1, 120, 4, SWAP_THREAD, 0, 0, 0, 12000, 2000, 2000, 4000}, 3000},
        /* A Mac's swap ends just after the vblank that shows its picture.
         * With each frame started at the vblank after that one, as on the
         * Switch, frames were a refresh or two long, 50 ms at 120 Hz. */
        {{"a Mac at 60 Hz, 30 fps", 0, 60, 2, SWAP_WAITS, 0, 1, 1, 0, 9000, 1000, 0}, 3000},
        {{"a Mac at 120 Hz, 30 fps", 0, 120, 4, SWAP_WAITS, 0, 1, 1, 0, 9000, 1000, 0}, 3000},
        {{"a Mac at 120 Hz, 60 fps", 1, 120, 4, SWAP_WAITS, 0, 1, 0, 0, 5000, 1000, 0}, 3000},
    };

    for (size_t i = 0; i < sizeof(runs) / sizeof(runs[0]); i++) {
        failing = runs[i].s.name;
        settled(&runs[i].s);
        play_frames(300);
        steady(SETTLED);
        speed(runs[i].fps100);
        SEEN((W.sleeps > 0) == runs[i].s.sleeps);
    }
}

/* Where every swap waits for its own vblank on the game's thread (a driver
 * that queues none, a Mac without the render thread), the held picture's
 * does so in the middle of the game's wait. The wait still ends on time: a
 * sleep going by the count from before that swap ran over by as long as it
 * had waited, 43 to 75 ms frames. */
static void swaps_that_wait(void)
{
    static const Setup runs[] = {
        {"60 Hz, every swap waiting", 1, 60, 2, SWAP_WAITS, 0, 0, 1, 0, 9000, 2000, 0},
        {"90 Hz, every swap waiting", 1, 90, 3, SWAP_WAITS, 0, 0, 1, 0, 9000, 2000, 0},
        {"120 Hz, every swap waiting", 1, 120, 4, SWAP_WAITS, 0, 0, 1, 0, 9000, 2000, 0},
        {"144 Hz, every swap waiting", 1, 144, 5, SWAP_WAITS, 0, 0, 1, 0, 9000, 2000, 0},
        {"240 Hz, every swap waiting", 1, 240, 8, SWAP_WAITS, 0, 0, 1, 0, 9000, 2000, 0},
        {"a Mac at 60 Hz, no render thread", 1, 60, 2, SWAP_WAITS, 0, 1, 1, 0, 5000, 1000, 0},
        {"a Mac at 120 Hz, no render thread", 1, 120, 4, SWAP_WAITS, 0, 1, 1, 0, 5000, 1000, 0},
    };

    for (size_t i = 0; i < sizeof(runs) / sizeof(runs[0]); i++) {
        uint64_t whole, due;
        failing = runs[i].name;
        settled(&runs[i]);
        play_frames(300);
        whole = W.end[W.frames - 1] - W.end[SETTLED];
        due = (uint64_t)(W.frames - 1 - SETTLED) * period_us();
        SEEN(whole * 100 > due * 99 && whole * 100 < due * 101);
        SEEN(!W.hung && !W.back);
        /* With an even number of vblanks a frame and no word of when they
         * come, single frames are a vblank short or long and some held
         * pictures miss their turn, asleep or not. */
        if (S.known || S.vblanks % 2)
            steady(SETTLED);
    }
}

/* The clock goes on between two looks at it, so a tick can come between the
 * count the game's wait reads and the sleep's own look. The sleep then went
 * by one tick too many, past the last the frame has, and ran a period over
 * (tick_due_us). A host whose sleeps wake late spins longer and meets more
 * ticks that way. */
static void ticks_between_looks(void)
{
    static const Setup runs[] = {
        {"looks that take time, 60 Hz", 0, 60, 2, SWAP_WAITS, 1, 0, 1, 0, 9000, 2000, 0},
        {"looks that take time, 120 Hz", 0, 120, 4, SWAP_WAITS, 1, 0, 1, 0, 9000, 2000, 0},
        {"looks that take time, 144 Hz", 0, 144, 5, SWAP_WAITS, 1, 0, 1, 0, 9000, 2000, 0},
        {"looks that take time, 60 Hz, 60 fps", 1, 60, 2, SWAP_WAITS, 1, 0, 1, 0, 9000, 2000, 0},
        {"looks that take time, 120 Hz, 60 fps", 1, 120, 4, SWAP_WAITS, 1, 0, 1, 0, 9000, 2000, 0},
        {"looks that take time, 144 Hz, 60 fps", 1, 144, 5, SWAP_WAITS, 1, 0, 1, 0, 9000, 2000, 0},
        {"looks that take time, a Mac at 60 Hz", 0, 60, 2, SWAP_WAITS, 0, 1, 1, 0, 9000, 1000, 0},
        {"looks that take time, a Mac at 120 Hz", 0, 120, 4, SWAP_WAITS, 0, 1, 1, 0, 9000, 1000, 0},
        {"looks that take time, a Mac at 120 Hz, 60 fps", 1, 120, 4, SWAP_WAITS, 0, 1, 1, 0, 9000, 1000, 0},
        {"looks that take time, a Mac at 144 Hz", 0, 144, 5, SWAP_WAITS, 0, 1, 1, 0, 9000, 1000, 0},
    };

    for (size_t i = 0; i < sizeof(runs) / sizeof(runs[0]); i++) {
        uint64_t whole, due, longest = 0;
        uint32_t seed = 1;
        failing = runs[i].name;
        settled(&runs[i]);
        W.read_us = 1;
        for (int f = 0; f < 300; f++) {
            /* Work and lateness that change, so the ticks fall anywhere
             * between two looks. */
            seed = seed * 1103515245u + 12345u;
            W.late_us = (seed >> 16) % 5000u;
            play((seed >> 8) % 3000u);
        }
        whole = W.end[W.frames - 1] - W.end[SETTLED];
        due = (uint64_t)(W.frames - 1 - SETTLED) * period_us();
        for (int f = SETTLED + 3; f < W.frames; f++) {
            uint64_t len = W.end[f] - W.end[f - 1];
            longest = len > longest ? len : longest;
        }
        SEEN(whole * 1000 > due * 995 && whole * 1000 < due * 1005);
        SEEN(longest < period_us() + 1500u);
        SEEN(!W.hung && !W.back);
        if (check_failures || getenv("PACING_SAY"))
            fprintf(stderr, "%s: %.2f ms a frame, longest %.2f\n", failing,
                    (double)whole / 1000.0 / (W.frames - 1 - SETTLED), (double)longest / 1000.0);
    }
}

/* A held picture goes out half a frame after its frame's own picture went
 * to the screen: a render thread behind by its swaps' vblanks sent that
 * over half a frame after the frame end, and a held picture timed from the
 * frame end followed it 0.5 ms later (Android at 60 Hz). */
static void held_after_picture(void)
{
    static const Setup late = {"Android, its thread 12 ms behind", 1, 60, 2, SWAP_THREAD, 0, 0, 0,
                               0, 9000, 2000, 12000};
    unsigned early = 0, held = 0;

    failing = late.name;
    settled(&late);
    play_frames(100);
    for (int i = 1; i < W.npic; i++) {
        const Picture *p = &W.pic[i], *q = p - 1;
        if (p->kind != 'm')
            continue;
        held++;
        early += q->kind != 'e' || q->frame != p->frame || p->asked < q->sent + period_us() / 2;
    }
    SEEN(early == 0);
    SEEN(held >= SETTLED + 90);
    SEEN(!W.hung && !W.back);
}
#endif

/* The setups the hard cases run on, the settings each kind of device
 * starts with among them. */
static const Setup devices[] = {
#ifndef GDL_TEST_SWITCH
    {"vsync off", 0, 0, 0, SWAP_FREE, 0, 0, 1, 0, 9000, 3000, 0},
    {"vsync off, 60 fps", 1, 0, 0, SWAP_FREE, 0, 0, 1, 12000, 2000, 5000, 0},
    {"vsync off, 60 fps, render thread", 1, 0, 0, SWAP_THREAD, 0, 0, 1, 12000, 2000, 5000, 4000},
    {"60 Hz", 0, 60, 2, SWAP_WAITS, 1, 0, 1, 0, 9000, 2000, 0},
    {"60 Hz, 60 fps", 1, 60, 2, SWAP_WAITS, 1, 0, 1, 0, 9000, 2000, 0},
    {"144 Hz, 60 fps", 1, 144, 5, SWAP_WAITS, 1, 0, 1, 0, 9000, 2000, 0},
    {"Android at 60 Hz", 1, 60, 2, SWAP_THREAD, 0, 0, 0, 12000, 2000, 2000, 4000},
    /* Every frame started a refresh or two late, 50 ms frames at 120 Hz,
     * when a frame began at the vblank after its swap (vblank_frame). */
    {"a Mac at 60 Hz", 1, 60, 2, SWAP_THREAD, 0, 1, 1, 0, 5000, 1000, 1000},
    {"a Mac at 120 Hz", 1, 120, 4, SWAP_THREAD, 0, 1, 1, 0, 5000, 1000, 1000},
#else
    {"the Switch", 1, 60, 2, SWAP_WAITS, 2, 1, 0, 0, 6000, 10000, 0},
    {"the Switch at 30 fps", 0, 60, 2, SWAP_WAITS, 2, 1, 0, 0, 6000, 10000, 0},
    {"the Switch, a light scene", 1, 60, 2, SWAP_WAITS, 2, 1, 0, 0, 2000, 1500, 0},
    {"the Switch, its render thread", 1, 60, 2, SWAP_GPU, 0, 1, 0, 0, 6000, 5000, 14000, 9000},
#endif
};
#define NDEVICES (sizeof(devices) / sizeof(devices[0]))
#define EACH_DEVICE(i) for (size_t i = 0; i < NDEVICES && (failing = devices[i].name) != NULL; i++)

/* The frames a run may take to be steady again. */
#define RECOVERS 25

/* No race to catch up: the frames after a slow one, or a freeze, take their
 * time as usual. One may be short, up to a whole one, as it gets back in
 * step with the display. */
static void no_race(int after)
{
    uint64_t period = S.hz ? period_us() : 34000u;

    SEEN(W.end[after + 10] - W.end[after] + WOBBLE_US >= 9 * period);
    for (int i = after + 1; i <= after + 10; i++)
        SEEN(W.ticks[i] == 34);
}

/* One slow frame, from a hitch to a short load: play is steady again
 * within a moment. */
static void slow_frame(void)
{
    static const unsigned extra[] = {5000, 40000, 70000, 150000};

    EACH_DEVICE(d)
        for (size_t k = 0; k < sizeof(extra) / sizeof(extra[0]); k++) {
            settled(&devices[d]);
            play(extra[k]);
            play_frames(120);
            no_race(SETTLED);
            steady(SETTLED + RECOVERS);
        }
}

/* The window dragged on Windows, a debugger, a laptop lid: five seconds
 * gone, with nothing taking them out of the clock. */
static void frozen(void)
{
    EACH_DEVICE(d) {
        settled(&devices[d]);
        play(5000000);
        play_frames(120);
        no_race(SETTLED);
        steady(SETTLED + RECOVERS);
    }
}

/* The same found by the Switch's freeze check, which takes the time out of
 * the clock. The frame's times go back with it (gdl_timer_clock_skipped):
 * left where they were, the next wait ran to the old times, read as another
 * freeze, and so on, about a second a frame from the first load on. */
static void frozen_and_skipped(void)
{
    static const uint64_t gone[] = {1200000, 3000000, 3600000000u};

    EACH_DEVICE(d)
        for (size_t k = 0; k < sizeof(gone) / sizeof(gone[0]); k++) {
            uint64_t skipped, before;
            /* With vsync off the count is the clock itself; no device that
             * skips runs so. */
            if (!devices[d].hz)
                continue;
            settled(&devices[d]);
            W.freeze_check = 1;
            before = W.end[SETTLED - 1];
            play(gone[k]);
            skipped = W.skipped;
            /* One frame of it is left, and the count hasn't jumped. */
            SEEN(W.end[SETTLED] - before == 1000000u / GDL_FRAME_RATE);
            play_frames(120);
            SEEN(W.skipped == skipped);
            SEEN(W.end[SETTLED + 1] - W.end[SETTLED] < 100000u);
            SEEN(W.end[SETTLED + 120] - before < 121 * 36000u);
            SEEN(W.end[SETTLED + 120] - before > 119 * 33000u);
            for (int i = SETTLED + 2; i <= SETTLED + 120; i++)
                SEEN(W.ticks[i] == 34);
            SEEN(!W.hung && !W.back);
            /* The held pictures go on from the frame it froze in, whose own
             * may be too late behind a render thread. */
            if (S.interpolate) {
                int held = 0;
                for (int i = 0; i < W.npic; i++)
                    held += W.pic[i].kind == 'm' && W.pic[i].frame >= SETTLED && W.pic[i].frame < SETTLED + 20;
                SEEN(held == 20 || (held == 19 && S.swap == SWAP_THREAD));
            }
            steady(SETTLED + RECOVERS);
        }
}

/* The display's vblanks stop coming (a Mac's display link gone with its
 * screen): the frames go on in the game's own time to the period. */
static void vblanks_lost(void)
{
    EACH_DEVICE(d) {
        if (!devices[d].known)
            continue;
        settled(&devices[d]);
        S.known = 0;
        play_frames(120);
        steady(SETTLED + RECOVERS);
    }
}

/* The tick count wraps after 49.7 days, and a PC's session may start with
 * any count: the wait ends on time across it. */
static void count_wraps(void)
{
    EACH_DEVICE(d) {
        settled_near_wrap(&devices[d], 1000);
        play_frames(100);
        SEEN(!W.hung && !W.back);
        SEEN(W.pulse < 100 * 34); /* it did wrap, about a third of the way */
        steady(RECOVERS);
        settled_near_wrap(&devices[d], 1);
        play_frames(40);
        steady(RECOVERS);
    }
}

#ifndef GDL_TEST_SWITCH
/* Options > Graphics turns vsync on and off in the middle of play (not on
 * the Switch, whose vsync is always on). */
static void vsync_switched(void)
{
    static const Setup off = {"", 0, 0, 0, SWAP_FREE, 0, 0, 0, 0, 6000, 2000, 0};

    EACH_DEVICE(d)
        for (int on = 0; on < 2; on++) {
            Setup from = on ? off : devices[d], to = on ? devices[d] : off;
            /* The rest stays as the run started with it. */
            from.interpolate = to.interpolate = devices[d].interpolate;
            from.sleeps = to.sleeps = devices[d].sleeps;
            settled(&from);
            S = to;
            play_frames(120);
            W.back = 0;
            steady(SETTLED + RECOVERS);
        }
}

/* GDL_FRAME_SLEEP on a host whose sleeps wake late: the wait still ends on
 * its tick, as the margin follows the worst wake, and eases back after. */
static void late_sleeps(void)
{
    static const Setup plain = {"late sleeps", 0, 0, 0, SWAP_FREE, 0, 0, 1, 0, 9000, 3000, 0};
    static const Setup sixty = {"late sleeps, 60 fps", 1, 0, 0, SWAP_FREE, 0, 0, 1, 0, 6000, 3000, 0};
    static const unsigned late[] = {60, 700, 1900, 3600};
    uint64_t n, total, margin, worst;

    failing = plain.name;
    for (size_t i = 0; i < sizeof(late) / sizeof(late[0]); i++) {
        settled(&plain);
        W.late_us = late[i];
        play_frames(200);
        /* The first may be late, before the lateness is known. */
        steady(SETTLED + 2);
        /* Still asleep for most of what the frame has left, 22 ms. */
        SEEN(W.slept_us / W.sleeps > 22000u - 1000u - late[i] - 2 * SLEEP_PAD_US);
        /* With the held picture to show too, each half on time. */
        failing = sixty.name;
        settled(&sixty);
        W.late_us = late[i];
        play_frames(200);
        steady(SETTLED + 3);
        failing = plain.name;
    }
    /* A single late wake: that frame is late, none after it, and the margin
     * gives the time back 20 us a sleep. */
    settled(&plain);
    W.late_us = 3000;
    play(0);
    W.late_us = 0;
    gdl_timer_sleep_stats(&n, &total, &margin);
    worst = margin;
    SEEN(worst == 3000u + SLEEP_PAD_US);
    play_frames(100);
    gdl_timer_sleep_stats(&n, &total, &margin);
    SEEN(margin == worst - 100u * SLEEP_EASE_US);
    play_frames(200);
    gdl_timer_sleep_stats(&n, &total, &margin);
    SEEN(margin <= SLEEP_PAD_US + SLEEP_EASE_US);
    steady(SETTLED + 2);
    /* A host that hung for half a second doesn't leave the game spinning a
     * core for good: the margin has a most. */
    W.late_us = 500000;
    play(0);
    W.late_us = 0;
    play(0);
    gdl_timer_sleep_stats(&n, &total, &margin);
    SEEN(margin <= SLEEP_MARGIN_MAX_US);
    n = W.sleeps;
    play(0);
    SEEN(W.sleeps > n);
    /* GDL_FRAME_SLEEP=0 spins, as the game did. */
    settled(&plain);
    sleep_env = 0;
    n = W.sleeps;
    play_frames(50);
    SEEN(W.sleeps == n);
    steady(SETTLED);
    /* A wait far off (the game sets no such one) is slept in pieces, so the
     * game's thread is never gone for long. */
    settled(&plain);
    gdl_timer_frame_wait(W.pulse + 10000u);
    GetTickCount();
    SEEN(W.longest_us == SLEEP_LONGEST_US);
}
#endif

#ifdef GDL_TEST_SWITCH
/* The Switch's wait ends early enough for the slowest recent frame end plus
 * 3 ms, so every picture gets the vblank it is due at however heavy the
 * scene's draws, and the time goes back to the wait as the scene gets
 * lighter, 0.05 ms a frame (docs/switch.md). */
static void lead_follows_the_draws(void)
{
    static const unsigned draws[] = {4000, 10000, 16000};
    unsigned late;
    uint64_t lead;

    for (size_t i = 0; i < sizeof(draws) / sizeof(draws[0]); i++) {
        Setup s = devices[0];
        failing = "the Switch, heavier draws";
        s.logic_us = 3000;
        s.draw_us = draws[i];
        settled(&s);
        play(40000); /* a slow frame: the waits after it run to their end */
        play_frames(100);
        SEEN(gdl_vsync_lead_us() + 50u >= draws[i] + 3000u); /* a step of its easing */
        SEEN(gdl_vsync_lead_us() <= draws[i] + 3000u + 100u);
        steady(SETTLED + 5);
    }

    /* One frame's draws 8 ms longer: the next frames keep their time, and
     * the longer lead it asked for wears off. */
    failing = "the Switch, one heavy frame";
    settled(&devices[0]);
    play(40000);
    play_frames(20);
    S.draw_us += 8000;
    play(0);
    S.draw_us -= 8000;
    lead = gdl_vsync_lead_us();
    SEEN(lead >= devices[0].draw_us + 8000u + 3000u);
    play_frames(100);
    SEEN(gdl_vsync_lead_us() == lead - 100u * 50u);
    play_frames(100);
    SEEN(gdl_vsync_lead_us() <= devices[0].draw_us + 3000u + 100u);
    for (int i = SETTLED + 24; i < W.frames; i++)
        SEEN(W.end[i] - W.end[i - 1] > period_us() - 200u && W.end[i] - W.end[i - 1] < period_us() + 200u);

    /* Draws no wait can make room for: the lead has a most, so the count
     * still climbs its 34 ticks in what is left, and play is steady again
     * once they are over. */
    failing = "the Switch, a scene too heavy";
    settled(&devices[0]);
    play(40000);
    S.draw_us = 32000;
    play_frames(30);
    SEEN(gdl_vsync_lead_us() <= period_us() - MID_AFTER_US - VSYNC_MIN_RAMP_US);
    S.draw_us = devices[0].draw_us;
    play_frames(400);
    SEEN(!W.hung && !W.back);
    for (int i = W.frames - 100; i < W.frames; i++)
        SEEN(W.end[i] - W.end[i - 1] > period_us() - 200u && W.end[i] - W.end[i - 1] < period_us() + 200u);

    /* The held picture is asked for just after the vblank that shows the one
     * in between, which starts the frame: before it, the two swaps would
     * land on one vblank. The game looks at the count all along here. */
    {
        Setup s = devices[0];
        failing = "the Switch, the held picture's time";
        s.logic_us = 0;
        settled(&s);
        play_frames(50);
        for (int i = SETTLED * 2; i < W.npic; i++)
            if (W.pic[i].kind == 'm') {
                SEEN(W.pic[i].asked >= W.pic[i - 1].shown + MID_AFTER_US);
                SEEN(W.pic[i].asked <= W.pic[i - 1].shown + MID_AFTER_US + 2 * SPIN_STEP_US);
            }
        SEEN(gdl_vsync_shown_us(&late) > W.now && late == 0);
    }
}

/* Whatever slow frames a scene had, in the game's work or in its draws, no
 * frame after them starts a vblank early, and the lead is back to what the
 * draws need. A long lead ended the wait so soon that the draws were done
 * a whole vblank early, the next frame started at that one, and the lead,
 * with the game's wait for the render thread counted as the frame's own
 * work, stayed long: A1 ran 600 frames in 13 seconds instead of 20. */
static void never_too_fast(void)
{
    static const unsigned scenes[][4] = {/* logic, draws, render thread, GPU */
                                         {2000, 1500, 12000, 6000},  {2000, 6000, 14000, 9000},
                                         {6000, 5000, 14000, 9000},  {3000, 8000, 18000, 10000},
                                         {5000, 10000, 20000, 9000}, {4000, 9000, 22000, 7000}};

    failing = "the Switch, never too fast";
    for (size_t i = 0; i < sizeof(scenes) / sizeof(scenes[0]); i++)
        for (unsigned extra = 0; extra <= 90000; extra += 3000)
            for (int in_draws = 0; in_draws < 2; in_draws++) {
                Setup s = devices[NDEVICES - 1];
                uint64_t start, real, due;
                int early = 0;
                s.logic_us = scenes[i][0];
                s.draw_us = scenes[i][1];
                s.gl_us = scenes[i][2];
                s.gpu_us = scenes[i][3];
                settled(&s);
                S.draw_us += in_draws ? extra : 0;
                play(in_draws ? 0 : extra);
                S.draw_us = s.draw_us;
                for (int k = 0; k < 300; k++) {
                    start = vsync_start_us;
                    play(0);
                    early += vsync_start_us + 200u < start + period_us();
                }
                SEEN(early == 0);
                real = W.end[W.frames - 1] - W.end[SETTLED];
                due = (uint64_t)(W.frames - 1 - SETTLED) * period_us();
                SEEN(real * 101u > due * 100u);
                steady(W.frames - 60);
                SEEN(vsync_lead_us <= s.draw_us + VSYNC_LEAD_MARGIN_US + 1000u);
                if (getenv("GDL_TEST_SAY") && check_failures)
                    printf("scene %d, %u us more %s: lead %u, %d started early, %u ms for %u\n", (int)i, extra,
                           in_draws ? "drawing" : "before the wait", (unsigned)vsync_lead_us, early,
                           (unsigned)(real / 1000u), (unsigned)(due / 1000u));
            }
}

/* Frames a second over the last n, in hundredths, and how many pictures a
 * second the screen got. */
static unsigned rate(int n, unsigned *pictures)
{
    uint64_t us = W.end[W.frames - 1] - W.end[W.frames - 1 - n];
    int shown = 0;

    for (int i = 1; i < W.npic; i++)
        shown += W.pic[i].frame >= (uint64_t)(W.frames - 1 - n) && W.pic[i].shown > W.pic[i - 1].shown;
    *pictures = (unsigned)((uint64_t)shown * 1000000u / us);
    return (unsigned)((uint64_t)n * 100000000u / us);
}

/* Cloud9: the GPU has no time for two pictures a frame. The game is back at
 * its speed with one, until the next scene. */
static void level_too_slow(void)
{
    Setup s = {"the Switch, a level too slow", 1, 60, 2, SWAP_GPU, 0, 1, 0, 0, 3000, 5000, 9000, 58000};
    unsigned pictures, before;
    int k;

    failing = s.name;
    settled(&s);
    W.holds = 1;
    /* Not in play (a menu): never. */
    play_frames(200);
    SEEN(behind && !single);
    before = rate(100, &pictures);
    SEEN(before < 2000);
    gdl_timer_play(1);
    play_frames(SLOW_FRAMES - 1);
    SEEN(!single);
    play_frames(2);
    SEEN(single && gdl_vsync_single());
    play_frames(300);
    SEEN(single);
    SEEN(rate(200, &pictures) >= 2990);
    SEEN(pictures >= 29 && pictures <= 31);
    if (getenv("GDL_TEST_SAY"))
        printf("a level too slow: %u, then %u hundredths of a frame a second, %u pictures\n", before,
               rate(200, &pictures), pictures);
    for (k = W.frames - 200; k < W.frames; k++)
        SEEN(W.end[k] - W.end[k - 1] < period_us() * 3 / 2 + 200u && W.ticks[k] == 34);
    SEEN(!W.hung && !W.back);
    /* The next level, light: both pictures again, for good. */
    gdl_timer_new_scene();
    S.gpu_us = 9000;
    play_frames(2);
    SEEN(!single);
    play_frames(300);
    SEEN(!single);
    rate(200, &pictures);
    SEEN(pictures >= 59);

    /* In a LAN or online game: never. */
    settled(&s);
    gdl_timer_play(1);
    W.net = 1;
    play_frames(300);
    SEEN(!single && !gdl_vsync_single());
    W.net = 0;

    /* 34 to 39 ms a frame, as the Tower and D2: never. */
    for (unsigned gpu = 34000; gpu <= 39000; gpu += 1000) {
        s.gpu_us = gpu;
        settled(&s);
        gdl_timer_play(1);
        play_frames(600);
        SEEN(behind && !single);
    }
}

/* gdl_slow_level alone: frames of `us`, and every `every`th of `odd` (0:
 * none), for n frames; at which it said so, or -1. */
static int slow_at(GdlSlow *g, int n, unsigned us, int every, unsigned odd)
{
    for (int i = 0; i < n; i++)
        if (gdl_slow_level(g, every && i % every == every - 1 ? odd : us, 33333, 1))
            return i;
    return -1;
}

static void slow_level(void)
{
    GdlSlow g = {{0}, 0, 0};

    failing = "a level too slow";
    /* Cloud9 with four players and with one: at the first full count. */
    SEEN(slow_at(&g, 200, 50400, 0, 0) == SLOW_FRAMES - 1);
    SEEN(!gdl_slow_level(&g, 50400, 33333, 0));
    SEEN(slow_at(&g, 200, 66667, 2, 50000) == SLOW_FRAMES - 1);
    gdl_slow_level(&g, 0, 33333, 0);
    /* Steady, up to a fifth slow: never. */
    for (unsigned us = 33333; us <= 40000; us += 500) {
        SEEN(slow_at(&g, 1000, us, 0, 0) == -1);
        gdl_slow_level(&g, 0, 33333, 0);
    }
    /* Long frames among good ones, however long: never. */
    SEEN(slow_at(&g, 2000, 33333, 8, 240000) == -1);
    SEEN(slow_at(&g, 2000, 33333, 6, 63000) == -1);
    /* Slow frames short of a full count, a menu, and again. */
    for (int i = 0; i < 20; i++) {
        gdl_slow_level(&g, 0, 33333, 0);
        SEEN(slow_at(&g, SLOW_FRAMES - 1, 70000, 0, 0) == -1);
    }
    /* Good for a while, then slow: only once it is most of the count. */
    gdl_slow_level(&g, 0, 33333, 0);
    SEEN(slow_at(&g, 300, 33333, 0, 0) == -1);
    SEEN(slow_at(&g, 38, 60000, 0, 0) == -1);
    SEEN(slow_at(&g, 10, 60000, 0, 0) >= 0);
}

/* A scene whose drawing and GPU work each fit in a frame, but not one after
 * the other (the Tower): every frame took three vblanks, 20 a second. Behind,
 * the two overlap, and what is over the frame isn't rounded up to a vblank. */
static void behind_the_display(void)
{
    static const struct {
        unsigned gl_us, gpu_us, least, most;
    } scenes[] = {
        {27000, 29000, 2990, 3010},  /* fits, overlapped */
        {30000, 32000, 2990, 3010},
        {36000, 30000, 2500, 2800},  /* near 36 ms a frame, not 50 */
        {30000, 40000, 2350, 2520},  /* near the GPU's 40 ms */
    };
    unsigned pictures;

    for (size_t i = 0; i < sizeof(scenes) / sizeof(scenes[0]); i++) {
        Setup s = {"the Switch, behind", 1, 60, 2, SWAP_GPU, 0, 1, 0, 0, 5000, 10000, 0, 0};
        unsigned got;
        failing = s.name;
        s.gl_us = scenes[i].gl_us;
        s.gpu_us = scenes[i].gpu_us;
        settled(&s);
        play_frames(300);
        got = rate(200, &pictures);
        if (getenv("GDL_TEST_SAY"))
            printf("%u + %u us: %u.%02u frames, %u pictures a second\n", s.gl_us, s.gpu_us, got / 100, got % 100,
                   pictures);
        SEEN(behind);
        SEEN(got >= scenes[i].least && got <= scenes[i].most);
        SEEN(pictures * 50u + 100u >= got);
        SEEN(!W.hung && !W.back);
        for (int k = W.frames - 200; k < W.frames; k++)
            SEEN(W.ticks[k] == 34);
        /* A load ends it. */
        play(400000);
        SEEN(!behind);
        S.gl_us = 14000;
        S.gpu_us = 9000;
        play_frames(100);
        SEEN(!behind);
        for (int k = W.frames - 50; k < W.frames; k++)
            SEEN(W.end[k] - W.end[k - 1] > period_us() - 200u && W.end[k] - W.end[k - 1] < period_us() + 200u);
    }
    /* A heavy fight of a second, then light frames with no load between:
     * never a short frame, and even pictures again. */
    failing = "the Switch, light again";
    settled(&devices[NDEVICES - 1]);
    S.gl_us = 27000;
    S.gpu_us = 29000;
    play_frames(60);
    SEEN(behind);
    S.gl_us = 14000;
    S.gpu_us = 9000;
    play_frames(120);
    SEEN(behind);
    for (int k = W.frames - 100; k < W.frames; k++)
        SEEN(W.end[k] - W.end[k - 1] > period_us() - 200u && W.end[k] - W.end[k - 1] < period_us() + 200u);
    /* It ends by itself once the scene has had room for a while. The
     * window's pictures were a refresh further ahead of the screen: giving
     * that back takes one longer frame, and no other is off its time. */
    failing = "the Switch, room to spare";
    W.window_waited = 0;
    play_frames(30);
    /* The thread waits a refresh a frame there, for a picture to draw in. */
    SEEN(W.window_waited > 30u * 5000u);
    play_frames(170);
    SEEN(!behind);
    SEEN(W.probes >= PROBE_FITS + SETTLE_FRAMES);
    {
        int longer = 0;
        for (int k = W.frames - 200; k < W.frames; k++) {
            uint64_t len = W.end[k] - W.end[k - 1];
            SEEN(len > period_us() - 200u && len < period_us() * 3 / 2 + 200u);
            longer += len >= period_us() + 200u;
        }
        SEEN(longer <= 1);
    }
    /* The second start in the scene ends too, after twice as many tries, and
     * so does the first of the next scene. */
    failing = "the Switch, room to spare again";
    for (int again = 0; again < 2; again++) {
        int which;
        if (again)
            gdl_timer_new_scene();
        S.gl_us = 27000;
        S.gpu_us = 29000;
        play_frames(60);
        which = behind;
        SEEN(which > 1);
        W.probes = 0;
        S.gl_us = 14000;
        S.gpu_us = 9000;
        play_frames(again ? 250 : 400);
        SEEN(!behind);
        SEEN(W.probes >= (again ? 1u : 2u) * PROBE_FITS + SETTLE_FRAMES);
    }
    /* On the edge: the thread and the GPU just fit one after the other, and
     * something slow comes by every 20 s. It starts every time, and stays
     * longer each time. */
    failing = "the Switch, on the edge";
    {
        int starts = 0, on = 0, was = behind;
        for (int k = 0; k < 1500; k++) {
            S.gl_us = k % 600 < 20 ? 27000 : 16000;
            S.gpu_us = k % 600 < 20 ? 29000 : 18000;
            play(0);
            starts += behind && !was;
            on += behind != 0;
            was = behind;
        }
        SEEN(starts <= 3);
        if (getenv("GDL_TEST_SAY"))
            printf("on the edge: %d starts, on for %d of 1500 frames\n", starts, on);
    }
    /* A scene that only fits with the two overlapped keeps it, and isn't
     * slowed by the looking. */
    failing = "the Switch, the GPU slow";
    gdl_timer_new_scene();
    S.gl_us = 15000;
    S.gpu_us = 31000;
    W.frames = 0; /* room for them */
    W.probes = 0;
    play_frames(1200);
    SEEN(behind);
    SEEN(W.probes > 0 && W.probes <= 8);
    SEEN(rate(1000, &pictures) >= 2990);
    if (getenv("GDL_TEST_SAY"))
        printf("the GPU slow: %u hundredths of a frame a second, %u probes\n", rate(1000, &pictures), W.probes);
    gdl_timer_new_scene();
    S.gl_us = 27000;
    S.gpu_us = 29000;
    play_frames(60);
    SEEN(behind);
    S.gl_us = 14000;
    S.gpu_us = 9000;
    /* The next scene ends it, however short the load's frames, and what the
     * load screen's late ones added up to goes with it. */
    failing = "the Switch, the next scene";
    for (int k = 0; k < 12; k++)
        play(150000);
    SEEN(behind);
    gdl_timer_new_scene();
    play(180000);
    SEEN(!behind);
    play_frames(60);
    SEEN(!behind);
    S.gl_us = 27000;
    S.gpu_us = 29000;
    play_frames(60);
    SEEN(behind);
    /* A hitch now and then doesn't start it, and leaves nothing behind: the
     * wait ended a hair before its deadline, so no tail was seen, the lead
     * stayed under the draws, and every frame after it took three vblanks. */
    failing = "the Switch, hitches";
    settled(&devices[NDEVICES - 1]);
    for (int k = 0; k < 20; k++) {
        play(25000);
        play_frames(10);
        steady(W.frames - 6);
        play_frames(15);
    }
    SEEN(!behind);
}

/* A movie (play.c) ends a frame each refresh, without the game's wait. Each
 * start was still put a whole game frame after the last, so the count got
 * ahead by as long as the movie, and play after it stood still that long:
 * the Switch's watchdog (20 s) stopped the game after the intro. */
static void after_a_movie(void)
{
    static const Setup at[] = {
        {"the Switch, after a movie", 1, 60, 2, SWAP_GPU, 0, 1, 0, 0, 3000, 5000, 9000, 9000},
        {"the Switch at 30, after a movie", 1, 60, 2, SWAP_GPU, 0, 0, 0, 0, 3000, 5000, 9000, 9000},
    };

    for (size_t i = 0; i < sizeof(at) / sizeof(at[0]); i++) {
        uint64_t end;

        failing = at[i].name;
        settled(&at[i]);
        for (int k = 0; k < 25 * 60; k++) {
            spend(vblank_at(vblank_after(W.now)) - W.now);
            frame_end();
            SEEN(vsync_start_us <= W.now + 3 * period_us());
        }
        end = W.now;
        play(0);
        SEEN(!W.hung && W.now - end < 200000u);
        play_frames(SETTLED);
        steady(W.frames - 20);
        SEEN(!W.back);
    }
}

/* Whatever the scene and the hitch in it, each frame is back to its two
 * vblanks in a moment. The hitch can leave the game's wait ending a little
 * before its deadline; with that end missed, the lead never grew to the
 * draws, and play stuck at 50 ms a frame, slow motion, until another hitch
 * happened to undo it. */
static void any_hitch(void)
{
    static const unsigned scenes[][2] = {{4000, 6000}, {6000, 10000}, {3000, 16000}, {12000, 16000}, {3000, 24000}};

    failing = "the Switch, a hitch";
    for (size_t i = 0; i < sizeof(scenes) / sizeof(scenes[0]); i++)
        for (unsigned extra = 0; extra <= 40000; extra += 5000) {
            Setup s = devices[0];
            s.logic_us = scenes[i][0];
            s.draw_us = scenes[i][1];
            settled(&s);
            play(extra);
            play_frames(60);
            steady(SETTLED + RECOVERS);
        }
}
#endif

/* The count a whole frame ahead of what the game's wait counts to, as a very
 * long frame can leave it, for as long as it takes to settle. */
static void count_ahead(int frames)
{
    while (frames--) {
        int32_t ahead = (int32_t)((DWORD)(vsync_game_us / 1000u) - W.last_frame);
        if (ahead < 34)
            vsync_game_us += (uint64_t)(34 - ahead) * 1000u;
        play(0);
    }
}

/* The held pictures sent since picture `from`. */
static int held_sent(int from)
{
    int n = 0;

    for (; from < W.npic; from++)
        n += W.pic[from].kind == 'm';
    return n;
}

#ifdef GDL_TEST_SWITCH
/* With the count a frame ahead the game's wait is over as its frame starts,
 * before the held picture is due. It never went out, so no picture in
 * between was made for the next frame either, and the Tower stayed at 30
 * pictures a second (note_wait_end). Whatever the scene, every frame has
 * both its pictures again, each on the screen for its own vblank. */
static void held_with_the_count_ahead(void)
{
    static const unsigned scenes[][4] = {
        {4000, 6000, 14000, 9000},    {8000, 16000, 32500, 27000}, {10000, 20000, 33000, 26000}, {11000, 20000, 31000, 24000},
        {11000, 20000, 33000, 22000}, {12000, 19000, 32000, 24000}, {12000, 20000, 30000, 28000},
    };

    failing = "the Switch, the count a frame ahead";
    for (size_t i = 0; i < sizeof(scenes) / sizeof(scenes[0]); i++) {
        Setup s = {"", 1, 60, 2, SWAP_GPU, 0, 1, 0, 0, 0, 0, 0, 0};
        int from, shared = 0;
        s.logic_us = scenes[i][0];
        s.draw_us = scenes[i][1];
        s.gl_us = scenes[i][2];
        s.gpu_us = scenes[i][3];
        settled(&s);
        W.holds = 1;
        play_frames(60);
        count_ahead(8);
        play_frames(60);
        from = W.npic;
        play_frames(200);
        SEEN(held_sent(from) == 200);
        for (int k = from; k < W.npic; k++)
            shared += W.pic[k].shown == W.pic[k - 1].shown;
        SEEN(shared == 0);
        steady(W.frames - 150);
    }
}
#endif

/* That is for a display whose vblanks are known. Without them (Windows,
 * Linux, Android) the held picture keeps to its own time, half a frame after
 * its frame's picture, however early the game's wait ends; and a session's
 * goes out when its frame hold asks, never from the wait. */
static void held_keeps_its_time(void)
{
    static const Setup others[] = {
        {"no known vblanks, a PC with vsync", 1, 60, 2, SWAP_WAITS, 1, 0, 1, 0, 9000, 2000, 0},
        {"no known vblanks, a PC at 144 Hz", 1, 144, 5, SWAP_WAITS, 1, 0, 1, 0, 9000, 2000, 0},
        {"no known vblanks, Android", 1, 60, 2, SWAP_THREAD, 0, 0, 0, 12000, 2000, 2000, 4000},
        {"no known vblanks, vsync off", 1, 0, 0, SWAP_FREE, 0, 0, 1, 0, 9000, 3000, 0},
    };
    static const Setup known = {"known vblanks, in a session", 1, 60, 2, SWAP_WAITS, 0, 1, 0, 0, 5000, 1000, 0};
    int from;

    for (size_t i = 0; i < sizeof(others) / sizeof(others[0]); i++) {
        unsigned early = 0;
        failing = others[i].name;
        settled(&others[i]);
        from = W.npic;
        if (others[i].hz)
            count_ahead(8);
        play_frames(60);
        for (int k = from; k < W.npic; k++)
            early += W.pic[k].kind == 'm' && W.pic[k].asked < W.end[W.pic[k].frame] + (S.hz ? period_us() : 34000u) / 2;
        SEEN(early == 0);
        SEEN(wait_end_us == 0);
    }
    failing = known.name;
    settled(&known);
    W.net = 1;
    from = W.npic;
    count_ahead(8);
    play_frames(60);
    SEEN(vblank_paced);
    SEEN(held_sent(from) == 0);
}

/* ---- Netplay's side: the fixed clock ---- */

static void session(int net)
{
    static const Setup none = {"a session", 1, 0, 0, SWAP_FREE, 0, 0, 1, 0, 0, 0, 0};

    failing = none.name;
    fresh(&none);
    gdl_config.fixed_clock = 1;
    gdl_config.net = net;
    W.net = net;
}

/* The game waits for a sound bank to load, for as many turns as this
 * console's sound side takes. */
static void bank_wait(int turns)
{
    gdl_timer_wait_begin();
    while (turns--)
        GetTickCount();
    gdl_timer_wait_end();
}

/* Two consoles in a session read the same counts all along, though one's
 * sound side is ready at once and the other's takes 900 turns: the wait
 * takes no game time. They drifted apart, then got different seeds, a
 * desync. */
static void waits_are_free(void)
{
    DWORD a[64], b[64];
    int i, k;

    for (k = 0; k < 2; k++) {
        DWORD *seen = k ? b : a, last = 0;
        int slow = k ? 900 : 0;
        session(1);
        for (i = 0; i < 64; i++) {
            /* Before the frame's first look at the count, */
            if (i % 5 == 1)
                bank_wait(slow);
            seen[i] = GetTickCount();
            /* after it, */
            if (i % 5 == 2) {
                bank_wait(slow);
            } else if (i % 5 == 3) {
                /* and one wait inside another. */
                gdl_timer_wait_begin();
                bank_wait(slow);
                for (int turn = 0; turn < slow; turn++)
                    GetTickCount();
                gdl_timer_wait_end();
            }
            /* The frame's own wait: the count races through its 34 ticks. */
            while (GetTickCount() - last < 34)
                ;
            last += 34;
            seen[i] = seen[i] * 1000u + GetTickCount();
            gdl_timer_frame();
            W.frame++;
        }
    }
    for (i = 0; i < 64; i++)
        CHECK_EQ(a[i], b[i]);

    /* Inside the wait the count does move: the game's loops look for time
     * passing, and one that stood still would never give up on a sound. */
    session(1);
    a[0] = GetTickCount();
    gdl_timer_wait_begin();
    for (i = 0; i < 100; i++)
        a[1] = GetTickCount();
    gdl_timer_wait_end();
    CHECK_EQ(a[1] - a[0], 100);
    CHECK_EQ(GetTickCount() - a[0], 1);

    /* A rollback leaves a wait half way: the next one is a whole one, and
     * the lost one's end does nothing. */
    session(1);
    gdl_timer_wait_begin();
    GetTickCount();
    gdl_timer_wait_reset();
    a[0] = GetTickCount();
    gdl_timer_wait_end();
    CHECK_EQ(GetTickCount() - a[0], 1);
    a[0] = GetTickCount();
    bank_wait(50);
    CHECK_EQ(GetTickCount() - a[0], 1);

    /* Alone, off the session, a wait takes its time as it always did. */
    session(0);
    a[0] = GetTickCount();
    bank_wait(50);
    CHECK_EQ(GetTickCount() - a[0], 51);
}

/* A level's start waits a set time at most for its queued spoken lines,
 * counted from that wait's own start. Never on the fixed clock, where the
 * consoles of a session must all leave the wait at the same look. */
static void lines_wait_ends(void)
{
    session(0);
    gdl_config.fixed_clock = 0;
    for (int k = 0; k < 2; k++) {
        gdl_timer_wait_begin();
        CHECK(!gdl_timer_wait_over());
        W.now += GDL_WAIT_LINES_US - 1000u;
        CHECK(!gdl_timer_wait_over());
        W.now += 1000u;
        CHECK(gdl_timer_wait_over());
        gdl_timer_wait_end();
    }
    session(1);
    gdl_timer_wait_begin();
    W.frame += 100000;
    CHECK(!gdl_timer_wait_over());
    gdl_timer_wait_end();
}

#define MAX_RINGS 256
typedef struct Ring {
    DWORD_PTR user;
    uint64_t frame;
} Ring;
static Ring rang[MAX_RINGS];
static int nrang;

static void __stdcall ring(UINT id, UINT msg, DWORD_PTR user, DWORD_PTR dw1, DWORD_PTR dw2)
{
    (void)id;
    (void)msg;
    (void)dw1;
    (void)dw2;
    if (nrang < MAX_RINGS) {
        rang[nrang].user = user;
        rang[nrang++].frame = W.frame;
    }
}

/* A rollback puts the timers and the count back exactly: the frames run
 * again read the same counts and hear the same timers, whatever happened in
 * the frames undone. */
static void rolled_back(void)
{
    static unsigned char state[8192], copy[8192];
    static Ring first[MAX_RINGS];
    size_t need = sizeof(timers) + sizeof(next_id) + sizeof(tick_last_frame) + sizeof(tick_last_ms), n;
    DWORD counts[2][32];
    int rings[2], i, run;
    UINT music, spare, late = 0;
    uint64_t at;

    session(1);
    nrang = 0;
    music = timeSetEvent(20, 1, ring, 1, TIME_PERIODIC);
    timeSetEvent(900, 1, ring, 2, TIME_ONESHOT);
    spare = timeSetEvent(70, 1, ring, 3, TIME_PERIODIC);
    /* Every timer there is, the later ones due in the frames run again. */
    for (i = 3; i < MAX_TIMERS; i++)
        CHECK(timeSetEvent((UINT)(300 + 60 * i), 1, ring, (DWORD_PTR)(10 + i), TIME_ONESHOT) != 0);
    CHECK_EQ(timeSetEvent(20, 1, ring, 99, TIME_PERIODIC), 0);
    for (i = 0; i < 10; i++) {
        GetTickCount();
        gdl_timer_frame();
        W.frame++;
    }
    for (i = 0; i < 40; i++)
        GetTickCount(); /* the count is ahead of the frame's own time */
    at = W.frame;

    /* Too small a buffer is refused and left alone. */
    memset(state, 0xAB, sizeof(state));
    CHECK(need < sizeof(state));
    CHECK_EQ(gdl_timer_sim_state(state, need - 1, 0), 0);
    CHECK_EQ(state[0], 0xAB);
    n = gdl_timer_sim_state(state, sizeof(state), 0);
    CHECK_EQ(n, need);
    CHECK_EQ(state[n], 0xAB);
    memcpy(copy, state, sizeof(copy));

    for (run = 0; run < 2; run++) {
        nrang = 0;
        for (i = 0; i < 32; i++) {
            counts[run][i] = GetTickCount();
            gdl_timer_frame();
            W.frame++;
        }
        rings[run] = nrang;
        if (run)
            break;
        memcpy(first, rang, sizeof(first));
        /* The frames undone also killed one timer and set another. */
        CHECK_EQ(timeKillEvent(spare), TIMERR_NOERROR);
        late = timeSetEvent(20, 1, ring, 4, TIME_PERIODIC);
        CHECK(late != 0);
        for (i = 0; i < 77; i++)
            GetTickCount();
        CHECK_EQ(gdl_timer_sim_state(state, sizeof(state), 1), need);
        W.frame = at;
        /* The snapshot can be gone back to again. */
        CHECK(memcmp(copy, state, sizeof(copy)) == 0);
    }
    CHECK(rings[0] > 32 + MAX_TIMERS - 3 && rings[0] < MAX_RINGS);
    CHECK_EQ(rings[0], rings[1]);
    for (i = 0; i < rings[0]; i++)
        CHECK(first[i].user == rang[i].user && first[i].frame == rang[i].frame);
    for (i = 0; i < 32; i++)
        CHECK_EQ(counts[0][i], counts[1][i]);
    /* The killed timer is back, the new one gone, and the next id is the
     * one the undone frames gave out. */
    CHECK_EQ(timeKillEvent(late), MMSYSERR_INVALPARAM);
    CHECK_EQ(timeSetEvent(20, 1, ring, 4, TIME_PERIODIC), late);
    CHECK_EQ(timeKillEvent(spare), TIMERR_NOERROR);
    CHECK_EQ(timeKillEvent(music), TIMERR_NOERROR);
}

/* A session started from the start screen: vsync goes off and the fixed
 * clock on, and the display's vblanks time nothing in it. The held picture
 * is published at once then, not left for the frame end's batch
 * (gdl_platform_mid_frame asks gdl_vsync_lead_us). Back out of it, play is
 * as before. */
static void session_after_play(void)
{
    EACH_DEVICE(d) {
        if (!devices[d].known)
            continue;
        settled(&devices[d]);
        SEEN(gdl_vsync_lead_us() > 0);
        gdl_config.fixed_clock = 1;
        gdl_config.net = W.net = 1;
        S.hz = S.known = 0;
        gdl_timer_frame();
        SEEN(gdl_vsync_lead_us() == 0);
        SEEN(gdl_vsync_shown_us(NULL) == 0);
        gdl_config.fixed_clock = 0;
        gdl_config.net = W.net = 0;
        S = devices[d];
        play_frames(120);
        W.back = 0;
        steady(SETTLED + RECOVERS);
        SEEN(gdl_vsync_lead_us() > 0);
    }
}

/* The held picture on the fixed clock: half the game's 34 ticks after its
 * first look at the count, once; in a session, whose count races through
 * the wait, only when the frame's hold asks (net.c), and once. */
static void held_on_the_fixed_clock(void)
{
    int i;

    session(0);
    GetTickCount();
    CHECK_EQ(W.npic, 0); /* no frame has ended */
    gdl_timer_frame();
    W.frame++;
    for (i = 0; i < 17; i++)
        GetTickCount();
    CHECK_EQ(W.npic, 0);
    for (i = 0; i < 40; i++)
        GetTickCount();
    CHECK_EQ(W.npic, 1);
    gdl_timer_mid_frame_now();
    CHECK_EQ(W.npic, 1);

    session(1);
    gdl_timer_frame();
    W.frame++;
    for (i = 0; i < 100; i++)
        GetTickCount();
    CHECK_EQ(W.npic, 0);
    gdl_timer_mid_frame_now();
    gdl_timer_mid_frame_now();
    CHECK_EQ(W.npic, 1);
    gdl_timer_frame();
    W.frame++;
    gdl_timer_mid_frame_now();
    CHECK_EQ(W.npic, 2);
    /* With 30 fps set there is nothing held to show. */
    session(1);
    gdl_config.interpolate = 0;
    gdl_timer_frame();
    W.frame++;
    gdl_timer_mid_frame_now();
    CHECK_EQ(W.npic, 0);
}

int main(void)
{
#ifndef GDL_TEST_SWITCH
    steady_play();
    swaps_that_wait();
    ticks_between_looks();
    held_after_picture();
    vsync_switched();
    late_sleeps();
#endif
#ifdef GDL_TEST_SWITCH
    lead_follows_the_draws();
    never_too_fast();
    behind_the_display();
    slow_level();
    level_too_slow();
    any_hitch();
    held_with_the_count_ahead();
    after_a_movie();
#endif
    held_keeps_its_time();
    slow_frame();
    frozen();
    frozen_and_skipped();
    vblanks_lost();
    count_wraps();
    waits_are_free();
    lines_wait_ends();
    rolled_back();
    held_on_the_fixed_clock();
    session_after_play();
#ifdef GDL_TEST_SWITCH
    return check_result("xapi_pacing_switch");
#else
    return check_result("xapi_pacing");
#endif
}
