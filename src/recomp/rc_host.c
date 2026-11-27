/* gdlrc: the game's recompiled C on a 64-bit host over the port's XDK
 * lanes (docs/recomp.md): gdlrc.exe on Windows x64, gdlrc.nro on the
 * Switch. What the Win32 boot host (src/platform/boot/boot.c) does around
 * the game, for the parts a headless replay needs: config, platform
 * layer, the fixed clock, the frame end, GDL_FRAMES, GDL_SHOT and the
 * watchdog; its log lines match boot.c's where a replay compares them.
 * Threads and time come from SDL, so the same file serves both hosts. */
#include "rc_x64.h"

#include "gdl_platform.h"

#include <SDL.h>

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mmsystem.h>
#include <dbghelp.h>
#endif

#ifndef GDL_XBE_DEFAULT
#define GDL_XBE_DEFAULT ""
#endif

#ifdef __SWITCH__
/* gdlrc.nro's own folder on the SD card, apart from gdl.nro's
 * (src/platform/switch/nx_init.c): log, env.txt, user/ and crash reports. */
const char gdl_nx_dir[] = "sdmc:/switch/gdlrc";
#endif

extern void (*gdl_d3d_swap_hook)(void);
void gdl_recomp_dump(void);

static volatile uint32_t frames;
static uint32_t max_frames = 1;
static uint64_t clock_us;
static double start_s;
static uint32_t timeout_ms = 60000;
static SDL_mutex *log_lock;
static SDL_atomic_t stopping;
static void frame_stats_dump(void);
#if defined(RC_TRACK_FN) && !defined(_WIN32)
static SDL_atomic_t fn_sampling; /* GDL_RC_SAMPLE */
#endif
#ifdef _WIN32
static volatile LONG sampling; /* GDL_RC_SAMPLE */
static void sample_dump(void);
#endif
#ifdef __SWITCH__
static SDL_threadID main_thread;
static SDL_atomic_t exit_now;
static int exit_code;
#endif

void gdl_boot_log(const char *fmt, ...)
{
    va_list ap;
    if (log_lock)
        SDL_LockMutex(log_lock);
    fputs("boot: ", stderr);
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    fputc('\n', stderr);
    fflush(stderr);
    if (log_lock)
        SDL_UnlockMutex(log_lock);
}

void gdl_boot_exit(int code, const char *why)
{
    if (SDL_AtomicCAS(&stopping, 0, 1) == SDL_FALSE)
        for (;;)
            SDL_Delay(1000);
#ifdef _WIN32
    if (sampling) {
        sampling = 0;
        Sleep(20);
    }
#endif
#if defined(RC_TRACK_FN) && !defined(_WIN32)
    SDL_AtomicSet(&fn_sampling, 0);
    SDL_Delay(5);
#endif
    gdl_boot_log("stop: %s after %u frames (exit %d)", why, frames, code);
    gdl_recomp_dump();
    frame_stats_dump();
#ifdef _WIN32
    sample_dump();
#endif
    fflush(stderr);
#ifdef __SWITCH__
    /* Horizon: the thread that set the platform layer up (the game's, with
     * the GL context) shuts it down and ends, then main returns on the
     * main thread, so libnx's exit runs as it does for gdl.nro. Exiting
     * from the game thread with SDL and GL still up ended in the system's
     * error dialog (hardware run 1); shutting down from main hung (run 2). */
    gdl_platform_shutdown();
    if (SDL_ThreadID() != main_thread) {
        exit_code = code;
        SDL_AtomicSet(&exit_now, 1);
        /* An NRO's exit goes back to the loader in the same process, so
         * no thread of ours may outlive main (run 3 ended in the error
         * dialog with this one still waiting). */
        rc_os_thread_end();
    }
#endif
    rc_os_exit(code);
}

/* The fixed clock the boot glue reads (time()): every read moves it on by
 * 1 us, each frame to the platform clock. */
uint64_t gdl_boot_us(void)
{
    ++clock_us;
    rc_x64_set_tick((uint32_t)(clock_us / 1000u));
    return clock_us;
}

static unsigned env_uint(const char *name, unsigned def)
{
    const char *v = getenv(name);
    return v && *v ? (unsigned)strtoul(v, NULL, 0) : def;
}

static double wall_s(void)
{
    return SDL_GetTicks() / 1000.0;
}

/* GDL_SHOT=N[,M...]: the frame's back buffer as boot-<N>.ppm, as boot.c. */
static void shot(void)
{
#ifdef _WIN32
    typedef void(__stdcall * ReadPixels)(int, int, int, int, unsigned, unsigned, void *);
#else
    typedef void (*ReadPixels)(int, int, int, int, unsigned, unsigned, void *);
#endif
    static ReadPixels read_pixels;
    const char *list = getenv("GDL_SHOT");
    char name[64];
    unsigned char *px;
    FILE *f;
    int y, w = 640, h = 480, want = 0;
    for (; list && *list; list = strchr(list, ',') ? strchr(list, ',') + 1 : "")
        if ((uint32_t)atoi(list) == frames + 1)
            want = 1;
    if (!want || !gdl_gl_ready())
        return;
    if (!read_pixels)
        read_pixels = (ReadPixels)SDL_GL_GetProcAddress("glReadPixels");
    gdl_gl_back_buffer_size(&w, &h);
    px = malloc((size_t)w * h * 3);
    read_pixels(0, 0, w, h, 0x1907 /* GL_RGB */, 0x1401 /* GL_UNSIGNED_BYTE */, px);
    snprintf(name, sizeof name, "boot-%u.ppm", frames + 1);
    f = fopen(name, "wb");
    if (f) {
        fprintf(f, "P6\n%d %d\n255\n", w, h);
        for (y = h - 1; y >= 0; y--)
            fwrite(px + (size_t)y * w * 3, 1, (size_t)w * 3, f);
        fclose(f);
        gdl_boot_log("frame %u saved to %s", frames + 1, name);
    }
    free(px);
}

/* GDL_FRAME_STATS=1: wall time per frame and, with GDL_RC_PROFILE, the
 * part of it the game spent waiting out its frame (GetTickCount polls), in
 * 1 ms bins, printed at the stop. "Busy" is what has to fit in 34 ms. */
#define STAT_BINS 100
static int stats_on = -1;
static uint32_t stat_wall[STAT_BINS + 1], stat_busy[STAT_BINS + 1], stat_n;
static uint64_t stat_last, stat_wait_last;

static void frame_stats(void)
{
    uint64_t now = SDL_GetPerformanceCounter(), f = SDL_GetPerformanceFrequency(), wait = rc_x64_wait_ticks(), w, b;
    if (stats_on < 0)
        stats_on = env_uint("GDL_FRAME_STATS", 0) != 0;
    if (!stats_on)
        return;
    if (stat_last) {
        w = (now - stat_last) * 1000u / f;
        {
            uint64_t span = now - stat_last, waited = (wait - stat_wait_last) * f / rc_os_tick_freq();
            b = (waited < span ? span - waited : 0) * 1000u / f;
        }
        stat_wall[w < STAT_BINS ? w : STAT_BINS]++;
        stat_busy[b < STAT_BINS ? b : STAT_BINS]++;
        stat_n++;
    }
    stat_last = now;
    stat_wait_last = wait;
}

static void frame_stats_dump(void)
{
    char line[512];
    int b, n;
    if (stats_on <= 0 || !stat_n)
        return;
    for (n = 0, b = 0; b <= STAT_BINS; b++)
        if (stat_wall[b])
            n += snprintf(line + n, sizeof line - n, " %d:%u", b, stat_wall[b]);
    gdl_boot_log("frame stats: %u frames; wall ms:count%s", stat_n, line);
    for (n = 0, b = 0; b <= STAT_BINS; b++)
        if (stat_busy[b])
            n += snprintf(line + n, sizeof line - n, " %d:%u", b, stat_busy[b]);
    gdl_boot_log("frame stats: busy ms:count%s", line);
}

static void frame_end(void)
{
    frame_stats();
    shot();
    if (!gdl_platform_poll())
        gdl_boot_exit(0, "window closed");
    gdl_platform_end_frame();
    frames++;
    if (clock_us < gdl_clock_us())
        clock_us = gdl_clock_us();
    rc_x64_set_tick((uint32_t)(clock_us / 1000u));
    if (frames <= 10 || frames % 600 == 0)
        gdl_boot_log("frame %u (%.1f s wall)", frames, wall_s() - start_s);
    if (max_frames && frames >= max_frames)
        gdl_boot_exit(0, "frame limit");
}

#ifdef _WIN32
/* Faults in the C: where, in game addresses when they fall in the window. */
static LONG CALLBACK on_exception(EXCEPTION_POINTERS *e)
{
    EXCEPTION_RECORD *r = e->ExceptionRecord;
    DWORD code = r->ExceptionCode;
    if (code == 0xE06D7363 || (code & 0xF0000000u) == 0x40000000u)
        return EXCEPTION_CONTINUE_SEARCH;
    gdl_boot_log("exception %08lX at host %p; game esp %08X eax %08X ecx %08X edx %08X", code,
                 r->ExceptionAddress, R.esp, R.eax, R.ecx, R.edx);
    if (code == EXCEPTION_ACCESS_VIOLATION && r->NumberParameters >= 2) {
        uint64_t a = r->ExceptionInformation[1], off = a - (uint64_t)(uintptr_t)rc_mem;
        if (off < ((uint64_t)1 << 32))
            gdl_boot_log("  %s of game address %08X", r->ExceptionInformation[0] ? "write" : "read",
                         (uint32_t)off);
        else
            gdl_boot_log("  %s of host %p", r->ExceptionInformation[0] ? "write" : "read", (void *)a);
    }
    gdl_boot_exit(6, "exception");
    return EXCEPTION_CONTINUE_SEARCH;
}
#endif

#ifdef _WIN32
/* GDL_RC_SAMPLE=1: the game thread's program counter every millisecond,
 * counted by generated function and printed at the stop (rc_x64.c). */
static HANDLE game_handle;

#define MAX_SAMPLES (1u << 20)
static DWORD64 *samples;
static uint32_t nsamples;

/* At the stop: the busiest functions by name (DbgHelp and the PDB):
 * rc_XXXXXXXX is the game's function at that address, the rest is host. */
static void sample_dump(void)
{
    typedef struct { DWORD64 at; uint32_t n; char name[64]; } Fn;
    Fn *fns;
    uint32_t nf = 0, i, j, r;
    char buf[sizeof(SYMBOL_INFO) + 256];
    SYMBOL_INFO *si = (SYMBOL_INFO *)buf;
    if (!nsamples)
        return;
    fns = calloc(nsamples, sizeof *fns);
    SymSetOptions(SYMOPT_UNDNAME | SYMOPT_DEFERRED_LOADS);
    SymInitialize(GetCurrentProcess(), NULL, TRUE);
    for (i = 0; i < nsamples; i++) {
        DWORD64 at = 0, disp = 0;
        const char *name = "?";
        memset(buf, 0, sizeof buf);
        si->SizeOfStruct = sizeof(SYMBOL_INFO);
        si->MaxNameLen = 255;
        if (SymFromAddr(GetCurrentProcess(), samples[i], &disp, si)) {
            at = si->Address;
            name = si->Name;
        }
        for (j = 0; j < nf && fns[j].at != at; j++)
            ;
        if (j == nf) {
            fns[nf].at = at;
            snprintf(fns[nf].name, sizeof fns[nf].name, "%s", name);
            nf++;
        }
        fns[j].n++;
    }
    gdl_boot_log("samples: %u of the game thread", nsamples);
    for (r = 0; r < 40; r++) {
        uint32_t best = nf;
        for (j = 0; j < nf; j++)
            if (fns[j].n && (best == nf || fns[j].n > fns[best].n))
                best = j;
        if (best == nf)
            break;
        gdl_boot_log("samples:   %5.1f%% %s", 100.0 * fns[best].n / nsamples, fns[best].name);
        fns[best].n = 0;
    }
    free(fns);
}

static DWORD WINAPI sample_thread(void *arg)
{
    CONTEXT c;
    (void)arg;
    timeBeginPeriod(1);
    while (sampling) {
        Sleep(1);
        if (!game_handle || SuspendThread(game_handle) == (DWORD)-1)
            continue;
        c.ContextFlags = CONTEXT_CONTROL;
        if (GetThreadContext(game_handle, &c) && nsamples < MAX_SAMPLES)
            samples[nsamples++] = c.Rip;
        ResumeThread(game_handle);
    }
    return 0;
}
#endif

#if defined(RC_TRACK_FN) && !defined(_WIN32)
/* GDL_RC_SAMPLE=1 without thread contexts: the running function, from
 * rc_cur_fn, every millisecond. */

static int SDLCALL fn_sample_thread(void *arg)
{
    (void)arg;
    while (SDL_AtomicGet(&fn_sampling)) {
        SDL_Delay(1);
        rc_x64_sample_fn();
    }
    return 0;
}
#endif

static int SDLCALL game_main(void *arg)
{
    (void)arg;
    if (gdl_platform_init() != 0)
        gdl_boot_exit(2, "platform init failed");
    gdl_d3d_swap_hook = frame_end;
#if defined(RC_TRACK_FN) && !defined(_WIN32)
    if (env_uint("GDL_RC_SAMPLE", 0)) {
        SDL_AtomicSet(&fn_sampling, 1);
        SDL_DetachThread(SDL_CreateThread(fn_sample_thread, "sample", NULL));
    }
#endif
#ifdef _WIN32
    if (env_uint("GDL_RC_SAMPLE", 0)) {
        DuplicateHandle(GetCurrentProcess(), GetCurrentThread(), GetCurrentProcess(), &game_handle, 0, FALSE,
                        DUPLICATE_SAME_ACCESS);
        samples = malloc(MAX_SAMPLES * sizeof *samples);
        sampling = 1;
        CreateThread(NULL, 0, sample_thread, NULL, 0, NULL);
    }
#endif
    gdl_platform_set_vsync(gdl_config.vsync);
    rc_x64_run();
    gdl_boot_exit(0, "main returned");
    return 0;
}

/* The C nests a host call per game call (GDL_RC_STACK_MB to try others). */
#ifdef __SWITCH__
#define GAME_STACK_MB 16
#else
#define GAME_STACK_MB 256
#endif

int main(int argc, char **argv)
{
    const char *xbe;
    SDL_Thread *game;
    (void)argc;
    (void)argv;
#ifdef __SWITCH__
    /* GDL_NAME=value arguments (nxlink passes them after the NRO) win over
     * env.txt, so a test run needn't touch the player's env.txt. */
    for (int i = 1; i < argc; i++) {
        char *eq = argv[i] ? strchr(argv[i], '=') : NULL;
        if (eq && strncmp(argv[i], "GDL_", 4) == 0) {
            *eq = 0;
            setenv(argv[i], eq + 1, 1);
            *eq = '=';
        }
    }
#endif
    xbe = getenv("GDL_XBE");
#ifdef _WIN32
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
#endif
    SDL_SetMainReady();
#ifdef __SWITCH__
    main_thread = SDL_ThreadID();
#endif
    log_lock = SDL_CreateMutex();
    start_s = wall_s();
    gdl_config_load();
    max_frames = env_uint("GDL_FRAMES", gdl_config.headless ? 1 : 0);
#ifdef _WIN32
    if (gdl_config.headless)
        SetPriorityClass(GetCurrentProcess(), BELOW_NORMAL_PRIORITY_CLASS);
#endif
    timeout_ms = env_uint("GDL_TIMEOUT", 60) * 1000u;
    if (!xbe || !*xbe)
        xbe = GDL_XBE_DEFAULT;
    gdl_boot_log("gdlrc: %u frames, timeout %u s", max_frames, timeout_ms / 1000);
    if (rc_x64_init(xbe) != 0)
        gdl_boot_exit(2, "recomp init failed");
    if ((gdl_config.aspect > 0.0f || gdl_config.aspect_auto) && env_uint("GDL_WIDE_VIEW", 1))
        rc_wide_install();
#ifdef _WIN32
    AddVectoredExceptionHandler(1, on_exception);
#endif
    game = SDL_CreateThreadWithStackSize(game_main, "game",
                                         (size_t)env_uint("GDL_RC_STACK_MB", GAME_STACK_MB) << 20, NULL);
    if (!game)
        gdl_boot_exit(2, "no game thread");
    /* The watchdog: a run only fails for want of frames. */
    for (;;) {
        uint32_t seen = frames, waited = 0;
        while (waited < timeout_ms && frames == seen) {
            SDL_Delay(100);
            waited += 100;
#ifdef __SWITCH__
            if (SDL_AtomicGet(&exit_now)) {
                /* The game thread ends itself; waiting for it also closes
                 * it, which gives back its stack. libnx maps a thread's
                 * stack out of the heap, and the loader hands the next NRO
                 * the same heap, so a thread never closed left a hole in
                 * it: a second launch in one takeover stopped on its first
                 * large allocation. */
                SDL_WaitThread(game, NULL);
                return exit_code;
            }
#endif
        }
        if (frames == seen) {
            gdl_boot_log("no frame for %u s; game esp %08X", timeout_ms / 1000, R.esp);
            gdl_boot_exit(5, "timeout");
        }
    }
    return 0;
}
