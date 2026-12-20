/* XAPI timer: timeSetEvent, timeKillEvent and GetTickCount on the frame
 * clock (docs/xapi.md). */
#include "gdl_net.h"
#include "gdl_platform.h"
#include "xdk/xapi.h"

#include <SDL.h>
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
static int vblank_paced;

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

/* The clock skipped us (a freeze, platform.c): the frame's times move back
 * with it. Left as they were, the next frame starts a skip's length in the
 * future and its tick count holds that long; the game's wait for it then
 * reads as another freeze, and so on: on the Switch with the render thread,
 * after the first load, about a second a frame. */
void gdl_timer_clock_skipped(uint64_t us)
{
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
         * short of the deadline and no tail is seen. */
        if (SWAP_NO_VBLANK && wait_end_us && now > wait_end_us && now - wait_end_us < period) {
            uint64_t tail = now - wait_end_us, most = period - MID_AFTER_US - VSYNC_MIN_RAMP_US;
            tail_us = tail > tail_us ? tail : tail_us > 50u ? tail_us - 50u : 0;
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
    vsync_start_us = gdl_vsync_next_vblank(now + VSYNC_GRACE_US, vblank, display);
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
    mid_due_us = vsync_start_us + MID_AFTER_US;
    vblank_paced = 1;
    return 1;
}

void gdl_timer_frame(void)
{
    uint64_t end_us;

    mid_wait = 1;
    mid_end_us = gdl_clock_us();
    mid_end_frame = gdl_clock_frame();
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
        }
        return ticks;
    }
    if (!gdl_config.fixed_clock) {
        if (gdl_clock_us() >= held_due()) {
            mid_wait = 0;
            gdl_platform_mid_frame();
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

static DWORD tick_count(void);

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

/* The tick count as the game sees it, with GDL_INTERPOLATE's held frame
 * and the frame stats' spin measured. */
static DWORD tick_report(void)
{
    DWORD t = tick_count();
    {
        uint64_t now = gdl_clock_us();
        if (vblank_paced && !wait_end_us && now >= deadline_us)
            wait_end_us = now;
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
static DWORD wait_target;
static uint64_t sleep_worst_us = SLEEP_START_US, sleep_margin_us = SLEEP_START_US + SLEEP_PAD_US;
static uint64_t sleep_count, sleep_total_us;

void gdl_timer_frame_wait(uint32_t target)
{
    if (sleep_env < 0) {
        const char *e = SDL_getenv("GDL_FRAME_SLEEP");
        sleep_env = e ? SDL_atoi(e) > 0 : FRAME_SLEEP_DEFAULT;
    }
    wait_target = (DWORD)target;
    wait_armed = sleep_env && !gdl_config.fixed_clock;
}

void gdl_timer_sleep_stats(uint64_t *count, uint64_t *total_us, uint64_t *margin_us)
{
    *count = sleep_count;
    *total_us = sleep_total_us;
    *margin_us = sleep_margin_us;
}

/* When the live clock's tick count reaches target, cur being the count
 * now; 0 when it can't say. */
static int tick_due_us(DWORD cur, DWORD target, uint64_t *due)
{
    int32_t d = (int32_t)(target - cur);
    uint64_t period = gdl_clock_vsync_us(), now = gdl_clock_us();

    if (d <= 0)
        return 0;
    if (!period) {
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
        uint64_t want = (game / 1000u + (uint64_t)d) * 1000u;
        uint64_t r = want > vsync_game_us ? want - vsync_game_us : 0;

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
    if (!tick_due_us(t, wait_target, &due))
        return 0;
    /* GDL_INTERPOLATE: up for the held frame (mid_frame). */
    if (gdl_config.interpolate && mid_wait && !gdl_net_active()) {
        if (vblank_paced)
            cap = mid_due_us;
        else if (!gdl_config.fixed_clock)
            cap = (cap = held_wake()) ? cap : held_due();
        else if (mid_wait != 2 || !tick_due_us(t, mid_tick + GAME_FRAME_US / 2000u, &cap))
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
