/* The display's vblanks, for the frame clock under vsync. A
 * Switch swap doesn't wait for the vblank, so the frame end alone says
 * nothing about where the screen is in its refresh; a thread here waits on
 * the display's vsync event and stamps each vblank on the clock
 * (gdl_clock_note_vblank), and timer.c lines each frame up with them.
 *
 * libnx's default window already holds the "Default" display, and a second
 * open of it is refused (2114-0009), so this opens the one under it: the
 * console's own screen ("Internal") handheld, the TV ("External") docked,
 * again at each docking change. docs/switch.md, "Frame pacing". */
#include "nx_platform.h"

#include "gdl_platform.h"

#include <switch.h>

#include <stdio.h>
#include <stdlib.h>

static ViDisplay display;
static Event vsync_event;
static Thread thread;
static volatile int running;
static int state; /* 0 not started, 1 running, -1 failed or stopped */
static int wanted, at_exit;

static void vsync_loop(void *arg)
{
    (void)arg;
    while (running) {
        /* A timeout lets the stop be seen without a vblank. */
        if (R_SUCCEEDED(eventWait(&vsync_event, 100000000ull)))
            gdl_clock_note_vblank();
    }
}

static int start(void)
{
    const char *name = gdl_nx_docked() ? "External" : "Internal";
    Result rc;

    state = -1;
    rc = viInitialize(ViServiceType_Default);
    if (R_FAILED(rc)) {
        fprintf(stderr, "gdl: vblanks unseen: viInitialize 0x%x\n", (unsigned)rc);
        return 0;
    }
    rc = viOpenDisplay(name, &display);
    if (R_SUCCEEDED(rc)) {
        rc = viGetDisplayVsyncEvent(&display, &vsync_event);
        if (R_FAILED(rc))
            viCloseDisplay(&display);
    }
    if (R_FAILED(rc)) {
        fprintf(stderr, "gdl: vblanks unseen: display %s 0x%x\n", name, (unsigned)rc);
        viExit();
        return 0;
    }
    running = 1;
    /* Above the game's own threads (0x2C), so a stamp is late by little
     * more than the wake-up. */
    rc = threadCreate(&thread, vsync_loop, NULL, NULL, 0x4000, 0x2B, -2);
    if (R_SUCCEEDED(rc)) {
        rc = threadStart(&thread);
        if (R_FAILED(rc))
            threadClose(&thread);
    }
    if (R_FAILED(rc)) {
        fprintf(stderr, "gdl: vblanks unseen: thread 0x%x\n", (unsigned)rc);
        running = 0;
        eventClose(&vsync_event);
        viCloseDisplay(&display);
        viExit();
        return 0;
    }
    state = 1;
    fprintf(stderr, "gdl: frames paced by the %s display's vblanks\n", name);
    return 1;
}

int gdl_nx_vsync_start(void)
{
    if (!at_exit) {
        /* hbmenu runs the next NRO in this process: the thread mustn't
         * outlive this one, however it exits. */
        atexit(gdl_nx_vsync_stop);
        at_exit = 1;
    }
    wanted = 1;
    return state > 0 || (state == 0 && start());
}

void gdl_nx_vsync_stop(void)
{
    if (state > 0) {
        running = 0;
        threadWaitForExit(&thread);
        threadClose(&thread);
        eventClose(&vsync_event);
        gdl_clock_forget_vblank();
        viCloseDisplay(&display);
        viExit();
    }
    state = 0;
    wanted = 0;
}

void gdl_nx_vsync_mode_changed(void)
{
    if (!wanted)
        return;
    gdl_nx_vsync_stop();
    gdl_nx_vsync_start();
}

int gdl_nx_two_waiting(int *interval)
{
    NWindow *w = nwindowGetDefault();

    *interval = (int)w->swap_interval;
    return nwindowIsConsumerRunningBehind(w);
}
