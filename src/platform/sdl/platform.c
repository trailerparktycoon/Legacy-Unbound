#include "gdl_platform.h"
#include "gdl_net.h"

#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef __SWITCH__
#include "../switch/nx_platform.h"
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

static int open_window(void)
{
    Uint32 flags = SDL_WINDOW_OPENGL | SDL_WINDOW_ALLOW_HIGHDPI | SDL_WINDOW_RESIZABLE;
    int w = gdl_config.width, h = gdl_config.height;

#ifdef __SWITCH__
    /* The whole screen, at the mode the console starts in; docking
     * resizes it (handle_host). */
    gdl_nx_screen_size(&w, &h);
#endif
    if (gdl_config.headless)
        flags |= SDL_WINDOW_HIDDEN;
    if (w <= 0 || h <= 0)
        default_window_size(&w, &h);
    window_w = w;
    window_h = h;
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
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
    if (!gl_context) {
        fprintf(stderr, "gdl: no GL 3.3 core context: %s\n", SDL_GetError());
        return -1;
    }
    /* Headless runs are paced by the fixed clock, not by vsync. */
    SDL_GL_SetSwapInterval(gdl_config.headless ? 0 : 1);
    if (gdl_config.fullscreen)
        gdl_platform_set_fullscreen(1);
    return gdl_gl_init();
}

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

uint64_t gdl_platform_set_vsync(int on)
{
    SDL_DisplayMode mode;
    uint64_t period = 0;
    int hz = 0, n = 0;

    if (!window || !gl_context)
        return 0;
    if (on && SDL_GetWindowDisplayMode(window, &mode) == 0)
        hz = mode.refresh_rate;
    if (hz > 0) {
        /* The vblanks closest to the game's 34 ms frame. */
        n = (34 * hz + 500) / 1000;
        if (n < 1)
            n = 1;
        period = 1000000u * (uint64_t)n / (uint64_t)hz;
        if (period < 34000u * 97 / 100 || period > 34000u * 103 / 100) {
            fprintf(stderr, "gdl: vsync off: %d Hz has no frame near the game's 29.4 fps\n", hz);
            period = 0;
        /* GDL_INTERPOLATE shows two pictures a frame (gl_d3d.c), the second
         * from the game's wait half way through it: half the interval. */
        } else if (SDL_GL_SetSwapInterval(gdl_config.interpolate && n > 1 ? n / 2 : n) != 0) {
            fprintf(stderr, "gdl: vsync off: swap interval %d: %s\n", n, SDL_GetError());
            period = 0;
        } else {
            fprintf(stderr, "gdl: vsync on: %d Hz, every %d vblanks (%.2f fps)\n", hz, n, 1e6 / period);
        }
    } else if (on) {
        fprintf(stderr, "gdl: vsync off: the display's refresh rate is unknown\n");
    }
    if (!period)
        SDL_GL_SetSwapInterval(0);
#ifdef __SWITCH__
    /* The frame clock lines frames up with the vblanks (timer.c), as a
     * swap here doesn't wait for one. */
    if (period)
        gdl_nx_vsync_start();
#endif
    gdl_clock_set_vsync(period);
    return period;
}

int gdl_platform_init(void)
{
    if (gdl_config.headless) {
        /* Before SDL_Init: dummy audio, and no pads or haptics opened. */
        SDL_SetHint(SDL_HINT_AUDIODRIVER, "dummy");
    }
    /* Alt+Tab out of fullscreen leaves the game where it is. */
    SDL_SetHint(SDL_HINT_VIDEO_MINIMIZE_ON_FOCUS_LOSS, "0");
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
    if (!gdl_config.headless)
        SDL_InitSubSystem(SDL_INIT_GAMECONTROLLER);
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

    if (last && now - last > freq && gdl_clock_frame() > 2) {
        uint64_t us = (now - last) * 1000000u / freq;
        host.suspends++;
        host.resumes++;
        printf("gdl: frozen %llu ms with no applet message; the clock skips it\n",
               (unsigned long long)(us / 1000));
        gdl_clock_skip_us(us - 1000000u / GDL_FRAME_RATE);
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
        if (window)
            SDL_SetWindowSize(window, w, h);
        gdl_nx_vsync_mode_changed();
    }
    if (!gdl_nx_focused() && !suspended)
        suspend();
    else if (gdl_nx_focused() && suspended)
        resume();
    return suspended;
}
#else
static int handle_host(void)
{
    return 0;
}
#endif

/* Alt+Enter (either Alt, either Enter) and F11. */
static int is_fullscreen_key(const SDL_KeyboardEvent *k)
{
    SDL_Keycode sym = k->keysym.sym;

    if (sym == SDLK_F11)
        return 1;
    return (sym == SDLK_RETURN || sym == SDLK_KP_ENTER) && (k->keysym.mod & KMOD_ALT);
}

int gdl_platform_poll(void)
{
    SDL_Event ev;

    for (;;) {
        while (SDL_PollEvent(&ev)) {
            if (ev.type == SDL_QUIT)
                return 0;
            if ((ev.type == SDL_KEYDOWN || ev.type == SDL_KEYUP) && is_fullscreen_key(&ev.key)) {
                if (ev.type == SDL_KEYDOWN && !ev.key.repeat)
                    gdl_platform_set_fullscreen(!fullscreen);
                continue;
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
        fprintf(stderr, "gdl: frame %llu: x87 control word was 0x%04X; set back to 0x%04X\n",
                (unsigned long long)gdl_clock_frame(), (unsigned)was, (unsigned)gdl_fpu_control_word());
}

/* GDL_SHOT_WINDOW=N[,M...]: the window as presented on frame N, letterbox
 * and all, as window-<N>.ppm in the working directory. */
static void shot_window(int w, int h, uint64_t want, const char *suffix)
{
    const char *list = getenv("GDL_SHOT_WINDOW");
    char name[64];

    for (; list && *list; list = strchr(list, ',') ? strchr(list, ',') + 1 : "") {
        if ((uint64_t)strtoull(list, NULL, 10) != want)
            continue;
        snprintf(name, sizeof name, "window-%llu%s.ppm", (unsigned long long)want, suffix);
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

/* GDL_INTERPOLATE: the game's own frame, held back at its end while the
 * in-between frame was shown, goes to the window now (from GetTickCount,
 * half a frame on). Only the thread that draws may; any other returns.
 * With GDL_SHOT_WINDOW it is saved as window-<N>-game.ppm: frame N as the
 * game drew it, where window-<N>.ppm is then the one between N-1 and N. */
void gdl_platform_mid_frame(void)
{
    int w, h;

    if (!window || !gdl_gl_ready() || !have_gl_thread || SDL_ThreadID() != gl_thread)
        return;
    SDL_GL_GetDrawableSize(window, &w, &h);
    if (!gdl_d3d_present_held(w, h))
        return;
    shot_window(w, h, gdl_clock_frame(), "-game");
    {
        Uint64 t0 = SDL_GetPerformanceCounter();
        SDL_GL_SwapWindow(window);
        gdl_swap_ticks[1] += SDL_GetPerformanceCounter() - t0;
        gdl_swap_ticks[3]++;
    }
}

int gdl_platform_end_frame_polls;
uint64_t gdl_gpu_wait_us;

void gdl_platform_end_frame(void)
{
    int w = gdl_config.width, h = gdl_config.height;

    if (window && gdl_gl_ready()) {
        gl_thread = SDL_ThreadID();
        have_gl_thread = 1;
        SDL_GL_GetDrawableSize(window, &w, &h);
        gdl_gl_begin_frame(w, h);
        /* Paced by the vblanks (the Switch): the compositor shows a
         * picture only once the GPU is done with it, and in A1 with
         * GDL_INTERPOLATE (the in-between frame drawn before this swap)
         * the GPU finishes about 10 ms after the swap returns, so a frame
         * end timed from the swap missed its vblank, and the held frame's
         * next draw waited a vblank for a buffer. Waiting here puts the
         * GPU's time in the frame's tail, which the frame clock keeps
         * ahead of the vblank (timer.c). */
        if (gdl_vsync_lead_us()) {
            static void (*finish)(void);
            uint64_t t0;
            if (!finish)
                finish = (void (*)(void))SDL_GL_GetProcAddress("glFinish");
            t0 = gdl_clock_us();
            if (finish)
                finish();
            gdl_gpu_wait_us += gdl_clock_us() - t0;
        }
        shot_window(w, h, gdl_clock_frame() + 1, "");
        {
            Uint64 t0 = SDL_GetPerformanceCounter();
            SDL_GL_SwapWindow(window);
            gdl_swap_ticks[0] += SDL_GetPerformanceCounter() - t0;
            gdl_swap_ticks[2]++;
        }
    }
    check_fpu();
#ifdef __SWITCH__
    gdl_nx_rumble_frame();
#endif
    gdl_audio_frame();
    gdl_timer_frame();
    gdl_clock_advance_frame();
    if (gdl_platform_end_frame_polls && !gdl_platform_poll()) {
        printf("gdl: the window was closed\n");
        fflush(stdout);
        exit(0);
    }
    /* Netplay: this console's pad goes out, and the frame waits for every
     * console's (src/platform/xdk/xapi/net.c). */
    gdl_net_frame();
    if (gdl_frame_hook)
        gdl_frame_hook();
}
