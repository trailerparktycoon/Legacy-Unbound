/* XAPI timer: timeSetEvent, timeKillEvent and GetTickCount on the frame
 * clock (docs/xapi.md). */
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
 * frame's first tick count is in mid_tick, 0 once its held frame is shown. */
static int mid_wait;
static DWORD mid_tick;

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

uint64_t gdl_vsync_next_vblank(uint64_t now_us, uint64_t vblank_us, uint64_t interval_us)
{
    if (!interval_us)
        return now_us;
    if (vblank_us > now_us)
        return vblank_us - (vblank_us - now_us - 1) / interval_us * interval_us;
    return vblank_us + ((now_us - vblank_us) / interval_us + 1) * interval_us;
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
         * frame goes out during the wait. */
        if (wait_end_us && now > wait_end_us && now - wait_end_us < period) {
            uint64_t tail = now - wait_end_us, most = period - MID_AFTER_US - VSYNC_MIN_RAMP_US;
            tail_us = tail > tail_us ? tail : tail_us > 50u ? tail_us - 50u : 0;
            vsync_lead_us = tail_us + VSYNC_LEAD_MARGIN_US;
            if (vsync_lead_us < VSYNC_LEAD_US)
                vsync_lead_us = VSYNC_LEAD_US;
            if (vsync_lead_us > most)
                vsync_lead_us = most;
        }
    }
    /* The display's own refresh, half the period under GDL_INTERPOLATE
     * and with it off alike (the period is two of them). */
    display = period / 2;
    vsync_start_us = gdl_vsync_next_vblank(now + VSYNC_GRACE_US, vblank, display);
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
    if (!gdl_config.fixed_clock) {
        uint64_t period = gdl_clock_vsync_us();
        if (period) {
            uint64_t now = gdl_clock_us(), elapsed;

            if (vblank_frame(now, period))
                return;
            vblank_paced = 0;
            elapsed = now > vsync_start_us ? now - vsync_start_us : 0;
            vsync_game_us += gdl_vsync_game_us(elapsed, period);
            /* GDL_INTERPOLATE: the in-between frame is drawn after the
             * game's wait and before the frame-end swap, and on the Switch
             * a swap doesn't wait for the vblank, so timing the next wait
             * from now ran every frame that much long (36.5 ms in A1). The
             * next frame starts one period after this one was due instead,
             * unless it came over two periods late. The same on the Switch
             * without it, should the vblanks go unseen: a frame of one to
             * two periods counts as 34 ticks whatever its length, so a
             * frame end that drifts late (A1 at 38.5 ms after a load) would
             * stay late, with no swap there to pull it back. */
            if ((gdl_config.interpolate || SWAP_NO_VBLANK) && vsync_start_us && elapsed < 2 * period &&
                elapsed >= period)
                vsync_start_us += period; /* never into the future: elapsed >= period */
            else
                vsync_start_us = now;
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
 * a frame (17 of the game's 34 ticks) after the first tick count the game
 * reads in the next frame, which is where its 34-tick wait starts. */
static DWORD mid_frame(DWORD ticks)
{
    if (vblank_paced) {
        /* With the vblanks known: once the in-between frame is up. */
        uint64_t now = gdl_clock_us();
        if (now >= mid_due_us) {
            mid_wait = 0;
            gdl_platform_mid_frame();
            /* Past the vblank after: the in-between frame missed its
             * vblank, so the held frame's swap waited for it. */
            if (gdl_clock_us() - mid_due_us > HELD_LATE_US)
                held_late++;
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

DWORD WINAPI GetTickCount(void)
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

    return gdl_config.interpolate && mid_wait ? mid_frame(t) : t;
}

static DWORD tick_count(void)
{
    static uint64_t last_frame = (uint64_t)-1, last_ms;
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
    if (gdl_clock_frame() == last_frame)
        last_ms = now > last_ms + 1 ? now : last_ms + 1;
    else
        last_ms = now > last_ms ? now : last_ms;
    last_frame = gdl_clock_frame();
    return (DWORD)last_ms;
}
