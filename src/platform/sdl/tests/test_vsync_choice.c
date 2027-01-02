/* What vsync makes of each display (platform.c's gdl_platform_set_vsync,
 * the table in docs/frame-pacing.md), and how a held picture gets to the
 * screen (gdl_platform_mid_frame). SDL's window and the render thread
 * answer as the test says: no window, no GL. */
#include "gdl_gamescope.h"
#include "gdl_loadstats.h"
#include "gdl_net.h"
#include "gdl_platform.h"
#include "gdl_rt.h"

#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../xdk/xapi/tests/check.h"

static int refresh;         /* the display's rate; 0 unknown, -1 no display mode */
static int accepts;         /* the longest swap interval the driver takes */
static int interval;        /* the one set last, */
static int released_first;  /* and whether the render thread had given the context back */
static int released;
static uint64_t lead;       /* gdl_vsync_lead_us: the vblanks pace the frames */
static int posted, posted_now;
static int behind;          /* gdl_vsync_behind: which start of it this is */
static int engaged = 1;
static unsigned char ended[64]; /* what the frame end gave the render thread */

#define SCREEN 1 /* the display the window is on */

static int fake_display_index(SDL_Window *w)
{
    (void)w;
    return SCREEN;
}

static int fake_display_mode(int display, SDL_DisplayMode *m)
{
    CHECK_EQ(display, SCREEN);
    memset(m, 0, sizeof(*m));
    m->refresh_rate = refresh;
    return refresh < 0 ? -1 : 0;
}

static int fake_swap_interval(int n)
{
    if (n > accepts)
        return SDL_SetError("EGL_BAD_PARAMETER");
    interval = n;
    released_first = released;
    return 0;
}

static void fake_drawable_size(SDL_Window *w, int *width, int *height)
{
    (void)w;
    *width = 1280;
    *height = 720;
}

static void fake_release(void)
{
    released = 1;
}

static int fake_engaged(void)
{
    return engaged;
}

static int fake_single(void)
{
    return behind == 3;
}

static int fake_behind(void)
{
    return behind;
}

static void fake_rt_frame(void (*fn)(void *), const void *arg, uint32_t n)
{
    (void)fn;
    CHECK(n <= sizeof(ended));
    memcpy(ended, arg, n);
}

static void fake_post(void (*fn)(void *), const void *arg, size_t n)
{
    (void)fn;
    (void)arg;
    (void)n;
    posted++;
}

static void fake_post_now(void (*fn)(void *), const void *arg, size_t n)
{
    (void)fn;
    (void)arg;
    (void)n;
    posted_now++;
}

static uint64_t fake_lead(void)
{
    return lead;
}

static int fake_gl_ready(void)
{
    return 1;
}

#ifdef __APPLE__
static int link_on; /* the display link (mac_vsync.c) */

static int fake_mac_start(SDL_Window *w)
{
    (void)w;
    link_on = 1;
    return 1;
}

static void fake_mac_stop(void)
{
    link_on = 0;
}

#define gdl_mac_vsync_start fake_mac_start
#define gdl_mac_vsync_stop fake_mac_stop
#endif

#define SDL_GetWindowDisplayIndex fake_display_index
#define SDL_GetCurrentDisplayMode fake_display_mode
#define SDL_GL_SetSwapInterval fake_swap_interval
#define SDL_GL_GetDrawableSize fake_drawable_size
#define gdl_rt_release fake_release
#define gdl_rt_engaged fake_engaged
#define gdl_rt_post fake_post
#define gdl_rt_post_now fake_post_now
#define gdl_vsync_lead_us fake_lead
#define gdl_vsync_behind fake_behind
#define gdl_vsync_single fake_single
#define gdl_rt_frame fake_rt_frame
#define gdl_gl_ready fake_gl_ready
#include "../platform.c"

/* The frame's length in microseconds vsync was turned on with, or 0. */
static uint64_t vsync(int on, int hz, int sixty)
{
    refresh = hz;
    gdl_config.interpolate = sixty;
    released = released_first = 0;
    interval = -1;
    return gdl_platform_set_vsync(on);
}

/* Each display shows a frame for the vblanks nearest the game's 34 ms, or
 * runs without vsync: 29.4 fps, never a speed the game doesn't have. */
static void displays(void)
{
    static const struct {
        int hz;
        unsigned period;
        int thirty, sixty; /* the swap interval, a frame's or half a frame's */
    } t[] = {
        {60, 33333, 2, 1},  {59, 33333, 2, 1}, /* 59.94 Hz, as Windows cuts it */
         {90, 33333, 3, 1}, {120, 33333, 4, 2}, {144, 34722, 5, 2},
        {180, 33333, 6, 3}, {240, 33333, 8, 4}, {360, 33333, 12, 6},
        /* No whole number of vblanks is near it. */
        {40, 0, 0, 0},      {50, 0, 0, 0},      {75, 0, 0, 0},     {100, 0, 0, 0},     {165, 0, 0, 0},
    };

    accepts = 100;
    for (size_t i = 0; i < sizeof(t) / sizeof(t[0]); i++)
        for (int sixty = 0; sixty < 2; sixty++) {
            CHECK_EQ(vsync(1, t[i].hz, sixty), t[i].period);
            CHECK_EQ(interval, sixty ? t[i].sixty : t[i].thirty);
            CHECK_EQ(gdl_clock_vsync_us(), t[i].period);
            CHECK(released_first); /* the interval is the context's */
#ifdef __APPLE__
            CHECK_EQ(link_on, t[i].period != 0);
#endif
        }
    /* A TV at 30 Hz, one vblank a frame: not enough for the two pictures
     * of 60 fps, which ran the game at half its speed. */
    CHECK_EQ(vsync(1, 30, 0), 33333);
    CHECK_EQ(interval, 1);
    CHECK_EQ(vsync(1, 30, 1), 0);
    CHECK_EQ(interval, 0);
    CHECK_EQ(gdl_clock_vsync_us(), 0);

    /* Off, and a display that doesn't say. */
    CHECK_EQ(vsync(1, 60, 1), 33333);
    CHECK_EQ(vsync(0, 60, 1), 0);
    CHECK_EQ(interval, 0);
    CHECK_EQ(gdl_clock_vsync_us(), 0);
    CHECK_EQ(vsync(1, 0, 1), 0);
    CHECK_EQ(interval, 0);
    CHECK_EQ(vsync(1, -1, 1), 0);
    CHECK_EQ(interval, 0);
}

/* The window moved to another display: its rate, only while vsync is on. */
static void another_screen(void)
{
    CHECK_EQ(vsync(1, 240, 0), 33333);
    CHECK_EQ(interval, 8);
    refresh = 60;
    vsync_screen_changed();
    CHECK_EQ(interval, 2);
    CHECK_EQ(gdl_clock_vsync_us(), 33333);
    interval = -1;
    vsync_screen_changed(); /* the same rate: nothing to do */
    CHECK_EQ(interval, -1);
    refresh = 50; /* no whole number of vblanks: off */
    vsync_screen_changed();
    CHECK_EQ(interval, 0);
    refresh = 144; /* and on again */
    vsync_screen_changed();
    CHECK_EQ(interval, 5);
    CHECK_EQ(vsync(0, 144, 0), 0);
    refresh = 60;
    interval = -1;
    vsync_screen_changed(); /* turned off, it stays off */
    CHECK_EQ(interval, -1);
}

/* A driver that takes no interval over 1 (an Adreno 740 at 120 Hz) keeps
 * vsync, the frame clock spacing the pictures: without it they came 5 and
 * 29 ms apart (LU #6). One that takes none runs without. */
static void drivers(void)
{
    accepts = 1;
    CHECK_EQ(vsync(1, 120, 1), 33333);
    CHECK_EQ(interval, 1);
    CHECK_EQ(gdl_clock_vsync_us(), 33333);
    CHECK_EQ(vsync(1, 120, 0), 33333);
    CHECK_EQ(interval, 1);
    accepts = 0;
    CHECK_EQ(vsync(1, 120, 1), 0);
    CHECK_EQ(interval, 0);
    CHECK_EQ(gdl_clock_vsync_us(), 0);
    CHECK_EQ(vsync(1, 60, 1), 0);
    CHECK_EQ(interval, 0);
    accepts = 100;
}

/* A session's frames (session_leaves_out): n of them, every `every`th
 * taking odd; how many pictures were left out. */
static int late_run(SessionLate *s, int n, unsigned us, int every, unsigned odd, unsigned waited)
{
    int out = 0;
    for (int i = 1; i <= n; i++)
        out += session_leaves_out(s, every && i % every == 0 ? odd : us, waited);
    return out;
}

static void session_late(void)
{
    SessionLate s = {0, 0};

    /* On the pace, and frames that only come unevenly. */
    CHECK_EQ(late_run(&s, 600, 34000, 0, 0, 20000), 0);
    CHECK_EQ(late_run(&s, 600, 26000, 2, 42000, 20000), 0);
    /* Slow because of another console, the network or the game's own work:
     * the render thread was done. */
    CHECK_EQ(late_run(&s, 600, 40000, 0, 0, 500), 0);
    CHECK_EQ(s.late_us, 0);
    /* A load. */
    CHECK_EQ(session_leaves_out(&s, 900000, 20000), 0);
    CHECK_EQ(s.late_us, 0);
    /* The Tower after a death: a frame of 50 or 64 ms now and then. One
     * picture, and none once the time is made up. */
    CHECK_EQ(session_leaves_out(&s, 50000, 20000), 1);
    CHECK_EQ(session_leaves_out(&s, 33000, 20000), 0);
    CHECK_EQ(session_leaves_out(&s, 20000, 2000), 0);
    CHECK_EQ(session_leaves_out(&s, 33000, 20000), 0);
    /* Never two in a row, however late. */
    CHECK_EQ(late_run(&s, 100, 50000, 0, 0, 20000), 50);
    CHECK_EQ(s.late_us, 2 * SESSION_FRAME_US);

    /* Outside a session, or without pictures in between, never. */
    gdl_config.interpolate = 1;
    CHECK_EQ(session_single(), 0);
}

/* The held picture goes to the render thread once a frame: at once where
 * nothing else spaces it from the next (vsync off, a phone, a PC), with the
 * frame end's batch where the vblanks do. */
static void held_picture(void)
{
    gdl_config.interpolate = 1;
    have_gl_thread = 1;
    gl_thread = SDL_ThreadID();
    lead = 0;
    mid_posted = 0;
    gdl_platform_mid_frame();
    CHECK_EQ(posted_now, 1);
    CHECK_EQ(posted, 0);
    gdl_platform_mid_frame();
    CHECK_EQ(posted_now, 1);
    lead = 3000;
    mid_posted = 0; /* the next frame's */
    gdl_platform_mid_frame();
    gdl_platform_mid_frame();
    CHECK_EQ(posted_now, 1);
    CHECK_EQ(posted, 1);

    /* None of a frame that isn't shown (a rollback's replay, a console
     * catching up), with 30 fps set, or from another thread (the music's
     * looks at the count). */
    mid_posted = 0;
    gdl_frame_replaying = 1;
    gdl_platform_mid_frame();
    gdl_frame_replaying = 0;
    gdl_frame_unshown = 1;
    gdl_platform_mid_frame();
    gdl_frame_unshown = 0;
    gdl_config.interpolate = 0;
    gdl_platform_mid_frame();
    gdl_config.interpolate = 1;
    gl_thread = SDL_ThreadID() + 1;
    gdl_platform_mid_frame();
    CHECK_EQ(posted_now, 1);
    CHECK_EQ(posted, 1);
    gl_thread = SDL_ThreadID();
    gdl_platform_mid_frame();
    CHECK_EQ(posted, 2);
}

/* The render thread answers for the start it was given by number (timer.c's
 * note_late): with a 1 for every start, only a program's first ever ended. */
static void which_start(void)
{
    FrameGl f;

    for (behind = 0; behind < 4; behind++) {
        gdl_platform_end_frame();
        memcpy(&f, ended, sizeof(f));
        CHECK_EQ(f.behind, behind);
        CHECK_EQ(f.single, behind == 3);
    }
    behind = 0;
}

int main(void)
{
    int dummy = 0;

    /* Never followed: every call that would is the test's. */
    window = (SDL_Window *)(void *)&dummy;
    gl_context = (SDL_GLContext)&dummy;
    displays();
    another_screen();
    drivers();
    session_late();
    held_picture();
    which_start();
    return check_result("platform_vsync");
}
