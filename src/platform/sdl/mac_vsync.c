/* The display's vblanks on a Mac, for the frame clock under vsync, as
 * nx_vsync.c gives them on the Switch. Without them the frame clock times
 * each frame from its swap's return, out of step with the display, and a
 * held frame swapped just after its vblank cost a frame two more (50 ms at
 * 120 Hz, 10 to 30 in 600 frames in A1). A CVDisplayLink calls back once a
 * refresh with the time of the vblank just past, on mach_absolute_time's
 * scale, which is SDL's performance counter on a Mac, so the stamp is the
 * vblank's own and not the callback's wake-up. docs/macos.md, "On
 * screen". */
#include "gdl_platform.h"

#include <ApplicationServices/ApplicationServices.h>
#include <CoreVideo/CoreVideo.h>
#include <SDL.h>

#include <stdio.h>

/* CVDisplayLink is deprecated from macOS 15 for CADisplayLink, which needs
 * an NSView or NSScreen (Objective-C); it still works, and is C. */
#pragma clang diagnostic ignored "-Wdeprecated-declarations"

static CVDisplayLinkRef display_link;

static CVReturn on_vblank(CVDisplayLinkRef l, const CVTimeStamp *now, const CVTimeStamp *out, CVOptionFlags in,
                          CVOptionFlags *flags, void *user)
{
    (void)l;
    (void)out;
    (void)in;
    (void)flags;
    (void)user;
    if (now->flags & kCVTimeStampHostTimeValid)
        gdl_clock_note_vblank_at(now->hostTime);
    else
        gdl_clock_note_vblank();
    return kCVReturnSuccess;
}

/* The display under the window's centre. */
static CGDirectDisplayID window_display(SDL_Window *win)
{
    CGDirectDisplayID id;
    uint32_t n = 0;
    int x, y, w, h;

    SDL_GetWindowPosition(win, &x, &y);
    SDL_GetWindowSize(win, &w, &h);
    if (CGGetDisplaysWithPoint(CGPointMake(x + w / 2, y + h / 2), 1, &id, &n) == kCGErrorSuccess && n == 1)
        return id;
    return CGMainDisplayID();
}

int gdl_mac_vsync_start(SDL_Window *win)
{
    CGDirectDisplayID id;
    CVTime t;

    if (display_link)
        return 1;
    id = window_display(win);
    if (CVDisplayLinkCreateWithCGDisplay(id, &display_link) != kCVReturnSuccess) {
        display_link = NULL;
        fprintf(stderr, "gdl: vblanks unseen: no display link\n");
        return 0;
    }
    /* The refresh, for the clock's vblank grid (the frame period is a whole
     * number of them: four at 120 Hz). */
    t = CVDisplayLinkGetNominalOutputVideoRefreshPeriod(display_link);
    if (!(t.flags & kCVTimeIsIndefinite) && t.timeScale > 0 && t.timeValue > 0)
        gdl_clock_set_vblank_interval_us((uint64_t)t.timeValue * 1000000u / (uint64_t)t.timeScale);
    CVDisplayLinkSetOutputCallback(display_link, on_vblank, NULL);
    if (CVDisplayLinkStart(display_link) != kCVReturnSuccess) {
        CVDisplayLinkRelease(display_link);
        display_link = NULL;
        gdl_clock_set_vblank_interval_us(0);
        fprintf(stderr, "gdl: vblanks unseen: the display link didn't start\n");
        return 0;
    }
    fprintf(stderr, "gdl: frames paced by display %u's vblanks\n", (unsigned)id);
    return 1;
}

void gdl_mac_vsync_stop(void)
{
    if (!display_link)
        return;
    CVDisplayLinkStop(display_link);
    CVDisplayLinkRelease(display_link);
    display_link = NULL;
    gdl_clock_set_vblank_interval_us(0);
    gdl_clock_forget_vblank();
}
