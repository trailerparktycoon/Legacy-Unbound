/* XAPI timer: timeSetEvent, timeKillEvent and GetTickCount on the frame
 * clock (docs/xapi.md). */
#include "gdl_net.h"
#include "gdl_platform.h"
#include "gdl_rt.h"
#include "xdk/xapi.h"

#include <SDL.h>
#include <stdio.h>
#include <string.h>

#define MAX_TIMERS 16

typedef struct Timer {
    UINT id; /* 0: free */
    UINT delay_ms;
    int periodic;
    LPTIMECALLBACK proc;
    DWORD_PTR user;
    uint64_t due_us;     /* fixed clock */
    SDL_TimerID sdl_id;  /* live clock */
} Timer;

static Timer timers[MAX_TIMERS];
static uint64_t slow_end_us; /* note_slow: the last frame end, 0 after a freeze */
static UINT next_id = 1;
static SDL_SpinLock timer_lock;
/* GDL_INTERPOLATE (GetTickCount): 1 when a frame ended, 2 once the next
 * frame's first tick count is in mid_tick (the fixed clock), 0 once its
 * held frame is shown. On the live clock without the vblanks, the held
 * frame is timed from the frame end instead: mid_end_us, when frame
 * mid_end_frame ended, and sent_us, when the render thread began the swap
 * of that frame's picture (gdl_timer_picture_sent), sent_frame's. */
static int mid_wait;
static DWORD mid_tick;
static uint64_t mid_end_us, mid_end_frame, sent_us, sent_frame = UINT64_MAX;
static SDL_SpinLock sent_lock;

static Timer *timer_of(UINT id)
{
    for (int i = 0; i < MAX_TIMERS; i++)
        if (timers[i].id && timers[i].id == id)
            return &timers[i];
    return NULL;
}

static Uint32 SDLCALL sdl_tick(Uint32 interval, void *param)
{
    UINT id = (UINT)(uintptr_t)param;
    LPTIMECALLBACK proc = NULL;
    DWORD_PTR user = 0;
    int periodic = 0;

    SDL_AtomicLock(&timer_lock);
    {
        Timer *t = timer_of(id);
        if (t) {
            proc = t->proc;
            user = t->user;
            periodic = t->periodic;
            if (!periodic)
                memset(t, 0, sizeof(*t));
        }
    }
    SDL_AtomicUnlock(&timer_lock);
    if (proc)
        proc(id, 0, user, 0, 0);
    return proc && periodic ? interval : 0;
}

MMRESULT WINAPI timeSetEvent(UINT uDelay, UINT uResolution, LPTIMECALLBACK lpTimeProc,
                             DWORD_PTR dwUser, UINT fuEvent)
{
    Timer *t = NULL;
    UINT id;

    (void)uResolution;
    if (!lpTimeProc || uDelay == 0)
        return 0;
    SDL_AtomicLock(&timer_lock);
    for (int i = 0; i < MAX_TIMERS; i++)
        if (!timers[i].id) {
            t = &timers[i];
            break;
        }
    if (t) {
        id = next_id++;
        if (!next_id)
            next_id = 1;
        memset(t, 0, sizeof(*t));
        t->id = id;
        t->delay_ms = uDelay;
        t->periodic = (fuEvent & TIME_PERIODIC) != 0;
        t->proc = lpTimeProc;
        t->user = dwUser;
        t->due_us = gdl_clock_us() + (uint64_t)uDelay * 1000u;
    }
    SDL_AtomicUnlock(&timer_lock);
    if (!t)
        return 0;
    if (!gdl_config.fixed_clock) {
        SDL_TimerID sid;
        if (!SDL_WasInit(SDL_INIT_TIMER))
            SDL_InitSubSystem(SDL_INIT_TIMER);
        sid = SDL_AddTimer(uDelay, sdl_tick, (void *)(uintptr_t)id);
        SDL_AtomicLock(&timer_lock);
        if (sid && t->id == id)
            t->sdl_id = sid;
        else if (!sid)
            memset(t, 0, sizeof(*t));
        SDL_AtomicUnlock(&timer_lock);
        if (!sid)
            return 0;
    }
    return id;
}

MMRESULT WINAPI timeKillEvent(UINT uTimerID)
{
    Timer *t;
    SDL_TimerID sid = 0;

    SDL_AtomicLock(&timer_lock);
    t = timer_of(uTimerID);
    if (t) {
        sid = t->sdl_id;
        memset(t, 0, sizeof(*t));
    }
    SDL_AtomicUnlock(&timer_lock);
    if (!t)
        return MMSYSERR_INVALPARAM;
    if (sid)
        SDL_RemoveTimer(sid);
    return TIMERR_NOERROR;
}

/* Runs every fixed-clock timer due by the end of this frame, earliest
 * first (ties by id), re-arming periodic ones, until none is left. A
 * callback may set or kill timers. */
/* The live clock under vsync: the game time at the last frame end, and the
 * real time it was at. */
static uint64_t vsync_game_us, vsync_start_us;

#define GAME_FRAME_US 34000u /* MBEndFrame's 34-tick wait */
#define VSYNC_LEAD_US 3000u  /* the wait ends this long before the vblank */

/* With the vblanks known (the Switch, nx_vsync.c): a frame starts at the
 * vblank its picture is shown at, the first after its frame end, and the
 * wait ends vsync_lead_us before the vblank a period on. That leaves the
 * frame end time for what follows the wait (the game's draw calls, 10 ms
 * in A1, then with GDL_INTERPOLATE the in-between frame and its swap),
 * timed from wait_end_us, the first tick count read past the deadline:
 * tail_us is the worst of it lately. Under GDL_INTERPOLATE the held frame
 * goes out at mid_due_us, just after the vblank that shows the in-between
 * frame: a swap queues it for the vblank after (a Switch swap returns at
 * once), and the wait may end before that one comes. */
/* A swap that returns at once, not at the vblank (the Switch). */
#ifdef __SWITCH__
#define SWAP_NO_VBLANK 1
#else
#define SWAP_NO_VBLANK 0
#endif
/* The lead is the tail plus this. 1.5 ms still missed a vblank now and
 * then in A1. */
#define VSYNC_LEAD_MARGIN_US 3000u
#define MID_AFTER_US 1000u
#define HELD_LATE_US 8000u
/* A swap this close to the vblank may miss it. */
#define VSYNC_GRACE_US 500u
/* The count's shortest climb to 34 ticks in a frame. */
#define VSYNC_MIN_RAMP_US 1000u
static uint64_t vsync_lead_us = VSYNC_LEAD_US, tail_us, mid_due_us, deadline_us, wait_end_us;
static uint64_t wait_end_rt_us; /* gdl_rt_frame_wait_us then */
static int vblank_paced;
/* MBEndFrame's wait (gdl_timer_frame_wait), from its start to the frame's
 * end, and the count it waits for. */
static int wait_known;
static DWORD wait_target;

uint64_t gdl_vsync_game_lead_us(uint64_t elapsed_us, uint64_t period_us, uint64_t lead_us)
{
    uint64_t lead = period_us > lead_us + VSYNC_MIN_RAMP_US ? period_us - lead_us : VSYNC_MIN_RAMP_US;

    if (elapsed_us < lead)
        return elapsed_us * GAME_FRAME_US / lead;
    if (elapsed_us < 2 * period_us)
        return GAME_FRAME_US;
    return GAME_FRAME_US + elapsed_us - 2 * period_us;
}

uint64_t gdl_vsync_game_us(uint64_t elapsed_us, uint64_t period_us)
{
    return gdl_vsync_game_lead_us(elapsed_us, period_us, VSYNC_LEAD_US);
}

/* When the next frame starts, this one ending now_us, started at
 * start_us, under vsync with this period but no vblanks known.
 *
 * A frame end that came early, in the lead the game's wait leaves before
 * the vblank (gdl_vsync_game_us), starts the next frame one period after
 * this one: where the swap waits for that vblank (the PC) it ends there
 * anyway, but where nothing waits for it (Android's render thread, whose
 * swaps queue) every frame was the lead short: 30.3 ms, 33 game frames a
 * second on a 60 Hz screen, and with GDL_INTERPOLATE two of every eleven
 * frames' held pictures never shown, a jump three steps long three times a
 * second (LU #6, an AYN Thor and a Galaxy S23, from 0.9.7). The next frame
 * then starts in the lead's future; the tick count holds until then.
 *
 * With keep_period (GDL_INTERPOLATE, or the Switch's swaps that don't wait
 * for the vblank), a frame end up to a period late does too: the
 * in-between frame is drawn after the game's wait and before the frame-end
 * swap, and on the Switch a swap doesn't wait for the vblank, so timing
 * the next wait from now ran every frame that much long (36.5 ms in A1);
 * and a frame of one to two periods counts as 34 ticks whatever its
 * length, so a frame end that drifts late (A1 at 38.5 ms after a load)
 * would stay late, with no swap there to pull it back. Anything else
 * (over two periods late, no start yet) starts the next frame now. */
uint64_t gdl_vsync_next_start_us(uint64_t start_us, uint64_t now_us, uint64_t period_us, int keep_period)
{
    uint64_t elapsed = now_us > start_us ? now_us - start_us : 0;

    if (start_us && period_us && elapsed < 2 * period_us && elapsed + VSYNC_LEAD_US >= period_us &&
        (keep_period || elapsed < period_us))
        return start_us + period_us;
    return now_us;
}

uint64_t gdl_vsync_next_vblank(uint64_t now_us, uint64_t vblank_us, uint64_t interval_us)
{
    if (!interval_us)
        return now_us;
    if (vblank_us > now_us)
        return vblank_us - (vblank_us - now_us - 1) / interval_us * interval_us;
    return vblank_us + ((now_us - vblank_us) / interval_us + 1) * interval_us;
}

uint64_t gdl_vsync_least_start_us(uint64_t start_us, uint64_t next_us, uint64_t period_us, uint64_t display_us)
{
    if (!start_us || !display_us)
        return next_us;
    /* Two periods ahead: nothing waits for the starts (a movie ends a frame
     * each refresh), and the count would hold until they come. */
    if (start_us + period_us > next_us + 2 * period_us)
        return next_us;
    while (next_us + display_us / 2 < start_us + period_us)
        next_us += display_us;
    return next_us;
}

/* The clock skipped us (a freeze, platform.c): the frame's times move back
 * with it. Left as they were, the next frame starts a skip's length in the
 * future and its tick count holds that long; the game's wait for it then
 * reads as another freeze, and so on: on the Switch with the render thread,
 * after the first load, about a second a frame. */
void gdl_timer_clock_skipped(uint64_t us)
{
    slow_end_us = 0;
    vsync_start_us = vsync_start_us > us ? vsync_start_us - us : 0;
    deadline_us = deadline_us > us ? deadline_us - us : 0;
    mid_due_us = mid_due_us > us ? mid_due_us - us : 0;
    wait_end_us = wait_end_us > us ? wait_end_us - us : 0;
    mid_end_us = mid_end_us > us ? mid_end_us - us : 0;
    SDL_AtomicLock(&sent_lock);
    sent_us = sent_us > us ? sent_us - us : 0;
    SDL_AtomicUnlock(&sent_lock);
}

uint64_t gdl_held_due_us(uint64_t end_us, uint64_t sent_us_, uint64_t period_us)
{
    uint64_t period = period_us ? period_us : GAME_FRAME_US;
    if (!sent_us_)
        return end_us + period; /* never sent: the frame went unshown */
    return (sent_us_ > end_us ? sent_us_ : end_us) + period / 2;
}

void gdl_timer_picture_sent(uint64_t frame)
{
    uint64_t now = gdl_clock_us();
    SDL_AtomicLock(&sent_lock);
    sent_us = now;
    sent_frame = frame;
    SDL_AtomicUnlock(&sent_lock);
}

/* held_due's, as far as a sleep may go: while the picture is still to go
 * out (the render thread on it), half a period from the frame end, the
 * soonest it can be, then the count is read again. */
static uint64_t held_wake(void)
{
    uint64_t frame;

    SDL_AtomicLock(&sent_lock);
    frame = sent_frame;
    SDL_AtomicUnlock(&sent_lock);
    if (frame == mid_end_frame)
        return 0;
    return mid_end_us + (gdl_clock_vsync_us() ? gdl_clock_vsync_us() : GAME_FRAME_US) / 2;
}

/* When the held frame is due on the live clock without the vblanks: half a
 * period after this frame's picture went out (gdl_held_due_us), not
 * before it: a render thread behind by its swaps' vblanks (Android at
 * 60 Hz) sent the picture over half a period after the frame end, and a
 * held frame timed from the frame end went out 0.5 ms after it. */
static uint64_t held_due(void)
{
    uint64_t at, frame;

    SDL_AtomicLock(&sent_lock);
    at = sent_us;
    frame = sent_frame;
    SDL_AtomicUnlock(&sent_lock);
    return gdl_held_due_us(mid_end_us, frame == mid_end_frame ? at : 0, gdl_clock_vsync_us());
}

/* The Switch, in a scene whose frames keep coming late (the Tower with
 * GDL_INTERPOLATE). Two things that keep a scene that fits in step with the
 * display make one that doesn't much slower: the frame end waits for the GPU
 * before its swap (platform.c), so the render thread's time and the GPU's
 * add up; and the next frame starts at a vblank still to come, so a frame a
 * little over its two vblanks took three. While `behind`, the GPU works on
 * alongside the next frame's drawing, and a late frame starts the next at
 * the vblank just past: what it was late by is carried on, not rounded up.
 *
 * On once LATE_FRAMES of the last 32 were late, off when the game changes
 * its scene (gdl_timer_new_scene) or a frame takes BEHIND_LOAD_US: with the
 * two overlapped nothing says whether they would fit one after the other,
 * and trying would show. The load screen spreads a level's load over frames
 * of up to 200 ms, so the long frame alone missed the Tower's portals.
 *
 * Off too once the scene has had room to spare for a while (a level after
 * its pause menu, which is what was slow): the render thread now and then
 * waits for this frame's GPU work as well, for as long as its frame has
 * room, and sees whether both fit one after the other. PROBE_FITS times in
 * a row, a second apart, and then SETTLE_FRAMES frames that all wait, so
 * the lead is right for it by the time a late frame is rounded up again.
 * Each start in the same scene asks for twice as many, so a scene on the
 * edge can't go back and forth.
 * GDL_VSYNC_BEHIND=0 leaves it out. */
#define LATE_FRAMES 8
#define BEHIND_LOAD_US 250000u
#define PROBE_EVERY 30u
#define PROBE_EVERY_MOST 480u /* after probes that didn't fit, each doubling it */
#define PROBE_FITS 5
#define PROBE_SPARE_US 3000u /* of the frame, left over */
#define PROBE_LEAST_US 6000u /* less room than this isn't worth a try */
#define SETTLE_FRAMES 32
/* A level too heavy for that as well (Cloud9, whose clouds cost the GPU 25
 * ms a picture: 14 frames a second with one player). A picture in between
 * costs as much as the game's own, so none is made from then on: the game
 * is back at its speed with 30 pictures. Only a new scene or a load ends
 * it: trying again in the level would show, as the motion changed each
 * time. The other levels are at most a few percent slow, far from a
 * quarter. Never in a LAN or online game, whose frames wait for the other
 * consoles too. GDL_SLOW_LEVEL=0 leaves it out. */
static int single;     /* gdl_vsync_single */
static int playing;    /* gdl_timer_play */

void gdl_timer_play(int on)
{
    playing = on;
}

int gdl_slow_level(GdlSlow *s, uint64_t frame_us, uint64_t period_us, int play)
{
    /* One long frame counts as little more than two, so that a few can't
     * make up a slow level. */
    uint32_t us = (uint32_t)(frame_us < period_us * 9 / 4 ? frame_us : period_us * 9 / 4), *at;

    if (!play) {
        memset(s, 0, sizeof(*s));
        return 0;
    }
    at = &s->us[s->n % SLOW_FRAMES];
    s->sum += us - *at;
    *at = us;
    return ++s->n >= SLOW_FRAMES && s->sum > period_us * 5 / 4 * SLOW_FRAMES;
}

static int behind;    /* 0, or which start this is, from 1 */
static int new_scene; /* since the last frame end */
static SDL_atomic_t probe_fits, probe_period; /* for the render thread, */
static SDL_atomic_t roomy;                    /* and its answer: which start has room */

void gdl_timer_new_scene(void)
{
    new_scene = 1;
}

#if SWAP_NO_VBLANK
static uint32_t late_frames; /* a bit a frame, the newest lowest */
static int scene_starts;

static GdlSlow slow;

static void note_slow(uint64_t now, uint64_t period, int load)
{
    static int off = -1;
    uint64_t took = slow_end_us && now > slow_end_us ? now - slow_end_us : 0;

    slow_end_us = now;
    if (off < 0) {
        const char *e = SDL_getenv("GDL_SLOW_LEVEL");
        off = e && SDL_atoi(e) == 0;
    }
    if (load)
        single = 0;
    if (!gdl_slow_level(&slow, took, period, behind && playing && took && !load && !single && !gdl_net_active() &&
                                                 gdl_config.interpolate && !off))
        return;
    single = 1;
    printf("gdl: frame %llu: this level can't keep up (%.1f ms a frame): no pictures in between until the next one\n",
           (unsigned long long)gdl_clock_frame(), slow.sum / 1000.0 / SLOW_FRAMES);
}

static void note_late(uint64_t now, uint64_t elapsed, uint64_t period)
{
    static int off = -1;
    static int start;
    int n = 0, was = behind, scene = new_scene, room = behind && SDL_AtomicGet(&roomy) == behind;

    new_scene = 0;
    if (off < 0) {
        const char *e = SDL_getenv("GDL_VSYNC_BEHIND");
        off = e && SDL_atoi(e) == 0;
    }
    if (off)
        return;
    note_slow(now, period, scene || elapsed >= BEHIND_LOAD_US);
    if (scene || elapsed >= BEHIND_LOAD_US) {
        behind = 0;
        late_frames = 0;
        scene_starts = 0;
    } else if (room) {
        behind = 0;
        late_frames = 0;
    } else {
        late_frames = late_frames << 1 | (elapsed + VSYNC_GRACE_US > period);
        for (uint32_t b = late_frames; b; b &= b - 1)
            n++;
        if (!behind && n >= LATE_FRAMES) {
            SDL_AtomicSet(&probe_fits, PROBE_FITS << (scene_starts < 6 ? scene_starts : 6));
            SDL_AtomicSet(&probe_period, (int)period);
            scene_starts++;
            behind = ++start;
        }
    }
    if (behind != was)
        printf("gdl: frame %llu: %s\n", (unsigned long long)gdl_clock_frame(),
               behind ? "frames keep coming late: the GPU overlaps the next one from here"
               : room ? "frames have room to spare: each waits for the GPU again"
                      : "a load: each frame waits for the GPU again");
}
#endif

int gdl_vsync_single(void)
{
    return vblank_paced && !gdl_config.fixed_clock && !gdl_net_active() ? single : 0;
}

int gdl_vsync_behind(void)
{
    return vblank_paced && !gdl_config.fixed_clock ? behind : 0;
}

/* The render thread's own. */
static struct {
    int which, fits;
    unsigned frames, every;
    uint64_t worst;
} probe;

uint64_t gdl_vsync_probe_us(int which, uint64_t work_us)
{
    uint64_t period = (uint64_t)SDL_AtomicGet(&probe_period), worst;

    if (which != probe.which) {
        memset(&probe, 0, sizeof(probe));
        probe.which = which;
        probe.every = PROBE_EVERY;
    }
    if (work_us > probe.worst)
        probe.worst = work_us;
    if (probe.fits < SDL_AtomicGet(&probe_fits) && ++probe.frames < probe.every)
        return 0;
    worst = probe.worst;
    probe.worst = 0;
    probe.frames = 0;
    if (worst + PROBE_SPARE_US + PROBE_LEAST_US > period) {
        probe.fits = 0;
        return 0;
    }
    return period - PROBE_SPARE_US - worst;
}

void gdl_vsync_probed(int fits)
{
    if (!fits) {
        probe.fits = 0;
        probe.every = probe.every * 2 < PROBE_EVERY_MOST ? probe.every * 2 : PROBE_EVERY_MOST;
        return;
    }
    probe.every = PROBE_EVERY;
    if (++probe.fits >= SDL_AtomicGet(&probe_fits) + SETTLE_FRAMES)
        SDL_AtomicSet(&roomy, probe.which);
}

uint64_t gdl_vsync_behind_start_us(uint64_t start_us, uint64_t next_us, uint64_t period_us, uint64_t display_us)
{
    uint64_t past = next_us > display_us ? next_us - display_us : 0;

    /* Never a short frame: one that ended early waits for its own vblank. */
    return gdl_vsync_least_start_us(start_us, past, period_us, display_us);
}

uint64_t gdl_vsync_lead_us(void)
{
    return vblank_paced ? vsync_lead_us : 0;
}

static unsigned held_late;

uint64_t gdl_vsync_shown_us(unsigned *late)
{
    if (late)
        *late = held_late;
    return vblank_paced ? vsync_start_us : 0;
}

/* The frame end with the vblanks known. The picture just swapped is shown
 * at the first vblank from now, which starts the next frame; its wait ends
 * the lead before the vblank a period on. Each frame is then a whole
 * period on the display's own clock, however long its swap took to
 * return, so a frame end that comes early or late never moves the next
 * one, and game time keeps to the display (two vblanks, 34 ticks).
 * Returns 0 with no vblank known. */
static int vblank_frame(uint64_t now, uint64_t period)
{
    uint64_t vblank, display;

    if (!gdl_clock_last_vblank_us(&vblank))
        return 0;
    if (vsync_start_us) {
        uint64_t elapsed = now > vsync_start_us ? now - vsync_start_us : 0;
        vsync_game_us += gdl_vsync_game_lead_us(elapsed, period, vsync_lead_us);
        /* On a whole tick, so the count reaches the frame's last value at
         * the deadline and not up to a tick before it (unchanged as a
         * count: the same whole ticks). */
        vsync_game_us -= vsync_game_us % 1000u;
        /* How long the frame took past its wait: the lead to keep, the
         * worst lately, easing off 0.05 ms a frame. At most, the wait
         * ends a millisecond after the held frame is due, as the held
         * frame goes out during the wait. Only where a swap returns at
         * once: on a Mac the frame end's swap waits for its vblank, so
         * with GDL_RENDER_THREAD the tail took in the wait for that swap,
         * the lead went to its most (31 ms) and frames ran short (30.4 ms
         * on average over 600 in A1); without it the game's wait ends
         * short of the deadline and no tail is seen.
         *
         * Not the wait for the render thread's last frame at the frame end:
         * a longer lead doesn't shorten that, it only starts it sooner.
         * Counted, each made the other longer, up to the most, and with the
         * draws done a vblank early A1 ran at up to one and a half times its
         * speed. A frame done that early shows the lead is too long for it,
         * whatever a slow one lately took. */
        if (SWAP_NO_VBLANK && wait_end_us && now > wait_end_us) {
            uint64_t tail = now - wait_end_us, most = period - MID_AFTER_US - VSYNC_MIN_RAMP_US;
            uint64_t rt = gdl_rt_frame_wait_us() - wait_end_rt_us;
            tail = tail > rt ? tail - rt : 0;
            if (tail < period)
                tail_us = tail > tail_us || elapsed + period / 2 < period ? tail : tail_us > 50u ? tail_us - 50u : 0;
            vsync_lead_us = tail_us + VSYNC_LEAD_MARGIN_US;
            if (vsync_lead_us < VSYNC_LEAD_US)
                vsync_lead_us = VSYNC_LEAD_US;
            if (vsync_lead_us > most)
                vsync_lead_us = most;
        }
    }
    /* The display's own refresh where the host knows it (a Mac: four a
     * period at 120 Hz), else half the period under GDL_INTERPOLATE and
     * with it off alike (the period is two of them). */
    display = gdl_clock_vblank_interval_us();
    if (!display || display > period / 2)
        display = period / 2;
#if SWAP_NO_VBLANK
    {
        uint64_t next = gdl_vsync_next_vblank(now + VSYNC_GRACE_US, vblank, display);
        if (vsync_start_us && gdl_rt_engaged())
            note_late(now, now > vsync_start_us ? now - vsync_start_us : 0, period);
        else
            behind = 0, late_frames = 0, single = 0, slow_end_us = 0;
        vsync_start_us = behind ? gdl_vsync_behind_start_us(vsync_start_us, next, period, display)
                                : gdl_vsync_least_start_us(vsync_start_us, next, period, display);
    }
#else
    /* A swap that waits for its vblank returns just after the one that
     * shows the picture: that vblank, the nearest, starts the frame. The
     * next one on, as on the Switch, started every frame a refresh or two
     * late (50 ms frames at 120 Hz on a Mac). */
    vsync_start_us = gdl_vsync_next_vblank(now + VSYNC_GRACE_US > display / 2 ? now + VSYNC_GRACE_US - display / 2 : 0,
                                           vblank, display);
#endif
    deadline_us = vsync_start_us + period - vsync_lead_us;
    wait_end_us = 0;
    wait_known = 0;
    mid_due_us = vsync_start_us + MID_AFTER_US;
    vblank_paced = 1;
    return 1;
}

/* GDL_TEST_HITCH=<ms>@<frame>[d][,...] (tests, up to 8): that frame takes ms
 * longer, before the game's wait, or with d after it, in its draws. */
static void test_hitch(int draws)
{
    static int n = -1;
    static struct {
        unsigned ms, draws;
        unsigned long long frame;
    } at[8];

    if (n < 0) {
        const char *e = SDL_getenv("GDL_TEST_HITCH");
        for (n = 0; e && *e && n < 8; n++) {
            if (sscanf(e, "%u@%llu", &at[n].ms, &at[n].frame) != 2)
                break;
            while (*e && *e != ',')
                at[n].draws |= *e++ == 'd';
            e += *e == ',';
        }
    }
    for (int i = 0; i < n; i++)
        if (at[i].frame == gdl_clock_frame() && (int)at[i].draws == draws) {
            printf("gdl: frame %llu: a test hitch of %u ms %s\n", at[i].frame, at[i].ms,
                   draws ? "in the draws" : "before the wait");
            at[i].frame = UINT64_MAX;
            gdl_sleep_us(at[i].ms * 1000u);
        }
}

void gdl_timer_frame(void)
{
    uint64_t end_us;

    test_hitch(1);
    mid_wait = 1;
    mid_end_us = gdl_clock_us();
    mid_end_frame = gdl_clock_frame();
    /* Vsync turned off, or a netplay session: the vblanks time nothing any
     * more. Left as it was, the held picture went out right behind the one
     * before it and stayed for the whole frame (a Mac, vsync turned off in
     * play), and a session's waited for the frame end's batch, as it does
     * only with the vblanks spacing the two (gdl_platform_mid_frame). */
    if (gdl_config.fixed_clock || !gdl_clock_vsync_us())
        vblank_paced = 0;
    if (!gdl_config.fixed_clock) {
        uint64_t period = gdl_clock_vsync_us();
        if (period) {
            uint64_t now = gdl_clock_us(), elapsed;

            if (vblank_frame(now, period))
                return;
            vblank_paced = 0;
            elapsed = now > vsync_start_us ? now - vsync_start_us : 0;
            vsync_game_us += gdl_vsync_game_us(elapsed, period);
            vsync_start_us = gdl_vsync_next_start_us(vsync_start_us, now, period,
                                                     gdl_config.interpolate || SWAP_NO_VBLANK);
        }
        return;
    }
    /* The same rounding as gdl_clock_us. Due times are whole
     * milliseconds, so due <= floor(end) exactly when due <= end. */
    end_us = gdl_clock_frame_start_us(gdl_clock_frame() + 1);
    for (;;) {
        Timer *best = NULL;
        UINT id;
        LPTIMECALLBACK proc;
        DWORD_PTR user;

        for (int i = 0; i < MAX_TIMERS; i++) {
            Timer *t = &timers[i];
            if (t->id && t->due_us <= end_us &&
                (!best || t->due_us < best->due_us || (t->due_us == best->due_us && t->id < best->id)))
                best = t;
        }
        if (!best)
            break;
        id = best->id;
        proc = best->proc;
        user = best->user;
        if (best->periodic)
            best->due_us += (uint64_t)best->delay_ms * 1000u;
        else
            memset(best, 0, sizeof(*best));
        proc(id, 0, user, 0, 0);
    }
}

static DWORD tick_count(void);

/* GDL_INTERPOLATE: the game's frame held back at a frame end is shown half
 * way to the next one. With the vblanks known, once the in-between frame is
 * up (vblank_frame). Without them on the live clock, half a period after the
 * frame end's picture went out (held_due): timed from the first tick count
 * the game reads in the frame, as before, it went out 29 ms after it in A1
 * and 5 ms before the next (the game reads the count 12 ms into the frame),
 * one picture on the screen a refresh and the other three at 120 Hz with
 * vsync off (LU #6). On the fixed clock, 17 of the game's 34 ticks after
 * the first tick count it reads in the next frame, where its wait starts. */
static DWORD mid_frame(DWORD ticks)
{
    if (vblank_paced) {
        /* With the vblanks known: once the in-between frame is up. */
        uint64_t now = gdl_clock_us();
        if (now >= mid_due_us) {
            mid_wait = 0;
            gdl_platform_mid_frame();
            /* Past the vblank after: the in-between frame missed its
             * vblank, so the held frame's swap waited for it. Where swaps
             * wait for their vblank (a Mac) the held frame's always does,
             * so this says nothing there. */
            if (SWAP_NO_VBLANK && gdl_clock_us() - mid_due_us > HELD_LATE_US)
                held_late++;
            if (!SWAP_NO_VBLANK)
                ticks = tick_count(); /* as below */
        }
        return ticks;
    }
    if (!gdl_config.fixed_clock) {
        if (gdl_clock_us() >= held_due()) {
            mid_wait = 0;
            gdl_platform_mid_frame();
            /* The count as it is now: the swap may have waited for its
             * vblank, and frame_sleep, going by the count from before it,
             * slept that much past the end of the game's wait. */
            ticks = tick_count();
        }
        return ticks;
    }
    if (mid_wait == 1) {
        mid_tick = ticks;
        mid_wait = 2;
    } else if (mid_wait == 2 && ticks - mid_tick >= GAME_FRAME_US / 2000u) {
        mid_wait = 0;
        gdl_platform_mid_frame();
    }
    return ticks;
}

void gdl_timer_mid_frame_now(void)
{
    if (gdl_config.interpolate && mid_wait) {
        mid_wait = 0;
        gdl_platform_mid_frame();
    }
}

/* GDL_FRAME_STATS=2: time spent spinning on the tick count (calls under
 * 0.5 ms apart: the game's 34-tick wait), so a frame's busy part is its
 * length less this. Read and cleared by gdl_tick_spin_take. */
static uint64_t spin_us, spin_last_us;

uint64_t gdl_tick_spin_take(void)
{
    uint64_t v = spin_us;
    spin_us = 0;
    return v;
}

static int frame_sleep(DWORD t);

/* When MBEndFrame's wait ends, for vblank_frame's tail: with the count on its
 * target. After a hitch the target can lag the count the frames keep, and
 * the wait then ends before the deadline. Going by the deadline alone, no
 * tail was seen: the lead stayed too short for the draws, every frame
 * missed its vblank and play stuck at 50 ms a frame until the next hitch.
 *
 * The held picture goes out by then at the latest. After a long frame the
 * count can stay a frame ahead of the target, so the wait is over as the
 * frame starts, before the held picture is due (mid_due_us). It never went
 * out, the next frame then had no picture in between, and as both count 34
 * a frame it stayed so: the Switch's Tower at 30 pictures a second. A
 * session's frame hold shows its own (net.c). */
static void note_wait_end(DWORD t, uint64_t now)
{
    if (vblank_paced && !wait_end_us && (now >= deadline_us || (wait_known && (int32_t)(t - wait_target) >= 0))) {
        wait_end_us = now;
        wait_end_rt_us = gdl_rt_frame_wait_us();
        if (!gdl_net_active())
            gdl_timer_mid_frame_now();
    }
}

/* The tick count as the game sees it, with GDL_INTERPOLATE's held frame
 * and the frame stats' spin measured. */
static DWORD tick_report(void)
{
    DWORD t = tick_count();
    {
        uint64_t now = gdl_clock_us();
        note_wait_end(t, now);
        if (spin_last_us && now - spin_last_us < 500)
            spin_us += now - spin_last_us;
        spin_last_us = now;
    }

    /* A netplay session runs the fixed clock, whose ticks race through the
     * wait: its frame hold shows the held frame instead, in real time. */
    return gdl_config.interpolate && mid_wait && !gdl_net_active() ? mid_frame(t) : t;
}

DWORD WINAPI GetTickCount(void)
{
    DWORD t = tick_report();

    /* After a sleep, the count as it is now. */
    if (frame_sleep(t))
        t = tick_report();
    return t;
}

/* GDL_FRAME_SLEEP: MBEndFrame's wait for its 34-tick frame spun on the tick
 * count, a whole core busy for the frame's idle part (0.8-0.9 of one on the
 * PC). Told the count it waits for (gdl_timer_frame_wait, from
 * src/game/patches.txt), the tick count sleeps until a margin before that
 * count comes, and the game's own loop spins the margin. A sleep ends
 * early for GDL_INTERPOLATE's held frame, which goes out from the tick
 * count half way (mid_frame). Only on the live clock: on the fixed clock
 * (tests, netplay) the count races through the wait, and a netplay frame's
 * hold already sleeps (net.c). Never on the Switch, whose frames keep to
 * its vblanks from the tick count (vblank_frame), or Android.
 *
 * The margin is the worst a sleep woke late lately plus SLEEP_PAD_US,
 * easing off SLEEP_EASE_US a sleep: a host whose sleeps run late (a busy
 * PC, a timer at 1 ms) spins more of the wait instead of ending frames
 * late. GDL_FRAME_SLEEP=0 spins the whole wait, as the game did. */
#if defined(__SWITCH__) || defined(__ANDROID__)
#define FRAME_SLEEP_DEFAULT 0
#else
#define FRAME_SLEEP_DEFAULT 1
#endif
#define SLEEP_START_US 1000u /* the margin before any sleep is seen */
#define SLEEP_PAD_US 300u
#define SLEEP_EASE_US 20u
/* A Mac's nanosleep from a process with no window (GDL_HEADLESS) wakes 4-7
 * ms late, timer coalescing for an app not in front: at 4 ms the frames
 * ran 37.3 ms (26.8 fps) in A1. Windowed it wakes within 2 ms and the
 * margin never gets near this. */
#ifdef __APPLE__
#define SLEEP_MARGIN_MAX_US 10000u
#else
#define SLEEP_MARGIN_MAX_US 4000u
#endif
#define SLEEP_MIN_US 200u    /* a sleep shorter than this isn't worth it */
#define SLEEP_LONGEST_US 50000u
static int sleep_env = -1, wait_armed;
static uint64_t sleep_worst_us = SLEEP_START_US, sleep_margin_us = SLEEP_START_US + SLEEP_PAD_US;
static uint64_t sleep_count, sleep_total_us;

void gdl_timer_frame_wait(uint32_t target)
{
    if (sleep_env < 0) {
        const char *e = SDL_getenv("GDL_FRAME_SLEEP");
        sleep_env = e ? SDL_atoi(e) > 0 : FRAME_SLEEP_DEFAULT;
    }
    test_hitch(0);
    wait_target = (DWORD)target;
    wait_known = !gdl_config.fixed_clock;
    wait_armed = sleep_env && wait_known;
    if (wait_known)
        note_wait_end(tick_count(), gdl_clock_us()); /* it may be over already */
}

void gdl_timer_sleep_stats(uint64_t *count, uint64_t *total_us, uint64_t *margin_us)
{
    *count = sleep_count;
    *total_us = sleep_total_us;
    *margin_us = sleep_margin_us;
}

/* When the live clock's tick count reaches target; 0 when it has.
 *
 * The ticks still to go are counted from the clock as read here. They were
 * counted from the count the caller had read just before: when a tick came
 * in between, the target was one too far. Under vsync that lay past the 34
 * the frame has, where the count holds to two periods, and the sleep ran on
 * for another period. The game's wait asks at every turn of its loop, so
 * many frames met it: 36 to 40 ms a frame on a Mac at 120 Hz. */
static int tick_due_us(DWORD target, uint64_t *due)
{
    uint64_t period = gdl_clock_vsync_us(), now = gdl_clock_us();
    int32_t d;

    if (!period) {
        d = (int32_t)(target - (DWORD)(now / 1000u));
        if (d <= 0)
            return 0;
        *due = (now / 1000u + (uint64_t)d) * 1000u;
        return 1;
    }
    {
        /* tick_count under vsync: the count is (vsync_game_us + the ramp
         * at e) / 1000, e from vsync_start_us; the ramp climbs to 34 ms
         * over the period less the lead, holds to two periods, then runs
         * with real time. */
        uint64_t lead_us = vblank_paced ? vsync_lead_us : VSYNC_LEAD_US;
        uint64_t lead = period > lead_us + VSYNC_MIN_RAMP_US ? period - lead_us : VSYNC_MIN_RAMP_US;
        uint64_t e = now > vsync_start_us ? now - vsync_start_us : 0;
        uint64_t game = vsync_game_us + gdl_vsync_game_lead_us(e, period, lead_us);
        uint64_t want, r;

        d = (int32_t)(target - (DWORD)(game / 1000u));
        if (d <= 0)
            return 0;
        want = (game / 1000u + (uint64_t)d) * 1000u;
        r = want > vsync_game_us ? want - vsync_game_us : 0;
        if (r <= GAME_FRAME_US)
            e = (r * lead + GAME_FRAME_US - 1) / GAME_FRAME_US;
        else
            e = 2 * period + (r - GAME_FRAME_US);
        *due = vsync_start_us + e;
    }
    return 1;
}

/* Sleeps toward the frame wait's count; returns 1 when it slept. */
static int frame_sleep(DWORD t)
{
    uint64_t due, cap, now, want, after, late;

    if (!wait_armed)
        return 0;
    if ((int32_t)(t - wait_target) >= 0 || gdl_config.fixed_clock) {
        wait_armed = 0;
        return 0;
    }
    if (!tick_due_us(wait_target, &due))
        return 0;
    /* GDL_INTERPOLATE: up for the held frame (mid_frame). */
    if (gdl_config.interpolate && mid_wait && !gdl_net_active()) {
        if (vblank_paced)
            cap = mid_due_us;
        else if (!gdl_config.fixed_clock)
            cap = (cap = held_wake()) ? cap : held_due();
        else if (mid_wait != 2 || !tick_due_us(mid_tick + GAME_FRAME_US / 2000u, &cap))
            cap = 0;
        if (cap && cap < due)
            due = cap;
    }
    now = gdl_clock_us();
    if (due < now + sleep_margin_us + SLEEP_MIN_US)
        return 0;
    want = due - sleep_margin_us - now;
    if (want > SLEEP_LONGEST_US)
        want = SLEEP_LONGEST_US;
    gdl_sleep_us(want);
    after = gdl_clock_us();
    late = after - now > want ? after - now - want : 0;
    sleep_worst_us = late > sleep_worst_us ? late
                     : sleep_worst_us > SLEEP_EASE_US ? sleep_worst_us - SLEEP_EASE_US
                                                      : 0;
    if (sleep_worst_us > SLEEP_MARGIN_MAX_US - SLEEP_PAD_US)
        sleep_worst_us = SLEEP_MARGIN_MAX_US - SLEEP_PAD_US;
    sleep_margin_us = sleep_worst_us + SLEEP_PAD_US;
    /* Waiting, as the frame stats count the spin. */
    spin_us += after - now;
    spin_last_us = after;
    sleep_count++;
    sleep_total_us += after - now;
    return 1;
}

/* tick_count's fixed-clock state: the frame it last counted in and the
 * count it gave. File statics so a rollback snapshot can hold them
 * (gdl_timer_sim_state). */
static uint64_t tick_last_frame = (uint64_t)-1, tick_last_ms;

static DWORD tick_count(void)
{
    uint64_t now = gdl_clock_us() / 1000u;

    if (!gdl_config.fixed_clock) {
        uint64_t period = gdl_clock_vsync_us();
        if (period) {
            /* With the vblanks known the frame starts at a vblank still to
             * come: the count holds until then. */
            uint64_t us = gdl_clock_us(), e = us > vsync_start_us ? us - vsync_start_us : 0;
            return (DWORD)((vsync_game_us + (vblank_paced ? gdl_vsync_game_lead_us(e, period, vsync_lead_us)
                                                          : gdl_vsync_game_us(e, period))) /
                           1000u);
        }
        return (DWORD)now;
    }
    /* The frame clock stands still within a frame, and the game busy-waits
     * on the tick count (the pad manager polls for 1000 ms at start). Each
     * further call in the same frame moves on 1 ms; the count never goes
     * back, and holds until the clock catches up. */
    if (gdl_clock_frame() == tick_last_frame)
        tick_last_ms = now > tick_last_ms + 1 ? now : tick_last_ms + 1;
    else
        tick_last_ms = now > tick_last_ms ? now : tick_last_ms;
    tick_last_frame = gdl_clock_frame();
    return (DWORD)tick_last_ms;
}

/* Waits on the sound side take no game time, in a netplay session or with
 * GDL_WAITS_FREE=1. The game spins on the tick count while a sound bank
 * loads or the music stream stops; on the fixed clock each call moves the
 * count on 1 ms, so how long the sound side took became game time, and the
 * sound side runs on each console's own mixer: two consoles in lockstep
 * could end a load with different clocks, then different seeds, a desync.
 * src/game/patches.txt brackets those loops; at the end the tick count goes
 * back to where it was, and the game reads it again at the next frame.
 *
 * GDL_WAIT_SPIN=N (tests): each such wait first spins N more times, as a
 * slower sound side would; with waits free the run must not change. */
static int waits_env = -1, wait_spin, hold_depth;
static uint64_t hold_frame, hold_ms;
static uint64_t wait_began_us; /* gdl_timer_wait_over */

static int waits_free(void)
{
    if (waits_env < 0) {
        /* One at a time: SDL_getenv may hand back the same buffer. */
        const char *e = SDL_getenv("GDL_WAITS_FREE");
        waits_env = e && SDL_atoi(e) > 0;
        e = SDL_getenv("GDL_WAIT_SPIN");
        wait_spin = e ? SDL_atoi(e) : 0;
    }
    return (waits_env || gdl_config.net) && gdl_config.fixed_clock;
}

void gdl_timer_wait_begin(void)
{
    int free_now = waits_free();
    if (free_now && hold_depth++ == 0) {
        hold_frame = tick_last_frame;
        hold_ms = tick_last_ms;
    }
    for (int i = 0; i < wait_spin; i++)
        tick_count();
    wait_began_us = gdl_clock_us();
}

int gdl_timer_wait_over(void)
{
    uint64_t now = gdl_clock_us();
    return !gdl_config.fixed_clock && now > wait_began_us && now - wait_began_us >= GDL_WAIT_LINES_US;
}

/* Rollback (src/game/rollback.c): a jump back to the main loop's top may
 * leave from inside a wait; none is open after it. */
void gdl_timer_wait_reset(void)
{
    hold_depth = 0;
}

void gdl_timer_wait_end(void)
{
    if (!waits_free() || !hold_depth)
        return;
    if (--hold_depth == 0) {
        tick_last_frame = hold_frame;
        tick_last_ms = hold_ms;
    }
}

/* Rollback (src/game/netstate.c): what the game sees of the timers and the
 * tick count on the fixed clock, copied out (restore 0) or back (1). In one
 * process only: the timers hold the game's callback pointers. Returns the
 * bytes it takes, or 0 when cap is too small. */
static void sim_copy(unsigned char **p, void *x, size_t n, int restore)
{
    if (restore)
        memcpy(x, *p, n);
    else
        memcpy(*p, x, n);
    *p += n;
}

size_t gdl_timer_sim_state(void *buf, size_t cap, int restore)
{
    size_t need = sizeof(timers) + sizeof(next_id) + sizeof(tick_last_frame) + sizeof(tick_last_ms);
    unsigned char *p = (unsigned char *)buf;

    if (cap < need)
        return 0;
    SDL_AtomicLock(&timer_lock);
    sim_copy(&p, timers, sizeof(timers), restore);
    sim_copy(&p, &next_id, sizeof(next_id), restore);
    SDL_AtomicUnlock(&timer_lock);
    sim_copy(&p, &tick_last_frame, sizeof(tick_last_frame), restore);
    sim_copy(&p, &tick_last_ms, sizeof(tick_last_ms), restore);
    return need;
}
