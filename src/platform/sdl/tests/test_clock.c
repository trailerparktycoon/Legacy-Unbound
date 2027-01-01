/* The game's clock (src/platform/sdl/clock.c) on a performance counter the
 * test moves by hand: the live clock at each host's counter rate, a pause
 * (HOME, sleep) and a skipped freeze taken out of it, the fixed clock's
 * exact frame starts, and the display's vblanks on its scale. */
#include "gdl_platform.h"

#include <SDL.h>
#include <stdio.h>

#include "../../xdk/xapi/tests/check.h"

static uint64_t counter, frequency;

static uint64_t fake_counter(void)
{
    return counter;
}

static uint64_t fake_frequency(void)
{
    return frequency;
}

#define SDL_GetPerformanceCounter fake_counter
#define SDL_GetPerformanceFrequency fake_frequency
#include "../clock.c"

/* SDL's counter rates: Windows 10 MHz, Linux and Android 1 GHz, a Mac with
 * Apple silicon 24 MHz and the Switch 19.2 MHz. */
static const uint64_t rates[] = {10000000u, 1000000000u, 24000000u, 19200000u};
#define NRATES (sizeof(rates) / sizeof(rates[0]))

/* us microseconds go by on the host. */
static void pass(uint64_t us)
{
    counter += us * (frequency / 100000u) / 10u;
}

static void start(uint64_t rate, int fixed)
{
    frequency = rate;
    counter = 123456789012u; /* the host has been up for a while */
    gdl_clock_forget_vblank();
    gdl_clock_set_frame_us(0);
    gdl_clock_init(fixed);
}

/* Microseconds since the start, at every host's rate. */
static void live(void)
{
    for (size_t i = 0; i < NRATES; i++) {
        start(rates[i], 0);
        CHECK_EQ(gdl_clock_us(), 0);
        pass(34000);
        CHECK_EQ(gdl_clock_us(), 34000);
        /* Frames don't move it, only time does. */
        gdl_clock_advance_frame();
        CHECK_EQ(gdl_clock_us(), 34000);
        CHECK_EQ(gdl_clock_frame(), 1);
        /* Four hours on, still to the microsecond. */
        pass(4 * 3600u * (uint64_t)1000000u);
        CHECK_EQ(gdl_clock_us(), 4 * 3600u * (uint64_t)1000000u + 34000u);
        /* A new start (a netplay session begins or ends) counts from 0. */
        gdl_clock_init(0);
        CHECK_EQ(gdl_clock_us(), 0);
        CHECK_EQ(gdl_clock_frame(), 0);
    }
}

/* A long session goes on: at 1 GHz the clock fell back to 0 after 5 hours
 * and 7 minutes, at 24 MHz after nine days. */
static void days_long(void)
{
    const uint64_t hour = 3600u * (uint64_t)1000000u;

    for (size_t i = 0; i < NRATES; i++) {
        uint64_t us = 0, last = 0;
        unsigned back = 0;

        start(rates[i], 0);
        for (int h = 0; h < 30 * 24; h++) {
            pass(hour);
            back += gdl_clock_us() < last;
            last = gdl_clock_us();
        }
        CHECK_EQ(back, 0);
        CHECK_EQ(gdl_clock_us(), 30 * 24 * hour);
        gdl_clock_note_vblank();
        pass(5000);
        CHECK_EQ(gdl_clock_last_vblank_us(&us), 1);
        CHECK_EQ(us, 30 * 24 * hour);
        /* A month asleep is taken out of it in one piece. */
        pass(30 * 24 * hour);
        gdl_clock_skip_us(30 * 24 * hour);
        CHECK_EQ(gdl_clock_us(), 30 * 24 * hour + 5000);
    }
}

/* HOME and sleep on the Switch: the clock stands still until the game has
 * focus again, then goes on from where it was, with no long frame. */
static void paused(void)
{
    for (size_t i = 0; i < NRATES; i++) {
        start(rates[i], 0);
        pass(1000000);
        gdl_clock_pause();
        pass(500000);
        CHECK_EQ(gdl_clock_us(), 1000000);
        /* A second pause keeps the first one's time (focus lost, then
         * asleep). */
        gdl_clock_pause();
        pass(7500000);
        CHECK_EQ(gdl_clock_us(), 1000000);
        gdl_clock_resume();
        CHECK_EQ(gdl_clock_us(), 1000000);
        /* A second resume takes nothing more out. */
        pass(20000);
        gdl_clock_resume();
        CHECK_EQ(gdl_clock_us(), 1020000);
        /* Another pause adds to the first. */
        gdl_clock_pause();
        pass(3000000);
        gdl_clock_resume();
        pass(10);
        CHECK_EQ(gdl_clock_us(), 1020010);
        /* A session started while paused runs. */
        gdl_clock_pause();
        gdl_clock_init(0);
        pass(34000);
        CHECK_EQ(gdl_clock_us(), 34000);
    }
}

/* A freeze found afterwards (platform.c's check_freeze): all of it but a
 * frame comes out of the clock, which never reads less than before it. */
static void skipped(void)
{
    for (size_t i = 0; i < NRATES; i++) {
        uint64_t before, freeze = 3600u * (uint64_t)1000000u; /* an hour asleep */
        start(rates[i], 0);
        pass(1000000);
        before = gdl_clock_us();
        pass(freeze);
        gdl_clock_skip_us(freeze - 1000000u / GDL_FRAME_RATE);
        CHECK_EQ(gdl_clock_us(), before + 1000000u / GDL_FRAME_RATE);
        pass(34000);
        CHECK_EQ(gdl_clock_us(), before + 1000000u / GDL_FRAME_RATE + 34000);
    }
}

/* The fixed clock (tests, netplay): a frame's start is exact however many
 * have gone by, so an hour of frames is an hour and two consoles agree. */
static void fixed(void)
{
    uint64_t f, last = 0;
    unsigned uneven = 0;

    start(rates[0], 1);
    CHECK_EQ(gdl_clock_us(), 0);
    pass(50000); /* real time doesn't move it */
    CHECK_EQ(gdl_clock_us(), 0);
    for (f = 0; f < 60u * 3600u; f++) {
        uint64_t step;
        gdl_clock_advance_frame();
        step = gdl_clock_us() - last;
        uneven += step != 16666u && step != 16667u;
        last = gdl_clock_us();
    }
    CHECK_EQ(uneven, 0);
    CHECK_EQ(gdl_clock_us(), 3600u * (uint64_t)1000000u);
    /* Neither a pause nor a skip moves it: a console put to sleep in a
     * session keeps the others' time. */
    gdl_clock_pause();
    pass(1000000);
    gdl_clock_skip_us(1000);
    CHECK_EQ(gdl_clock_us(), 3600u * (uint64_t)1000000u);
    gdl_clock_resume();
    /* Rollback goes back to a snapshot's frame and its time. */
    gdl_clock_set_frame(1000);
    CHECK_EQ(gdl_clock_frame(), 1000);
    CHECK_EQ(gdl_clock_us(), 16666666);
    /* Netplay's own step, the game's 34 ms. */
    gdl_clock_init(1);
    gdl_clock_set_frame_us(34000);
    CHECK_EQ(gdl_clock_frame_us(), 34000);
    for (f = 0; f < 1000; f++)
        gdl_clock_advance_frame();
    CHECK_EQ(gdl_clock_us(), 34000000);
    CHECK_EQ(gdl_clock_frame_start_us(1001), 34034000);
    gdl_clock_set_frame_us(0);
}

/* The display's vblanks, stamped by another thread, on the game's clock. */
static void vblanks(void)
{
    for (size_t i = 0; i < NRATES; i++) {
        uint64_t us = 7, at;

        start(rates[i], 0);
        pass(100000);
        CHECK_EQ(gdl_clock_last_vblank_us(&us), 0); /* none seen yet */
        CHECK_EQ(us, 7);
        gdl_clock_note_vblank();
        pass(5000);
        CHECK_EQ(gdl_clock_last_vblank_us(&us), 1);
        CHECK_EQ(us, 100000);
        /* A Mac gives the vblank's own time, before its callback ran. */
        at = counter;
        pass(700);
        gdl_clock_note_vblank_at(at);
        CHECK_EQ(gdl_clock_last_vblank_us(&us), 1);
        CHECK_EQ(us, 105000);

        /* One from before a pause that moved the clock's start past it has
         * no time on the clock: there is none until the next, never one
         * ages ahead. */
        pass(300);
        gdl_clock_pause();
        CHECK_EQ(gdl_clock_last_vblank_us(&us), 0);
        pass(2000000);
        gdl_clock_resume();
        us = 7;
        CHECK_EQ(gdl_clock_last_vblank_us(&us), 0);
        CHECK_EQ(us, 7);
        pass(1000);
        gdl_clock_note_vblank();
        CHECK_EQ(gdl_clock_last_vblank_us(&us), 1);
        CHECK_EQ(us, gdl_clock_us());
        /* The same after a freeze is skipped. */
        pass(2000000);
        gdl_clock_skip_us(2000000);
        CHECK_EQ(gdl_clock_last_vblank_us(&us), 0);
        gdl_clock_note_vblank();
        CHECK_EQ(gdl_clock_last_vblank_us(&us), 1);
        CHECK_EQ(us, gdl_clock_us());

        /* The display link stopped (vsync turned off). */
        gdl_clock_forget_vblank();
        CHECK_EQ(gdl_clock_last_vblank_us(&us), 0);
        /* The fixed clock isn't on the display's time. */
        gdl_clock_init(1);
        gdl_clock_note_vblank();
        CHECK_EQ(gdl_clock_last_vblank_us(&us), 0);
    }
    gdl_clock_forget_vblank();
}

int main(void)
{
    live();
    days_long();
    paused();
    skipped();
    fixed();
    vblanks();
    return check_result("platform_clock");
}
