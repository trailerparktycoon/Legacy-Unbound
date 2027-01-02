#include "gdl_gamescope.h"
#include "gdl_loadstats.h"
#include "gdl_platform.h"
#include "gdl_net.h"
#include "gdl_rt.h"

#include <SDL.h>
#ifdef __APPLE__
#include <SDL_syswm.h>
#include <objc/message.h>
#include <objc/runtime.h>
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef __ANDROID__
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <jni.h>
#include <time.h>
#endif

#ifdef __SWITCH__
#include "../switch/nx_platform.h"
#endif
#ifdef __APPLE__
/* mac_vsync.c */
int gdl_mac_vsync_start(SDL_Window *win);
void gdl_mac_vsync_stop(void);
#endif

static SDL_Window *window;
static SDL_GLContext gl_context;
static SDL_AudioDeviceID audio_device;
static GdlHostStatus host;
static int fullscreen;
static int window_w, window_h; /* the windowed size to go back to */

static void SDLCALL audio_callback(void *user, Uint8 *stream, int len)
{
    (void)user;
    /* The DirectSound layer (src/platform/xdk/audio) mixes. */
    gdl_audio_mix(stream, len);
    /* The player's master volume, after the game's own mix. */
    if (gdl_config.volume < 100) {
        Sint16 *s = (Sint16 *)stream;
        int i, n = len / 2, v = gdl_config.volume * 256 / 100;
        for (i = 0; i < n; i++)
            s[i] = (Sint16)(s[i] * v / 256);
    }
}

static void open_audio(void)
{
    SDL_AudioSpec want, have;

    if (SDL_InitSubSystem(SDL_INIT_AUDIO) != 0) {
        fprintf(stderr, "gdl: no audio: %s\n", SDL_GetError());
        return;
    }
    SDL_zero(want);
    want.freq = 48000; /* the MCPX mixes at 48 kHz */
    want.format = AUDIO_S16SYS;
    want.channels = 2;
    want.samples = 1024;
    want.callback = audio_callback;
    audio_device = SDL_OpenAudioDevice(NULL, 0, &want, &have, 0);
    if (audio_device == 0) {
        fprintf(stderr, "gdl: no audio device: %s\n", SDL_GetError());
        return;
    }
    SDL_PauseAudioDevice(audio_device, 0);
}

/* With no size set: the largest whole multiple of 640x480 that fits in the
 * desktop's usable area with some room to spare, at least 640x480. */
static void default_window_size(int *w, int *h)
{
    SDL_Rect r;
    int n = 1;

    if (SDL_GetDisplayUsableBounds(0, &r) == 0)
        while (640 * (n + 1) <= r.w * 9 / 10 && 480 * (n + 1) <= r.h * 9 / 10)
            n++;
    *w = 640 * n;
    *h = 480 * n;
}

#ifdef __ANDROID__
/* Leaving the app (Home, the app switcher, the screen going off): SDL backs
 * up the GL context the main thread holds and lets go of the window's EGL
 * surface, and on the way back makes a new surface current with it, again
 * on the main thread (SDL_androidevents.c). With GDL_RENDER_THREAD the
 * render thread holds the context, so SDL backed up nothing and the render
 * thread went on drawing into the old, destroyed surface: a black screen
 * with the game still running (Legacy-Unbound issue 4). The context comes
 * back to the main thread here first; SDL sends this event from the main
 * thread's event pump, before its backup, and watchers run as it is sent.
 * It stays there while in the background: the backup comes a pump or two
 * later, and a frame end in between would hand the context straight back.
 * SDL sends DIDENTERFOREGROUND from the pump that then restores the
 * context with the new surface, so the first frame end after it engages
 * the render thread again, whose SDL_GL_MakeCurrent picks up that surface. */
static int android_background;

static int SDLCALL android_lifecycle(void *data, SDL_Event *ev)
{
    (void)data;
    if (ev->type == SDL_APP_WILLENTERBACKGROUND) {
        printf("gdl: app in the background\n");
        fflush(stdout);
        android_background = 1;
        if (!gdl_rt_here())
            gdl_rt_release();
    } else if (ev->type == SDL_APP_DIDENTERFOREGROUND) {
        android_background = 0;
        printf("gdl: app in the foreground\n");
        fflush(stdout);
    } else if (ev->type == SDL_RENDER_DEVICE_RESET) {
        /* SDL made a new context: the old one's textures are gone. */
        fprintf(stderr, "gdl: the GL context was lost while in the background\n");
    }
    return 1;
}
#endif

#ifdef __SWITCH__
/* GDL_SWAP_INTERVAL=n (tests): the swap interval without vsync. */
static int nx_interval(int n)
{
    const char *e = getenv("GDL_SWAP_INTERVAL");
    return e && *e ? atoi(e) : n;
}
#endif

static int open_window(void)
{
    Uint32 flags = SDL_WINDOW_OPENGL | SDL_WINDOW_ALLOW_HIGHDPI | SDL_WINDOW_RESIZABLE;
    int w = gdl_config.width, h = gdl_config.height;
    const char *whole_screen = NULL;

#ifdef __SWITCH__
    /* The whole screen, at the mode the console starts in; docking
     * resizes it (handle_host). */
    gdl_nx_screen_size(&w, &h);
#endif
#if defined(__linux__) && !defined(__ANDROID__)
    /* gamescope (the Steam Deck's Game Mode) shows one app on the whole
     * screen and scales a smaller window up: desktop fullscreen at the
     * display's size there, and on the Deck's own screen, unless the
     * settings ask for a size or GDL_FULLSCREEN is set (gdl_gamescope.h).
     * Not written to gdl.ini. */
    if (!gdl_config.headless && !gdl_config.fullscreen && w <= 0 && h <= 0 &&
        !(getenv("GDL_FULLSCREEN") && *getenv("GDL_FULLSCREEN")))
        whole_screen = gdl_gamescope();
    if (whole_screen) {
        SDL_Rect r;
        if (SDL_GetDisplayBounds(0, &r) == 0 && r.w > 0 && r.h > 0) {
            w = r.w;
            h = r.h;
        }
    }
#endif
#ifdef __ANDROID__
    /* Phones and handhelds (docs/android.md): the whole screen, in the
     * device's normal landscape (SDLActivity maps "LandscapeLeft" to
     * SCREEN_ORIENTATION_LANDSCAPE; GameActivity.setOrientationBis holds it
     * there anyway). Both names would be sensor landscape, which ignores
     * rotation lock and turned the Ayn Thor upside down. */
    SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft");
    /* Back (which many handhelds also send for a pad's B) reaches the
     * game as a key instead of closing the activity. */
    SDL_SetHint(SDL_HINT_ANDROID_TRAP_BACK_BUTTON, "1");
    flags |= SDL_WINDOW_FULLSCREEN_DESKTOP;
    flags &= ~(Uint32)SDL_WINDOW_RESIZABLE;
#endif
    if (gdl_config.headless)
        flags |= SDL_WINDOW_HIDDEN;
    if (w <= 0 || h <= 0)
        default_window_size(&w, &h);
    window_w = w;
    window_h = h;
#ifdef GDL_GLES
    /* Android (docs/android.md): OpenGL ES 3.2, and 8-bit color, where
     * SDL would otherwise take the first EGL config (often RGB565). */
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 2);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
    SDL_GL_SetAttribute(SDL_GL_RED_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_GREEN_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_BLUE_SIZE, 8);
#else
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
#endif
#ifdef __APPLE__
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS, SDL_GL_CONTEXT_FORWARD_COMPATIBLE_FLAG);
#endif
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
    SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 8);

    window = SDL_CreateWindow("Legacy Unbound", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                              w, h, flags);
    if (!window) {
        fprintf(stderr, "gdl: no window: %s\n", SDL_GetError());
        return -1;
    }
    SDL_SetWindowMinimumSize(window, 320, 240);
    gl_context = SDL_GL_CreateContext(window);
#ifdef GDL_GLES
    if (!gl_context) {
        /* ES 3.0 where 3.2 isn't there (the Android emulator on a Mac):
         * the renderer gets by with extensions or without (gl.c). */
        fprintf(stderr, "gdl: no OpenGL ES 3.2 context (%s); trying 3.0\n", SDL_GetError());
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
        gl_context = SDL_GL_CreateContext(window);
    }
#endif
    if (!gl_context) {
#ifdef GDL_GLES
        fprintf(stderr, "gdl: no OpenGL ES 3.2 context: %s\n", SDL_GetError());
#else
        fprintf(stderr, "gdl: no GL 3.3 core context: %s\n", SDL_GetError());
#endif
        return -1;
    }
#ifdef __ANDROID__
    SDL_AddEventWatch(android_lifecycle, NULL);
#endif
    /* Headless runs are paced by the fixed clock, not by vsync. */
#ifdef __SWITCH__
    SDL_GL_SetSwapInterval(nx_interval(gdl_config.headless ? 0 : 1));
#else
    SDL_GL_SetSwapInterval(gdl_config.headless ? 0 : 1);
#endif
    if (gdl_config.fullscreen || whole_screen)
        gdl_platform_set_fullscreen(1);
    if (whole_screen) {
        SDL_GL_GetDrawableSize(window, &w, &h);
        fprintf(stderr, "gdl: %s: fullscreen at %dx%d\n", whole_screen, w, h);
    }
    {
        /* What the pictures are drawn with, for the screen tours'
         * settings check (tools/scripts/screentour.py, tour_settings): a
         * tour on any platform must draw at 720 lines or more, 4:3, with
         * the Xbox's signs, at the same internal resolution, anisotropy
         * and MSAA, or its pictures aren't comparable. */
        const char *aspect = gdl_setting_or_default("GDL_ASPECT"), *signs = gdl_setting_or_default("GDL_GLYPHS");
        SDL_GL_GetDrawableSize(window, &w, &h);
        printf("gdl: draw settings: window %dx%d, aspect %s, signs %s, scale %d, anisotropy %d, msaa %d\n", w, h,
               aspect ? aspect : "?", signs ? signs : "?", gdl_config.scale, gdl_config.anisotropy, gdl_config.msaa);
    }
    return gdl_gl_init();
}

#ifdef __APPLE__
/* The NSWindow, for its own fullscreen (a Space of its own): the green
 * button, Cmd+Ctrl+F and the Window menu's item put the window there
 * without SDL's fullscreen flag. */
static id mac_nswindow(void)
{
    SDL_SysWMinfo wm;

    SDL_VERSION(&wm.version);
    if (!window || !SDL_GetWindowWMInfo(window, &wm) || wm.subsystem != SDL_SYSWM_COCOA)
        return NULL;
    return (id)wm.info.cocoa.window;
}

static int mac_native_fullscreen(void)
{
    id w = mac_nswindow();
    unsigned long mask;

    if (!w)
        return 0;
    mask = ((unsigned long (*)(id, SEL))objc_msgSend)(w, sel_registerName("styleMask"));
    return (mask & (1ul << 14)) != 0; /* NSWindowStyleMaskFullScreen */
}

/* After each resize: take the window's own state, so the next toggle
 * leaves fullscreen and the pointer is hidden there as with the keys. */
static void mac_sync_fullscreen(void)
{
    int on;

    if (gdl_config.headless || (SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN_DESKTOP))
        return;
    on = mac_native_fullscreen();
    if (on == fullscreen)
        return;
    fullscreen = on;
    SDL_ShowCursor(on ? SDL_DISABLE : SDL_ENABLE);
    fprintf(stderr, "gdl: fullscreen %s (the Mac's own)\n", on ? "on" : "off");
}
#endif

void gdl_platform_set_fullscreen(int on)
{
    on = on != 0;
    if (!window || on == fullscreen)
        return;
    if (gdl_config.headless) {
        /* Never show anything: the hidden window takes the desktop's size,
         * which is what the renderer sees in real fullscreen. */
        SDL_Rect r;
        if (on && SDL_GetDisplayBounds(SDL_GetWindowDisplayIndex(window), &r) == 0)
            SDL_SetWindowSize(window, r.w, r.h);
        else if (!on)
            SDL_SetWindowSize(window, window_w, window_h);
#ifdef __APPLE__
    } else if (!on && mac_native_fullscreen() &&
               !(SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN_DESKTOP)) {
        /* In the Mac's own fullscreen, which SDL doesn't know it is in. */
        id w = mac_nswindow();
        ((void (*)(id, SEL, id))objc_msgSend)(w, sel_registerName("toggleFullScreen:"), NULL);
#endif
    } else if (SDL_SetWindowFullscreen(window, on ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0) != 0) {
        fprintf(stderr, "gdl: fullscreen: %s\n", SDL_GetError());
        return;
    }
    fullscreen = on;
    if (!gdl_config.headless)
        SDL_ShowCursor(on ? SDL_DISABLE : SDL_ENABLE);
    {
        int w, h;
        SDL_GL_GetDrawableSize(window, &w, &h);
        fprintf(stderr, "gdl: fullscreen %s (%dx%d)\n", on ? "on" : "off", w, h);
    }
}

int gdl_platform_fullscreen(void)
{
    return fullscreen;
}

int gdl_platform_screen_height(void)
{
    SDL_Rect r;
    int h = 0, ww = 0, wh = 0, dw = 0, dh = 0;

    if (!window)
        return 0;
#ifdef _WIN32
    /* The screen's own mode is in real pixels. With display scaling the
     * sizes below are rounded and come out a line or two off, and 1439
     * lines in place of 1440 take the cap from 6x to 4x. */
    if (!gdl_config.headless) {
        SDL_DisplayMode mode;
        if (SDL_GetDesktopDisplayMode(SDL_GetWindowDisplayIndex(window), &mode) == 0 && mode.h > 0)
            return mode.h;
    }
#endif
    SDL_GetWindowSize(window, &ww, &wh);
    SDL_GL_GetDrawableSize(window, &dw, &dh);
    if (SDL_GetDisplayBounds(SDL_GetWindowDisplayIndex(window), &r) == 0 && r.h > 0) {
        h = r.h;
        /* Points to pixels, as the window's own drawable has them. */
        if (wh > 0 && dh > wh)
            h = (int)((long long)h * dh / wh);
    }
    return dh > h ? dh : h;
}

/* The refresh rate vsync was chosen for, -1 while it isn't on. */
static int vsync_hz = -1;

uint64_t gdl_platform_set_vsync(int on)
{
    gdl_rt_release(); /* the swap interval is the context's */
    SDL_DisplayMode mode;
    uint64_t period = 0;
    int hz = 0, n = 0;

    if (!window || !gl_context)
        return 0;
    /* The display's own mode: SDL_GetWindowDisplayMode is the one the window
     * would take in exclusive fullscreen, for a window the nearest size's
     * (75 Hz for a 1280x960 window on a 144 Hz display). */
    if (on && SDL_GetCurrentDisplayMode(SDL_GetWindowDisplayIndex(window), &mode) == 0)
        hz = mode.refresh_rate;
    vsync_hz = on ? hz : -1;
    /* 59.94 Hz and its multiples, which Windows cuts to a whole number:
     * timed at 59 Hz a frame is 0.5 ms longer than two of the display's
     * vblanks, and drifts off them. */
    if (hz == 59 || hz == 119 || hz == 143 || hz == 239)
        hz++;
#ifdef __ANDROID__
    {
        /* SDL's rate is a whole number, cut from the one before
         * GameActivity's 60 Hz request was taken: the display's own. */
        char disp[160];
        float now = 0;
        gdl_platform_display_line(disp, sizeof disp);
        fprintf(stderr, "gdl: %s\n", disp);
        if (on && sscanf(disp, "display %f Hz now", &now) == 1 && now > 1)
            hz = (int)(now + 0.5f);
    }
#endif
    if (hz > 0) {
        /* The vblanks closest to the game's 34 ms frame. */
        n = (34 * hz + 500) / 1000;
        if (n < 1)
            n = 1;
        period = 1000000u * (uint64_t)n / (uint64_t)hz;
        if (period < 34000u * 97 / 100 || period > 34000u * 103 / 100) {
            fprintf(stderr, "gdl: vsync off: %d Hz has no frame near the game's 29.4 fps\n", hz);
            period = 0;
        } else if (gdl_config.interpolate && n < 2) {
            /* Two pictures a frame take two vblanks: at 30 Hz (a 4K TV over
             * an older HDMI) every frame waited for both, 67 ms, and the
             * game ran at half its speed. */
            fprintf(stderr, "gdl: vsync off: %d Hz is too slow for 60 fps\n", hz);
            period = 0;
        } else {
            /* GDL_INTERPOLATE shows two pictures a frame (gl_d3d.c), the
             * second from the game's wait half way through it: half the
             * interval. A driver that refuses more than 1 (an Adreno 740 at
             * 120 Hz: EGL_BAD_PARAMETER for 2) gets 1, each swap waiting a
             * vblank, and the frame clock spaces the pictures (timer.c):
             * vsync off there put them 5 and 29 ms apart (LU #6). */
            int want = gdl_config.interpolate && n > 1 ? n / 2 : n;
            if (SDL_GL_SetSwapInterval(want) == 0) {
                fprintf(stderr, "gdl: vsync on: %d Hz, every %d vblanks (%.2f fps)\n", hz, n, 1e6 / period);
            } else if (want > 1 && SDL_GL_SetSwapInterval(1) == 0) {
                fprintf(stderr, "gdl: vsync on: %d Hz, every %d vblanks (%.2f fps); swap interval %d refused, "
                        "1 with the frame clock spacing the pictures\n", hz, n, 1e6 / period, want);
            } else {
                fprintf(stderr, "gdl: vsync off: swap interval %d: %s\n", want, SDL_GetError());
                period = 0;
            }
        }
    } else if (on) {
        fprintf(stderr, "gdl: vsync off: the display's refresh rate is unknown\n");
    }
#ifdef __SWITCH__
    /* 1 without vsync too, as gdl_platform_init sets it. At 0 the screen
     * shows only the newest picture that is ready, and in a LAN or online
     * game (vsync off) the Tower's two come 3 ms apart. A session started
     * from the start screen had 0; one started with GDL_NET, as the tests
     * are, never came here and had 1. */
    if (!period)
        SDL_GL_SetSwapInterval(nx_interval(1));
    /* The frame clock lines frames up with the vblanks (timer.c), as a
     * swap here doesn't wait for one. */
    if (period)
        gdl_nx_vsync_start();
#else
    if (!period)
        SDL_GL_SetSwapInterval(0);
#endif
#ifdef __APPLE__
    /* The same from a display link (mac_vsync.c). */
    if (period)
        gdl_mac_vsync_start(window);
    else
        gdl_mac_vsync_stop();
#endif
    gdl_clock_set_vsync(period);
    return period;
}

int gdl_platform_init(void)
{
    if (gdl_config.headless) {
        /* Before SDL_Init: dummy audio, and no pads or haptics opened. */
        SDL_SetHint(SDL_HINT_AUDIODRIVER, "dummy");
#ifdef __APPLE__
        /* The hidden window's app takes no focus and has no Dock icon
         * (docs/macos.md). */
        SDL_SetHint(SDL_HINT_MAC_BACKGROUND_APP, "1");
#endif
    }
    /* Face buttons by position on every platform (docs/pc-settings.md,
     * "Nintendo-style controllers"): SDL's driver for Nintendo pads and its
     * mappings for them (the Switch Pro Controller, Joy-Cons, 8BitDo's) go
     * by the printed letter, A and B and X and Y the other way round,
     * unless this is 0 before the controllers start. */
    SDL_SetHint(SDL_HINT_GAMECONTROLLER_USE_BUTTON_LABELS, "0");
    /* Alt+Tab out of fullscreen leaves the game where it is. */
    SDL_SetHint(SDL_HINT_VIDEO_MINIMIZE_ON_FOCUS_LOSS, "0");
#ifdef _WIN32
    /* Display scaling (125% on many laptops, 150% at 4K): the window gets
     * the screen's real pixels, as on a Retina Mac, where Windows would
     * stretch a smaller picture. gdl.ini's width and height are in scaled
     * units, so the window stays as large as it was. Headless runs draw at
     * the size they are given. */
    if (!gdl_config.headless)
        SDL_SetHint(SDL_HINT_WINDOWS_DPI_SCALING, "1");
#endif
#ifdef __APPLE__
    /* A swap after a resize updates the GL context on the main thread; from
     * the render thread SDL would wait for the main thread there, while the
     * main thread waits for the render thread's frame: any resize (the
     * fullscreen keys, the green button, dragging the window's edge) hung
     * the game. Asynchronously, the update lands on the main thread's next
     * event poll. */
    SDL_SetHint(SDL_HINT_MAC_OPENGL_ASYNC_DISPATCH, "1");
#endif
#ifdef __SWITCH__
    gdl_nx_applet_init();
#endif
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS | SDL_INIT_TIMER) != 0) {
        fprintf(stderr, "gdl: SDL_Init: %s\n", SDL_GetError());
        if (!gdl_config.headless)
            return -1;
    } else if (open_window() != 0 && !gdl_config.headless) {
        return -1;
    }
    /* SDL turns text input on at its start, with no on-screen keyboard:
     * off until a text box asks, so the first ask brings the keyboard up
     * (Android's, the Steam Deck's). */
    if (SDL_WasInit(SDL_INIT_VIDEO) && SDL_IsTextInputActive())
        SDL_StopTextInput();
    if (!gdl_config.headless) {
        /* Scale and MSAA choices above what this screen and GPU need
         * (docs/pc-settings.md); headless runs keep what they ask for. */
        gdl_config_apply_caps(gdl_platform_screen_height(), gdl_config.gpu_size);
        SDL_InitSubSystem(SDL_INIT_GAMECONTROLLER);
    }
    gdl_vpad_init();
    open_audio();
    /* After the GL context and audio, whose drivers may set their own. */
    gdl_fpu_init();
    gdl_clock_init(gdl_config.fixed_clock);
#ifdef __SWITCH__
    /* Under hbloader an NRO's exit returns to the loader in the same
     * process, and a thread still alive then (SDL's audio thread, its
     * timer thread for timeSetEvent) brings up "The software was closed
     * because an error occurred" even after a clean exit. A stub's
     * exit(70) and any other exit() skip main's shutdown, so it runs
     * from atexit too; the second call does nothing. */
    atexit(gdl_platform_shutdown);
#endif
    return 0;
}

void gdl_platform_shutdown(void)
{
    static int done;

    if (done)
        return;
    done = 1;
    /* First: the render thread may hold the context and still be running
     * the last frame's uploads (rt.c). */
    gdl_rt_stop();
#ifdef __SWITCH__
    gdl_nx_rumble_stop();
    gdl_nx_applet_exit();
#endif
    if (audio_device)
        SDL_CloseAudioDevice(audio_device);
    if (gl_context)
        SDL_GL_DeleteContext(gl_context);
    if (window)
        SDL_DestroyWindow(window);
    SDL_Quit();
}

#ifdef __SWITCH__
static int suspended;
static uint64_t suspended_ms;
static uint64_t last_poll; /* the performance counter at the last poll */

/* At HOME the system puts its own CPU clock back (1020 MHz for 1785, seen
 * after HOME on hardware as the Tower at 42 ms a frame until the game was
 * started again), and it may do so at a wake or at docking. So the clock
 * is checked when the game comes back in front and once a second for two
 * seconds more, in case the system sets its own a little later. */
static int cpu_checks;
static uint64_t cpu_check_ms;

static void cpu_check_soon(void)
{
    cpu_checks = 3;
    cpu_check_ms = 0;
}

static void cpu_check(void)
{
    uint64_t now;

    if (!cpu_checks || suspended || !gdl_nx_focused())
        return;
    now = SDL_GetTicks64();
    if (now < cpu_check_ms)
        return;
    cpu_check_ms = now + 1000;
    cpu_checks = gdl_nx_cpu_check() ? cpu_checks - 1 : 0;
}

static void suspend(void)
{
    suspended = 1;
    suspended_ms = SDL_GetTicks64();
    host.suspends++;
    printf("gdl: suspend (focus lost): audio, rumble and clock paused\n");
    if (audio_device)
        SDL_PauseAudioDevice(audio_device, 1);
    gdl_nx_rumble_stop();
    gdl_clock_pause();
}

static void resume(void)
{
    suspended = 0;
    host.resumes++;
    printf("gdl: resume after %llu ms\n", (unsigned long long)(SDL_GetTicks64() - suspended_ms));
    gdl_clock_resume();
    gdl_nx_rumble_resume();
    if (audio_device)
        SDL_PauseAudioDevice(audio_device, 0);
    last_poll = 0;
    cpu_check_soon();
}

/* Under title takeover HOME (and so, presumably, sleep) freezes the
 * process with no focus message before or after (seen on hardware,
 * 2026-11-16), so the hooks never see it. A gap of over a second between
 * polls is taken as such a freeze: the clock skips it, leaving one frame,
 * and held rumble is sent again. A load stall that long reads the same,
 * which costs the game nothing but a long frame it would otherwise see. */
static void check_freeze(void)
{
    uint64_t last = last_poll;
    uint64_t now = SDL_GetPerformanceCounter(), freq = SDL_GetPerformanceFrequency();

    /* A short HOME press leaves a short gap; a load that long costs a look
     * at the clock. */
    if (last && now - last > freq / 4)
        cpu_check_soon();
    if (last && now - last > freq && gdl_clock_frame() > 2) {
        uint64_t us = (now - last) * 1000000u / freq;
        host.suspends++;
        host.resumes++;
        printf("gdl: frozen %llu ms with no applet message; the clock skips it\n",
               (unsigned long long)(us / 1000));
        gdl_clock_skip_us(us - 1000000u / GDL_FRAME_RATE);
        gdl_timer_clock_skipped(us - 1000000u / GDL_FRAME_RATE);
        gdl_nx_rumble_resume();
        /* It may have been a sleep: a session's socket is made again. */
        gdl_net_wake();
    }
    last_poll = now;
}

/* What the applet hooks saw during SDL's pump. Returns 1 while suspended. */
static int handle_host(void)
{
    unsigned e = gdl_nx_applet_take();

    if (!suspended)
        check_freeze();
    if (e & (GDL_NX_RESUME | GDL_NX_MODE))
        cpu_check_soon();
    if (e & GDL_NX_RESUME) {
        host.wakes++;
        printf("gdl: woke from sleep\n");
        gdl_nx_log_after_wake();
        /* Sleep took the Wi-Fi down: a session's socket is made again and
         * its links go through the reconnect (docs/online.md). */
        gdl_net_wake();
    }
    if (e & GDL_NX_MODE) {
        int w, h;
        gdl_nx_screen_size(&w, &h);
        host.mode_changes++;
        printf("gdl: %s, screen %dx%d\n", gdl_nx_docked() ? "docked" : "handheld", w, h);
        /* switch-sdl2 also does this for a resizable window; the EGL
         * surface is remade at the new size, and the present blit reads
         * the drawable size every frame. */
        gdl_rt_release(); /* no-op after nx_applet.c's */
        if (window)
            SDL_SetWindowSize(window, w, h);
        gdl_nx_vsync_mode_changed();
    }
    if (!gdl_nx_focused() && !suspended)
        suspend();
    else if (gdl_nx_focused() && suspended)
        resume();
    cpu_check();
    return suspended;
}
#else
static int handle_host(void)
{
    return 0;
}
#endif

/* Alt+Enter (either Alt, either Enter) and F11. On a Mac, Cmd+Ctrl+F is
 * SDL's Window menu item, the Mac's own fullscreen (as the green button);
 * the menu is greyed out in SDL's fullscreen, so the key comes here then
 * and leaves it. */
static int is_fullscreen_key(const SDL_KeyboardEvent *k)
{
    SDL_Keycode sym = k->keysym.sym;

    if (sym == SDLK_F11)
        return 1;
#ifdef __APPLE__
    if (sym == SDLK_f && (k->keysym.mod & KMOD_GUI) && (k->keysym.mod & KMOD_CTRL))
        return window && (SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN_DESKTOP);
#endif
    return (sym == SDLK_RETURN || sym == SDLK_KP_ENTER) && (k->keysym.mod & KMOD_ALT);
}

int (*gdl_event_hook)(const void *ev);

/* GDL_FULLSCREEN_TEST=<secs>:<how>,...: at each time since start, switch
 * fullscreen as a player would, for checking it in a window without
 * sending keys. <how> is `key` (an F11 press through the keys' path) or,
 * on a Mac, `mac` (the green button: the window's own toggleFullScreen:). */
static void fullscreen_test(void)
{
    static const char *next;
    static int started;
    char *end;
    double at;

    if (!started) {
        started = 1;
        next = getenv("GDL_FULLSCREEN_TEST");
    }
    if (!next || !*next)
        return;
    at = strtod(next, &end);
    if (end == next || *end != ':' || SDL_GetTicks() < at * 1000)
        return;
    next = end + 1;
    if (strncmp(next, "key", 3) == 0) {
        SDL_Event ev;
        SDL_zero(ev);
        ev.type = SDL_KEYDOWN;
        ev.key.keysym.sym = SDLK_F11;
        SDL_PushEvent(&ev);
        ev.type = SDL_KEYUP;
        SDL_PushEvent(&ev);
#ifdef __APPLE__
    } else if (strncmp(next, "mac", 3) == 0 && mac_nswindow()) {
        ((void (*)(id, SEL, id))objc_msgSend)(mac_nswindow(), sel_registerName("toggleFullScreen:"),
                                              NULL);
#endif
    }
    fprintf(stderr, "gdl: fullscreen test: %.*s at %.1f s\n", 3, next, at);
    next = strchr(next, ',');
    if (next)
        next++;
}

/* Vsync's interval and frame are the display's: chosen again on one with
 * another refresh rate (a window dragged from 240 to 60 Hz kept a swap
 * every 4 vblanks, a quarter of the speed). */
static void vsync_screen_changed(void)
{
    SDL_DisplayMode mode;

    if (vsync_hz < 0 || !window ||
        SDL_GetCurrentDisplayMode(SDL_GetWindowDisplayIndex(window), &mode) != 0 || mode.refresh_rate == vsync_hz)
        return;
#ifdef __APPLE__
    gdl_mac_vsync_stop(); /* its display link is the old display's */
#endif
    gdl_platform_set_vsync(1);
}

/* An event after which the window may be on another screen. */
static int screen_event(const SDL_Event *ev)
{
    if (ev->type == SDL_WINDOWEVENT)
        return ev->window.event == SDL_WINDOWEVENT_SIZE_CHANGED
#if SDL_VERSION_ATLEAST(2, 0, 18)
               || ev->window.event == SDL_WINDOWEVENT_DISPLAY_CHANGED
#endif
            ;
#if SDL_VERSION_ATLEAST(2, 0, 9)
    return ev->type == SDL_DISPLAYEVENT;
#else
    return 0;
#endif
}

volatile uint32_t gdl_platform_polls;
volatile int gdl_platform_away;

/* SDL_PollEvent. On the Switch it comes back only when the player is done
 * with the system's controller screen, which SDL opens by itself when the
 * Joy-Con leave the console (nx_pad.c). */
static int next_event(SDL_Event *ev)
{
    int got;

    gdl_platform_away = 1;
    got = SDL_PollEvent(ev);
    gdl_platform_away = 0;
    return got;
}

int gdl_platform_poll(void)
{
    SDL_Event ev;

    fullscreen_test();
    gdl_vpad_frame();
    for (;;) {
        gdl_platform_polls++;
        while (next_event(&ev)) {
            if (ev.type == SDL_QUIT)
                return 0;
            if (gdl_event_hook && gdl_event_hook(&ev))
                continue;
            if ((ev.type == SDL_KEYDOWN || ev.type == SDL_KEYUP) && is_fullscreen_key(&ev.key)) {
                if (ev.type == SDL_KEYDOWN && !ev.key.repeat)
                    gdl_platform_set_fullscreen(!fullscreen);
                continue;
            }
#ifdef __APPLE__
            if (ev.type == SDL_WINDOWEVENT && ev.window.event == SDL_WINDOWEVENT_SIZE_CHANGED)
                mac_sync_fullscreen();
#endif
            /* Another screen (a handheld plugged into a TV, the window
             * moved to another monitor): the Resolution cap is its own. */
            if (!gdl_config.headless && screen_event(&ev)) {
                gdl_config_screen_changed(gdl_platform_screen_height());
                vsync_screen_changed();
            }
            gdl_pad_event(&ev);
        }
        /* Suspended: no frames, presents or game time until focus is back. */
        if (!handle_host())
            return 1;
        SDL_Delay(10);
    }
}

void gdl_platform_status(GdlHostStatus *st)
{
    *st = host;
#ifdef __SWITCH__
    st->mode = gdl_nx_docked() ? "docked" : "handheld";
#else
    st->mode = "desktop";
#endif
    st->width = st->height = 0;
    if (window && gl_context)
        SDL_GL_GetDrawableSize(window, &st->width, &st->height);
}

int gdl_host_rumble(int joystick, unsigned low, unsigned high)
{
#ifdef __SWITCH__
    return gdl_nx_rumble(joystick, low, high);
#else
    (void)joystick;
    (void)low;
    (void)high;
    return -1;
#endif
}

static void check_fpu(void)
{
    static int reported;
    int was;

    if (gdl_fpu_check(&was) && reported++ < 4)
        fprintf(stderr, "gdl: frame %llu: float control word was 0x%04X; set back to 0x%04X\n",
                (unsigned long long)gdl_clock_frame(), (unsigned)was, (unsigned)gdl_fpu_control_word());
}

/* GDL_SHOT_WINDOW=N[,M...]: the window as presented on frame N, letterbox
 * and all, as window-<N>.ppm in the working directory, or in GDL_SHOT_DIR
 * (Android test runs of a release APK: the external files folder, which
 * adb reads with no run-as). */
static void shot_window(int w, int h, uint64_t want, const char *suffix)
{
    const char *list = getenv("GDL_SHOT_WINDOW"), *dir = getenv("GDL_SHOT_DIR");
    char name[1100];

    for (; list && *list; list = strchr(list, ',') ? strchr(list, ',') + 1 : "") {
        if ((uint64_t)strtoull(list, NULL, 10) != want)
            continue;
        snprintf(name, sizeof name, "%s%swindow-%llu%s.ppm", dir && *dir ? dir : "", dir && *dir ? "/" : "",
                 (unsigned long long)want, suffix);
        if (gdl_gl_save_window(name, w, h) == 0)
            fprintf(stderr, "gdl: frame %llu window (%dx%d) saved to %s\n", (unsigned long long)want, w,
                    h, name);
        return;
    }
}

void (*gdl_frame_hook)(void);

/* src/platform/gl/gl_d3d.c: GDL_INTERPOLATE's held frame to the window. */
int gdl_d3d_present_held(int width, int height);

static SDL_threadID gl_thread;
static int have_gl_thread;

/* Time blocked in SDL_GL_SwapWindow: [0] at frame ends, [1] for the held
 * frame mid-frame (ticks), [2] and [3] their counts (GDL_FRAME_STATS=2). */
uint64_t gdl_swap_ticks[4];

/* GDL_FRAME_STATS: the time between pictures sent to the window (each
 * frame end's swap and, with GDL_INTERPOLATE, the held frame's), so the
 * rate the screen gets is seen, not only the game's. */
static Uint64 picture_last;
static uint64_t picture_sum_us, picture_worst_us;
static unsigned picture_n, picture_over;

static void picture_sent(void)
{
    Uint64 now = SDL_GetPerformanceCounter();
    if (picture_last) {
        uint64_t d = (uint64_t)((now - picture_last) * 1000000u / SDL_GetPerformanceFrequency());
        picture_sum_us += d;
        picture_n++;
        if (d > picture_worst_us)
            picture_worst_us = d;
        if (d > 25000u) /* a picture missed at 60 fps */
            picture_over++;
    }
    picture_last = now;
}

/* GDL_PRESENT_TIMES=1: a line for each picture sent to the window, in
 * present-times.txt in the working folder: the game's frame, the picture
 * (e: the frame end's, m: GDL_INTERPOLATE's held frame mid-frame) and when
 * its swap began, in us of real time from the first (in a session the
 * game's clock counts 34 ms a frame, whatever it took); then, on Android, when the
 * compositor latched it and when the display showed it
 * (EGL_ANDROID_get_frame_timestamps), read a few swaps later: -1 where the
 * device doesn't say, -2 when not known yet as the record filled up. On
 * the Switch, the swap interval and whether the picture before was still
 * waiting to be shown (gdl_nx_two_waiting) follow.
 * tools/scripts/held_timing.py reads it. */
#define PT_RING 16
static struct {
    uint64_t frame, swap_us;
    char kind;
#ifdef __SWITCH__
    int interval, waiting;
#endif
#ifdef __ANDROID__
    EGLuint64KHR id;
    int have_id;
#endif
} pt_ring[PT_RING];
static unsigned pt_head, pt_tail;
static int pt_on = -1;
static uint64_t pt_t0;
static FILE *pt_file;

#ifdef __ANDROID__
/* EGL through SDL (libEGL is SDL's, loaded at run time). */
static EGLBoolean (*pt_next_id)(EGLDisplay, EGLSurface, EGLuint64KHR *);
static EGLBoolean (*pt_times)(EGLDisplay, EGLSurface, EGLuint64KHR, EGLint, const EGLint *, EGLnsecsANDROID *);
static EGLBoolean (*pt_supported)(EGLDisplay, EGLSurface, EGLint);
static EGLDisplay (*pt_display)(void);
static EGLSurface (*pt_surface)(EGLint);
static const char *(*pt_query)(EGLDisplay, EGLint);
static EGLBoolean (*pt_attrib)(EGLDisplay, EGLSurface, EGLint, EGLint);
static EGLint (*pt_error)(void);
/* Which of latch and present the device gives (EGL_COMPOSITION_LATCH_TIME,
 * EGL_DISPLAY_PRESENT_TIME): asked for one at a time, as a call naming
 * one the device lacks fails whole (EGL_BAD_PARAMETER). */
static const EGLint pt_names[2] = {EGL_COMPOSITION_LATCH_TIME_ANDROID, EGL_DISPLAY_PRESENT_TIME_ANDROID};
static int pt_has[2];
/* CLOCK_MONOTONIC (EGL's clock) at the first swap, us. */
static double pt_mono0;

static void pt_egl_init(void)
{
    EGLDisplay dpy;
    EGLSurface surf;
    const char *ext;

    pt_next_id = (EGLBoolean (*)(EGLDisplay, EGLSurface, EGLuint64KHR *))SDL_GL_GetProcAddress(
        "eglGetNextFrameIdANDROID");
    pt_times = (EGLBoolean (*)(EGLDisplay, EGLSurface, EGLuint64KHR, EGLint, const EGLint *,
                               EGLnsecsANDROID *))SDL_GL_GetProcAddress("eglGetFrameTimestampsANDROID");
    pt_supported = (EGLBoolean (*)(EGLDisplay, EGLSurface, EGLint))SDL_GL_GetProcAddress(
        "eglGetFrameTimestampSupportedANDROID");
    pt_display = (EGLDisplay (*)(void))SDL_GL_GetProcAddress("eglGetCurrentDisplay");
    pt_surface = (EGLSurface (*)(EGLint))SDL_GL_GetProcAddress("eglGetCurrentSurface");
    pt_query = (const char *(*)(EGLDisplay, EGLint))SDL_GL_GetProcAddress("eglQueryString");
    pt_attrib = (EGLBoolean (*)(EGLDisplay, EGLSurface, EGLint, EGLint))SDL_GL_GetProcAddress("eglSurfaceAttrib");
    pt_error = (EGLint (*)(void))SDL_GL_GetProcAddress("eglGetError");
    if (!pt_next_id || !pt_times || !pt_supported || !pt_display || !pt_surface || !pt_query || !pt_attrib ||
        !pt_error) {
        fprintf(stderr, "gdl: present times: no EGL_ANDROID_get_frame_timestamps; swap times only\n");
        pt_next_id = NULL;
        return;
    }
    dpy = pt_display();
    surf = pt_surface(EGL_DRAW);
    ext = pt_query(dpy, EGL_EXTENSIONS);
    if (!ext || !strstr(ext, "EGL_ANDROID_get_frame_timestamps") || !pt_attrib(dpy, surf, EGL_TIMESTAMPS_ANDROID, EGL_TRUE)) {
        fprintf(stderr, "gdl: present times: EGL_ANDROID_get_frame_timestamps off (0x%x); swap times only\n",
                (unsigned)pt_error());
        pt_next_id = NULL;
        return;
    }
    for (int i = 0; i < 2; i++)
        pt_has[i] = pt_supported(dpy, surf, pt_names[i]) == EGL_TRUE;
    fprintf(stderr, "gdl: present times: latch %s, present %s\n", pt_has[0] ? "yes" : "no",
            pt_has[1] ? "yes" : "no");
}

/* One of a picture's times: us from the first swap, -1 where the device
 * doesn't give it or no longer has it, -2 still to come. */
static double pt_get(unsigned i, int which)
{
    static int said;
    EGLnsecsANDROID v = EGL_TIMESTAMP_INVALID_ANDROID;

    if (!pt_next_id || !pt_ring[i].have_id || !pt_has[which])
        return -1.0;
    if (!pt_times(pt_display(), pt_surface(EGL_DRAW), pt_ring[i].id, 1, &pt_names[which], &v)) {
        if (!said) {
            said = 1;
            fprintf(stderr, "gdl: present times: eglGetFrameTimestampsANDROID failed (0x%x)\n",
                    (unsigned)pt_error());
        }
        return -1.0;
    }
    if (v == EGL_TIMESTAMP_PENDING_ANDROID)
        return -2.0;
    if (v < 0)
        return -1.0;
    return (double)v / 1000.0 - pt_mono0;
}
#endif

/* The oldest pictures' lines, once their times are in (all of them with
 * all set). */
static void pt_drain(int all)
{
    (void)all; /* only Android's times come later */
    while (pt_tail != pt_head) {
        unsigned i = pt_tail % PT_RING;
        double latch = -1.0, present = -1.0;
#ifdef __ANDROID__
        latch = pt_get(i, 0);
        present = pt_get(i, 1);
        if ((latch == -2.0 || present == -2.0) && !all && pt_head - pt_tail < PT_RING - 2)
            return;
#endif
        fprintf(pt_file, "%llu %c %llu %.0f %.0f", (unsigned long long)pt_ring[i].frame, pt_ring[i].kind,
                (unsigned long long)(pt_ring[i].swap_us - pt_t0), latch, present);
#ifdef __SWITCH__
        fprintf(pt_file, " %d %d", pt_ring[i].interval, pt_ring[i].waiting);
#endif
        fputc('\n', pt_file);
        pt_tail++;
    }
}

static uint64_t real_us(void)
{
    return gdl_ticks_us(SDL_GetPerformanceCounter(), SDL_GetPerformanceFrequency());
}

/* Before a swap: the picture's line (on Android its id, for the times
 * that come later). On the thread the swaps are on. */
static void present_note(char kind)
{
    unsigned i;

    if (pt_on < 0) {
        const char *e = getenv("GDL_PRESENT_TIMES");
        pt_on = 0;
        if (!e || atoi(e) <= 0 || !(pt_file = fopen("present-times.txt", "w")))
            return;
#ifdef __SWITCH__
        {
            /* In memory till the end (or a MB, some 40,000 pictures): a
             * write to the card before every swap cost 8 ms a frame. */
            static char kept[1 << 20];
            setvbuf(pt_file, kept, _IOFBF, sizeof(kept));
        }
#endif
        fprintf(pt_file, "# frame picture swap latch present (us)\n");
        pt_t0 = real_us();
        pt_on = 1;
#ifdef __ANDROID__
        {
            struct timespec ts;
            clock_gettime(CLOCK_MONOTONIC, &ts);
            pt_mono0 = (double)ts.tv_sec * 1e6 + (double)ts.tv_nsec / 1000.0;
        }
        pt_egl_init();
#endif
    }
    if (!pt_on)
        return;
    /* The pictures already swapped, never this one: asked before its swap
     * the frame doesn't exist yet (EGL_BAD_ACCESS). */
    pt_drain(pt_head - pt_tail >= PT_RING);
    i = pt_head % PT_RING;
    pt_ring[i].frame = gdl_clock_frame();
    pt_ring[i].kind = kind;
    pt_ring[i].swap_us = real_us();
#ifdef __ANDROID__
    pt_ring[i].have_id = pt_next_id && pt_next_id(pt_display(), pt_surface(EGL_DRAW), &pt_ring[i].id);
#endif
    pt_head++;
#ifndef __SWITCH__
    fflush(pt_file); /* a phone's app is killed, not ended */
#endif
}

/* After the swap. */
static void present_done(void)
{
#ifdef __SWITCH__
    if (pt_on > 0) {
        unsigned i = (pt_head - 1) % PT_RING;
        pt_ring[i].waiting = gdl_nx_two_waiting(&pt_ring[i].interval);
    }
#endif
}

void gdl_platform_display_line(char *out, size_t size)
{
    SDL_DisplayMode mode;

    snprintf(out, size, "display %d Hz",
             window && SDL_GetCurrentDisplayMode(SDL_GetWindowDisplayIndex(window), &mode) == 0 ? mode.refresh_rate
                                                                                               : 0);
#ifdef __ANDROID__
    {
        /* GameActivity.displayLine: the rate now, and the 60 Hz request. */
        JNIEnv *env = (JNIEnv *)SDL_AndroidGetJNIEnv();
        jobject act = env ? (jobject)SDL_AndroidGetActivity() : NULL;
        jclass cls;
        jmethodID m;
        jstring js = NULL;

        if (!act)
            return;
        cls = (*env)->GetObjectClass(env, act);
        m = (*env)->GetMethodID(env, cls, "displayLine", "()Ljava/lang/String;");
        if (m)
            js = (jstring)(*env)->CallObjectMethod(env, act, m);
        if ((*env)->ExceptionCheck(env))
            (*env)->ExceptionClear(env);
        else if (js) {
            const char *c = (*env)->GetStringUTFChars(env, js, NULL);
            if (c) {
                snprintf(out, size, "%s", c);
                (*env)->ReleaseStringUTFChars(env, js, c);
            }
        }
        if (js)
            (*env)->DeleteLocalRef(env, js);
        (*env)->DeleteLocalRef(env, cls);
        (*env)->DeleteLocalRef(env, act);
    }
#endif
}

unsigned gdl_platform_picture_stats(uint64_t *sum_us, uint64_t *worst_us, unsigned *over)
{
    unsigned n = picture_n;
    *sum_us = picture_sum_us;
    *worst_us = picture_worst_us;
    *over = picture_over;
    picture_n = picture_over = 0;
    picture_sum_us = picture_worst_us = 0;
    return n;
}

/* GDL_REALTIME=1: with the fixed clock, hold each picture until its time
 * comes on the wall clock (frame N's at N steps, an in-between picture half
 * a step earlier), so a windowed run on the fixed clock plays at the game's
 * own speed: a person can play it while GDL_PAD_RECORD records a run that
 * replays frame for frame. GDL_REALTIME=1@<frame> holds from that frame on
 * (the menus a script drives run at full speed). Not in netplay, which
 * holds frames itself. */
static void realtime_hold(double frac)
{
    static int on = -1;
    static Uint64 t0, from;
    double target, now;

    if (on < 0) {
        const char *e = getenv("GDL_REALTIME");
        on = e && e[0] == '1' && gdl_config.fixed_clock;
        from = e && e[0] == '1' && e[1] == '@' ? strtoull(e + 2, NULL, 10) : 0;
        t0 = SDL_GetPerformanceCounter();
    }
    if (!on || gdl_config.net || gdl_clock_frame() < from)
        return;
    if (gdl_clock_frame() == from && frac == 1.0) /* the wall clock starts here */
        t0 = SDL_GetPerformanceCounter() - (Uint64)((double)SDL_GetPerformanceFrequency() * 1.0 *
                                                     (double)(gdl_clock_frame_us() ? gdl_clock_frame_us() : 16667) /
                                                     1e6 * (double)from);
    target = ((double)gdl_clock_frame() + frac) * (double)(gdl_clock_frame_us() ? gdl_clock_frame_us() : 16667);
    for (;;) {
        now = (double)(SDL_GetPerformanceCounter() - t0) * 1e6 / (double)SDL_GetPerformanceFrequency();
        if (now >= target)
            break;
        if (target - now > 2000)
            SDL_Delay((Uint32)((target - now - 1000) / 1000));
    }
    /* far behind (a load): start counting again from here, no rush after */
    if (now - target > 100000)
        t0 += (Uint64)((now - target) * (double)SDL_GetPerformanceFrequency() / 1e6);
}

/* Rollback (src/game/rollback.c): the frame is a replay. It is never shown
 * and its sound isn't heard again: no picture (the in-between picture's
 * poses stay those of the frames shown), no swap, no audio frame. */
int gdl_frame_replaying;

/* A netplay console catching up (src/game/netstate.c): a gameplay frame it
 * won't show. As a replayed frame, it draws nothing and isn't swapped, but
 * its audio frame runs (muted), as it did when the session played. On the
 * Switch the render thread's frame of an undrawn picture (6-8 ms) was what
 * held catching up to 120 frames a second. */
int gdl_frame_unshown;

/* GDL_INTERPOLATE: the game's own frame, held back at its end while the
 * in-between frame was shown, goes to the window now (from GetTickCount,
 * half a frame on). Only the thread that draws may; any other returns.
 * With GDL_SHOT_WINDOW it is saved as window-<N>-game.ppm: frame N as the
 * game drew it, where window-<N>.ppm is then the one between N-1 and N. */
typedef struct MidGl {
    int w, h;
    uint64_t frame;
} MidGl;

/* With GDL_RENDER_THREAD the held frame is posted once a frame, from the
 * game's wait, and the render thread shows it after the frame end's. */
static int mid_posted;

static void mid_frame_gl(void *p);

void gdl_platform_mid_frame(void)
{
    MidGl m;

    if (!window || !gdl_gl_ready() || !have_gl_thread || SDL_ThreadID() != gl_thread || gdl_frame_replaying ||
        gdl_frame_unshown)
        return;
    SDL_GL_GetDrawableSize(window, &m.w, &m.h);
    m.frame = gdl_clock_frame();
    if (gdl_rt_engaged()) {
        if (!mid_posted && gdl_config.interpolate) {
            mid_posted = 1;
            /* Without the vblanks (vsync off, a phone, a PC), published
             * now: posted alone it waited for the frame end's batch and
             * went out just before that frame's own picture, 29 ms after
             * the last and 5 ms before the next (LU #6). With them (a Mac,
             * the Switch) each swap waits for its vblank, which spaces the
             * two, and published now a Mac at 120 Hz showed fewer (48 a
             * second in A1 against 50-55). A Switch behind with its frames
             * (gdl_vsync_behind) has no time to leave the thread idle. */
            if (gdl_vsync_lead_us() && !gdl_vsync_behind())
                gdl_rt_post(mid_frame_gl, &m, sizeof(m));
            else
                gdl_rt_post_now(mid_frame_gl, &m, sizeof(m));
        }
        return;
    }
    mid_frame_gl(&m);
}

static void mid_frame_gl(void *p)
{
    const MidGl *m = (const MidGl *)p;
    int w = m->w, h = m->h;

    if (!gdl_d3d_present_held(w, h))
        return;
    shot_window(w, h, m->frame, "-game");
    gdl_capture_picture(w, h, 1);
    if (!gdl_rt_here())
        realtime_hold(0.5);
    {
        Uint64 t0 = SDL_GetPerformanceCounter();
        unsigned was = gdl_gl_swap_begin();
        present_note('m');
        SDL_GL_SwapWindow(window);
        present_done();
        gdl_gl_swap_end(was);
        gdl_swap_ticks[1] += SDL_GetPerformanceCounter() - t0;
        gdl_swap_ticks[3]++;
        picture_sent();
    }
}

int gdl_platform_end_frame_polls;
uint64_t gdl_gpu_wait_us;

/* The frame end's GL part: present, shots, capture and swap. With
 * GDL_RENDER_THREAD it runs on the render thread (rt.c). */
typedef struct FrameGl {
    int w, h;
    int behind; /* gdl_vsync_behind */
    int single; /* gdl_vsync_single, session_single */
    uint64_t frame;
} FrameGl;

static void end_frame_gl(void *p);

void gdl_glb_flush(void); /* gl_d3d.c */

/* A LAN or online game keeps its pace by the clock, 34 ms a frame, not by
 * the vblanks. On the Switch a scene whose two pictures just fit the GPU
 * (the Tower after a death) then loses whole refreshes waiting for a
 * picture of the window's to be free, and every console plays slower with
 * it (39 ms a frame). So a console that holds its own game up leaves out
 * the next picture in between, whose drawing is half the work, until it
 * has caught up; never two in a row. gap_us: since the last frame end;
 * waited_us: how much of it the game waited for the render thread. Without
 * that wait something else took the time (another console, the network, a
 * load), and leaving pictures out wouldn't help. */
#define SESSION_FRAME_US 34000
#define SESSION_LATE_US 12000
#define SESSION_WAIT_US 2000
typedef struct SessionLate {
    int late_us; /* behind the pace so far */
    int left_out; /* the last frame's picture was */
} SessionLate;

static int session_leaves_out(SessionLate *s, uint64_t gap_us, uint64_t waited_us)
{
    if (waited_us < SESSION_WAIT_US || gap_us > 3 * SESSION_FRAME_US) {
        s->late_us = 0;
        s->left_out = 0;
        return 0;
    }
    s->late_us += (int)gap_us - SESSION_FRAME_US;
    if (s->late_us < 0)
        s->late_us = 0;
    if (s->late_us > 2 * SESSION_FRAME_US)
        s->late_us = 2 * SESSION_FRAME_US;
    s->left_out = !s->left_out && s->late_us >= SESSION_LATE_US;
    return s->left_out;
}

/* At a frame end in a session. GDL_NET_LATE=0 leaves it out on the Switch,
 * the one console found to need it; 1 turns it on elsewhere. */
static int session_single(void)
{
    static int on = -1;
    static SessionLate s;
    static uint64_t last_us, last_wait;
    static unsigned frames, n;
    uint64_t now, wait, gap;
    int out;

    if (on < 0) {
        const char *e = getenv("GDL_NET_LATE");
#ifdef __SWITCH__
        on = !(e && e[0] == '0');
#else
        on = e && e[0] == '1';
#endif
    }
    if (!on || !gdl_config.interpolate || !gdl_rt_engaged() || !gdl_net_active()) {
        last_us = 0;
        memset(&s, 0, sizeof(s));
        return 0;
    }
    now = gdl_ticks_us(SDL_GetPerformanceCounter(), SDL_GetPerformanceFrequency());
    wait = gdl_rt_frame_wait_us();
    gap = last_us ? now - last_us : 0;
    out = last_us && session_leaves_out(&s, gap, wait - last_wait);
    last_us = now;
    last_wait = wait;
    n += (unsigned)out;
    if (++frames >= 600) {
        if (n)
            printf("gdl: frame %llu: this console fell behind the session: %u of the last %u frames without a "
                   "picture in between\n",
                   (unsigned long long)gdl_clock_frame(), n, frames);
        frames = n = 0;
    }
    return out;
}

void gdl_glb_gpu_frame(void);
int gdl_glb_gpu_done(uint64_t us);
extern int gdl_glb_single;

void gdl_platform_end_frame(void)
{
    int w = gdl_config.width, h = gdl_config.height;

    if (window && gdl_gl_ready() && !gdl_frame_replaying && !gdl_frame_unshown) {
        FrameGl f;
        gl_thread = SDL_ThreadID();
        have_gl_thread = 1;
        SDL_GL_GetDrawableSize(window, &w, &h);
        f.w = w;
        f.h = h;
        f.frame = gdl_clock_frame();
        f.behind = gdl_rt_engaged() ? gdl_vsync_behind() : 0; /* which start, not just whether */
        f.single = gdl_vsync_single() | session_single();
        if (gdl_rt_engaged()) {
            gdl_glb_flush();
            realtime_hold(1.0);
            mid_posted = 0;
            gdl_rt_frame(end_frame_gl, &f, sizeof(f));
            gdl_rt_report();
        } else {
            end_frame_gl(&f);
        }
        if (gdl_rt_wanted() && !gdl_rt_engaged()
#ifdef __ANDROID__
            && !android_background
#endif
        )
            gdl_rt_engage(window, gl_context);
    }
    check_fpu();
#ifdef __SWITCH__
    gdl_nx_rumble_frame();
#endif
    if (!gdl_frame_replaying)
        gdl_audio_frame();
    gdl_timer_frame();
    gdl_clock_advance_frame();
    if (gdl_platform_end_frame_polls && !gdl_platform_poll()) {
        printf("gdl: the window was closed\n");
        fflush(stdout);
        gdl_rt_stop(); /* before any exit handler runs (rt.c) */
        exit(0);
    }
    /* Netplay: this console's pad goes out, and the frame waits for every
     * console's (src/platform/xdk/xapi/net.c). */
    gdl_net_frame();
    gdl_ls_frame(gdl_clock_frame());
    if (gdl_frame_hook)
        gdl_frame_hook();
}

/* The render thread's own: what of its work (gdl_rt_busy_us) went into
 * waiting for the GPU at a frame end, where nouveau spins. */
static uint64_t rt_waits_us;

static void end_frame_gl(void *p)
{
    const FrameGl *f = (const FrameGl *)p;
    int w = f->w, h = f->h;
    uint64_t probe_us = 0, drawn = 0;

    {
        gdl_glb_single = f->single;
        gdl_gl_begin_frame(w, h);
        /* Paced by the vblanks (the Switch): the compositor shows a
         * picture only once the GPU is done with it, and in A1 with
         * GDL_INTERPOLATE (the in-between frame drawn before this swap)
         * the GPU finishes about 10 ms after the swap returns, so a frame
         * end timed from the swap missed its vblank, and the held frame's
         * next draw waited a vblank for a buffer. Waiting here puts the
         * GPU's time in the frame's tail, which the frame clock keeps
         * ahead of the vblank (timer.c). A scene too heavy for that waits
         * for the frame before's GPU work instead, so that this one's goes
         * on while the next is drawn: the window's three pictures are shown
         * in turn, each once the GPU is done with it. */
        if (f->behind) {
            static uint64_t last;
            static int last_which;
            uint64_t busy = gdl_rt_busy_us(), work = busy - rt_waits_us;
            drawn = gdl_clock_us();
            probe_us = gdl_vsync_probe_us(f->behind, last_which == f->behind ? work - last : 0);
            last = work;
            last_which = f->behind;
            gdl_glb_gpu_frame();
            gdl_gpu_wait_us += gdl_clock_us() - drawn;
            rt_waits_us += gdl_rt_busy_us() - busy;
        } else if (gdl_vsync_lead_us()) {
            static void (*finish)(void);
            uint64_t t0;
            if (!finish)
                finish = (void (*)(void))SDL_GL_GetProcAddress("glFinish");
            t0 = gdl_clock_us();
            if (finish)
                finish();
            gdl_gpu_wait_us += gdl_clock_us() - t0;
        }
        shot_window(w, h, f->frame + 1, "");
        gdl_capture_picture(w, h, 0);
        if (!gdl_rt_here())
            realtime_hold(1.0);
        {
            Uint64 t0 = SDL_GetPerformanceCounter();
            unsigned was = gdl_gl_swap_begin();
            present_note('e');
            gdl_timer_picture_sent(f->frame);
            SDL_GL_SwapWindow(window);
            present_done();
            gdl_gl_swap_end(was);
            gdl_swap_ticks[0] += SDL_GetPerformanceCounter() - t0;
            gdl_swap_ticks[2]++;
            picture_sent();
        }
        /* The scene may have room again to wait for this frame's too
         * (timer.c). Its picture is on its way already. */
        if (probe_us) {
            uint64_t busy = gdl_rt_busy_us(), gone = gdl_clock_us() - drawn;
            int fits = gdl_glb_gpu_done(probe_us > gone ? probe_us - gone : 0);
            static int say = -1;
            if (say < 0) {
                const char *e = SDL_getenv("GDL_RT_STATS");
                say = e && e[0] == '1';
            }
            if (say)
                printf("gdl: frame %llu: room for the GPU: %.1f ms, %s in %.1f\n", (unsigned long long)f->frame,
                       (double)probe_us / 1000.0, fits ? "done" : "not done", (double)(gdl_clock_us() - drawn) / 1000.0);
            gdl_vsync_probed(fits);
            rt_waits_us += gdl_rt_busy_us() - busy;
        }
    }
}
