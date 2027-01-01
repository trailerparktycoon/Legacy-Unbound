#include "gdl_platform.h"

#include <SDL.h>

static int clock_fixed;
static uint64_t vsync_us;
static uint64_t frames;
static uint64_t start_count;
static uint64_t paused_at; /* the counter when paused, or 0 */
static uint64_t step_us;   /* gdl_clock_set_frame_us, or 0 for 1/60 s */
/* The performance counter at the display's last vblank (0 for none yet),
 * written by the vblank thread (nx_vsync.c) and read by the frame. */
static uint64_t vblank_count;
static SDL_SpinLock vblank_lock;

void gdl_clock_init(int fixed)
{
    clock_fixed = fixed;
    frames = 0;
    paused_at = 0;
    start_count = SDL_GetPerformanceCounter();
}

uint64_t gdl_clock_frame(void)
{
    return frames;
}

void gdl_clock_set_frame_us(uint64_t us)
{
    step_us = us;
}

uint64_t gdl_clock_frame_us(void)
{
    return step_us;
}

uint64_t gdl_clock_frame_start_us(uint64_t frame)
{
    /* Exact 1/60 s steps, with no drift from rounding, or the set step. */
    return step_us ? frame * step_us : frame * 1000000u / GDL_FRAME_RATE;
}

/* a * b / c, whole seconds apart from the rest: a counter at 1 GHz (Linux,
 * Android) times 1000000 passes 64 bits after 5 hours and 7 minutes, and
 * the clock fell back to 0. Under vsync the tick count then held until it
 * was back where it had been: the game stood still. */
static uint64_t scale(uint64_t a, uint64_t b, uint64_t c)
{
    return a / c * b + a % c * b / c;
}

uint64_t gdl_clock_us(void)
{
    if (clock_fixed)
        return gdl_clock_frame_start_us(frames);
    return gdl_ticks_us((paused_at ? paused_at : SDL_GetPerformanceCounter()) - start_count,
                        SDL_GetPerformanceFrequency());
}

void gdl_clock_advance_frame(void)
{
    frames++;
}

/* Rollback (src/game/netstate.c): back to a frame a snapshot was taken at. */
void gdl_clock_set_frame(uint64_t frame)
{
    frames = frame;
}

void gdl_clock_pause(void)
{
    if (!paused_at)
        paused_at = SDL_GetPerformanceCounter();
}

void gdl_clock_resume(void)
{
    if (paused_at) {
        start_count += SDL_GetPerformanceCounter() - paused_at;
        paused_at = 0;
    }
}

void gdl_clock_skip_us(uint64_t us)
{
    start_count += scale(us, SDL_GetPerformanceFrequency(), 1000000u);
}

void gdl_clock_set_vsync(uint64_t period_us)
{
    vsync_us = period_us;
}

uint64_t gdl_clock_vsync_us(void)
{
    return vsync_us;
}

void gdl_clock_note_vblank(void)
{
    uint64_t now = SDL_GetPerformanceCounter();

    SDL_AtomicLock(&vblank_lock);
    vblank_count = now;
    SDL_AtomicUnlock(&vblank_lock);
}

void gdl_clock_note_vblank_at(uint64_t count)
{
    SDL_AtomicLock(&vblank_lock);
    vblank_count = count;
    SDL_AtomicUnlock(&vblank_lock);
}

static uint64_t vblank_interval_us;

void gdl_clock_set_vblank_interval_us(uint64_t us)
{
    vblank_interval_us = us;
}

uint64_t gdl_clock_vblank_interval_us(void)
{
    return vblank_interval_us;
}

void gdl_clock_forget_vblank(void)
{
    SDL_AtomicLock(&vblank_lock);
    vblank_count = 0;
    SDL_AtomicUnlock(&vblank_lock);
}

int gdl_clock_last_vblank_us(uint64_t *us)
{
    uint64_t c;

    SDL_AtomicLock(&vblank_lock);
    c = vblank_count;
    SDL_AtomicUnlock(&vblank_lock);
    /* None yet, the fixed clock, or one from before a pause or a skip
     * moved the clock's start past it. */
    if (!c || clock_fixed || paused_at || c < start_count)
        return 0;
    *us = gdl_ticks_us(c - start_count, SDL_GetPerformanceFrequency());
    return 1;
}
