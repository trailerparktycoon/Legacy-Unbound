/* A progress watchdog for hardware runs (the Switch, and the 64-bit
 * Windows game build, docs/pc64.md, at the end of the file).
 *
 * Hardware run 24 hung on a black screen for its whole 279 s: a stub
 * (FileBufStart) returned 0 and the game waited on audio loading for
 * ever, without spinning in a stub, so nothing said why. With
 * GDL_WATCHDOG=<seconds> (the Switch default is 20, nx_init.c), a thread
 * watches the platform's frame counter (gdl_clock_frame, which the game's
 * D3D Swap advances) and, on the Switch, whose players have it on, the
 * event polls between frames. When nothing has moved for that long, it
 * writes fatal.txt and the log with the frame count, the last stub calls
 * (stub_log.c) and the end of gdl.log when the log goes to a file, marks
 * exit-state.txt "watchdog", then ends the process with svcBreak, as a
 * crash would: the main thread is stuck and can't be joined, and ending
 * the process from another thread while it still runs would break
 * hbloader. The console shows the usual error dialog (the test driver's settle clears
 * it). On a normal exit an atexit handler stops the thread and waits for
 * it, so no thread outlives the game. GDL_WATCHDOG=0 turns it off.
 *
 * The report says where the game's thread is (hardware run 34 hung at frame
 * 5 with no stub to blame): it pauses that thread, reads its registers and
 * logs pc, lr and its frame-pointer chain as NRO offsets. If the launcher
 * refuses those calls, the result codes say so, and the last MBEndFrame
 * caller (a --wrap breadcrumb) still narrows it down. */
#include "gdl_run.h"

#ifdef __SWITCH__
#include <switch.h>

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "gdl_platform.h"

#define GDL_WD_DIR "sdmc:/switch/gdl"

int gdl_stub_recent(int k, const char **name, const void **caller); /* stub_log.c */
unsigned long gdl_stub_calls(void);

static Thread wd_thread;
static volatile int wd_stop;
static int wd_secs;
static Handle wd_main;          /* the game's (main) thread, for its registers */

/* The last MBEndFrame call (mb_main.cpp, wrapped: "LINKER:--wrap=MBEndFrame"),
 * a breadcrumb for when the main thread's registers can't be read. */
static void *volatile wd_endframe_caller;
static volatile unsigned long wd_endframes;
void __real_MBEndFrame(void);

void __wrap_MBEndFrame(void)
{
    wd_endframe_caller = __builtin_return_address(0);
    wd_endframes++;
    __real_MBEndFrame();
}

/* The NRO's base: the code region this function is in (as nx_crash.c). */
static uintptr_t wd_base(void)
{
    MemoryInfo mi;
    u32 pi;

    if (R_SUCCEEDED(svcQueryMemory(&mi, &pi, (u64)(uintptr_t)&wd_base)))
        return (uintptr_t)mi.addr;
    return 0;
}

static void put_addr(FILE *out, const char *what, uintptr_t a, uintptr_t base)
{
    fprintf(out, "gdl: watchdog:   %-4s %016llx (+0x%llx)\n", what, (unsigned long long)a,
            (unsigned long long)(a - base));
}

/* Where the game's thread is: paused (svcSetThreadActivity), its registers
 * (svcGetThreadContext3), then its frame-pointer chain, with offsets for
 * addr2line on gdl.elf. Some launchers refuse these calls; the result codes
 * are logged, and the MBEndFrame breadcrumb is there either way. */
static void put_main_thread(FILE *out, ThreadContext *ctx, Result rc_pause, Result rc_ctx)
{
    uintptr_t base = wd_base();
    const uintptr_t *fp;
    int i;

    fprintf(out, "gdl: watchdog: the game thread: pause rc 0x%x, context rc 0x%x\n",
            (unsigned)rc_pause, (unsigned)rc_ctx);
    if (R_SUCCEEDED(rc_ctx)) {
        put_addr(out, "pc", (uintptr_t)ctx->pc.x, base);
        put_addr(out, "lr", (uintptr_t)ctx->lr, base);
        fp = (const uintptr_t *)(uintptr_t)ctx->fp;
        for (i = 0; i < 16 && fp && ((uintptr_t)fp & 7) == 0; i++) {
            char what[8];
            if (!fp[1])
                break;
            snprintf(what, sizeof what, "#%d", i);
            put_addr(out, what, fp[1], base);
            if ((const uintptr_t *)fp[0] <= fp)
                break;
            fp = (const uintptr_t *)fp[0];
        }
    }
    fprintf(out, "gdl: watchdog: MBEndFrame calls %lu, the last from:\n", wd_endframes);
    if (wd_endframe_caller)
        put_addr(out, "from", (uintptr_t)wd_endframe_caller, base);
}

/* The last lines of gdl.log, when the log goes to the file (not nxlink). */
static void put_log_tail(FILE *out)
{
    char buf[4096];
    FILE *f = fopen(GDL_WD_DIR "/gdl.log", "rb");
    long size;
    size_t n;
    char *p;
    int lines = 0;

    if (!f) {
        fprintf(out, "gdl: watchdog: no gdl.log (the log went to nxlink)\n");
        return;
    }
    fseek(f, 0, SEEK_END);
    size = ftell(f);
    fseek(f, size > (long)sizeof(buf) - 1 ? size - (long)sizeof(buf) + 1 : 0, SEEK_SET);
    n = fread(buf, 1, sizeof(buf) - 1, f);
    fclose(f);
    buf[n] = 0;
    for (p = buf + n; p > buf && lines < 21; p--)
        if (p[-1] == '\n')
            lines++;
    fprintf(out, "gdl: watchdog: the end of gdl.log:\n%s", p);
}

static void report(FILE *out, uint64_t frame, double idle, ThreadContext *ctx, Result rc_pause,
                   Result rc_ctx)
{
    const char *name;
    const void *caller;
    int k;

    fprintf(out, "gdl: watchdog: no new frame for %.0f s (frame %llu, GDL_WATCHDOG=%d); "
            "stopping the game (watchdog code 73)\n", idle, (unsigned long long)frame, wd_secs);
    put_main_thread(out, ctx, rc_pause, rc_ctx);
    fprintf(out, "gdl: watchdog: %lu stub calls so far; the last ones, newest first:\n",
            gdl_stub_calls());
    for (k = 0; gdl_stub_recent(k, &name, &caller); k++)
        fprintf(out, "gdl: watchdog:   %s from %p\n", name, caller);
    put_log_tail(out);
}

static void fire(uint64_t frame, double idle)
{
    FILE *f;
    ThreadContext ctx;
    Result rc_pause = MAKERESULT(Module_Libnx, LibnxError_BadInput), rc_ctx = rc_pause;

    memset(&ctx, 0, sizeof ctx);
    if (wd_main != INVALID_HANDLE) {
        rc_pause = svcSetThreadActivity(wd_main, ThreadActivity_Paused);
        if (R_SUCCEEDED(rc_pause))
            rc_ctx = svcGetThreadContext3(&ctx, wd_main);
    }
    report(stdout, frame, idle, &ctx, rc_pause, rc_ctx);
    fflush(stdout);
    f = fopen(GDL_WD_DIR "/fatal.txt", "w");
    if (f) {
        report(f, frame, idle, &ctx, rc_pause, rc_ctx);
        fclose(f);
    }
    f = fopen(GDL_WD_DIR "/exit-state.txt", "w");
    if (f) {
        fputs("watchdog\n", f);
        fclose(f);
    }
    svcBreak(BreakReason_Panic, 0, 0);
}

/* Alive: a frame, or a pass of the event poll without one (a netplay wait, a
 * page that waits for a button; the game's own loop polls only at a frame's
 * end). The time still is counted in checks, not by the clock: HOME and sleep
 * freeze this thread with the game's while the system's tick runs on. */
static void wd_run(void *arg)
{
    uint64_t last = gdl_clock_frame() + gdl_platform_polls;
    int still = 0;

    (void)arg;
    while (!wd_stop) {
        uint64_t at;

        svcSleepThread(250000000ull); /* 0.25 s */
        at = gdl_clock_frame() + gdl_platform_polls;
        still = at != last || gdl_platform_away ? 0 : still + 1;
        last = at;
        if (still >= wd_secs * 4)
            fire(gdl_clock_frame(), still / 4.0);
    }
}

static void wd_stop_and_join(void)
{
    wd_stop = 1;
    threadWaitForExit(&wd_thread);
    threadClose(&wd_thread);
}

void gdl_watchdog_start(void)
{
    const char *e = getenv("GDL_WATCHDOG");

    wd_secs = e ? atoi(e) : 0;
    wd_main = envGetMainThreadHandle(); /* this runs on the game's thread */
    if (wd_secs <= 0)
        return;
    if (R_FAILED(threadCreate(&wd_thread, wd_run, NULL, NULL, 0x8000, 0x2C, -2))) {
        printf("gdl: watchdog: no thread; off\n");
        return;
    }
    if (R_FAILED(threadStart(&wd_thread))) {
        threadClose(&wd_thread);
        printf("gdl: watchdog: thread didn't start; off\n");
        return;
    }
    atexit(wd_stop_and_join);
    printf("gdl: watchdog: on, %d s without a frame stops the game\n", wd_secs);
    fflush(stdout);
}
#elif defined(_WIN32)
/* The 64-bit Windows game build (docs/pc64.md): the same watchdog, its
 * files in the current folder, and the log's end only when GDL_LOG sends
 * the log to a file (win_crash.c). Off unless GDL_WATCHDOG is set. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include "gdl_platform.h"

int gdl_stub_recent(int k, const char **name, const void **caller); /* stub_log.c */
unsigned long gdl_stub_calls(void);

static HANDLE wd_thread;
static volatile LONG wd_stop;
static int wd_secs;

static void put_log_tail(FILE *out)
{
    char buf[4096];
    const char *path = getenv("GDL_LOG");
    FILE *f = path && *path ? fopen(path, "rb") : NULL;
    long size;
    size_t n;
    char *p;
    int lines = 0;

    if (!f) {
        fprintf(out, "gdl: watchdog: no log file (the log is on the console; GDL_LOG names one)\n");
        return;
    }
    fseek(f, 0, SEEK_END);
    size = ftell(f);
    fseek(f, size > (long)sizeof(buf) - 1 ? size - (long)sizeof(buf) + 1 : 0, SEEK_SET);
    n = fread(buf, 1, sizeof(buf) - 1, f);
    fclose(f);
    buf[n] = 0;
    for (p = buf + n; p > buf && lines < 21; p--)
        if (p[-1] == '\n')
            lines++;
    fprintf(out, "gdl: watchdog: the end of the log:\n%s", p);
}

static void report(FILE *out, uint64_t frame, double idle)
{
    const char *name;
    const void *caller;
    int k;

    fprintf(out, "gdl: watchdog: no new frame for %.0f s (frame %llu, GDL_WATCHDOG=%d); "
            "stopping the game (watchdog code 73)\n", idle, (unsigned long long)frame, wd_secs);
    fprintf(out, "gdl: watchdog: %lu stub calls so far; the last ones, newest first:\n",
            gdl_stub_calls());
    for (k = 0; gdl_stub_recent(k, &name, &caller); k++)
        fprintf(out, "gdl: watchdog:   %s from %p\n", name, caller);
    fflush(out);
    put_log_tail(out);
}

static void fire(uint64_t frame, double idle)
{
    FILE *f = fopen(gdl_run_path("fatal.txt"), "w");

    report(stdout, frame, idle);
    fflush(stdout);
    if (f) {
        report(f, frame, idle);
        fclose(f);
    }
    f = fopen(gdl_run_path("exit-state.txt"), "w");
    if (f) {
        fputs("watchdog\n", f);
        fclose(f);
    }
    /* The main thread is stuck, so this thread ends the process, code 73. */
    TerminateProcess(GetCurrentProcess(), 73);
}

static DWORD WINAPI wd_run(LPVOID arg)
{
    uint64_t last = gdl_clock_frame();
    ULONGLONG since = GetTickCount64();

    (void)arg;
    while (!wd_stop) {
        uint64_t frame;
        double idle;

        Sleep(250);
        frame = gdl_clock_frame();
        if (frame != last) {
            last = frame;
            since = GetTickCount64();
            continue;
        }
        idle = (double)(GetTickCount64() - since) / 1000.0;
        if (idle >= wd_secs)
            fire(frame, idle);
    }
    return 0;
}

static void wd_stop_and_join(void)
{
    InterlockedExchange(&wd_stop, 1);
    WaitForSingleObject(wd_thread, INFINITE);
    CloseHandle(wd_thread);
}

void gdl_watchdog_start(void)
{
    const char *e = getenv("GDL_WATCHDOG");

    wd_secs = e ? atoi(e) : 0;
    if (wd_secs <= 0)
        return;
    wd_thread = CreateThread(NULL, 0, wd_run, NULL, 0, NULL);
    if (!wd_thread) {
        printf("gdl: watchdog: no thread; off\n");
        return;
    }
    atexit(wd_stop_and_join);
    printf("gdl: watchdog: on, %d s without a frame stops the game\n", wd_secs);
    fflush(stdout);
}
#elif defined(__linux__) || defined(__APPLE__)
/* 64-bit Linux (docs/linux.md): the Windows build's watchdog over
 * pthreads, its files in the current folder. Off unless GDL_WATCHDOG is
 * set. The MBEndFrame breadcrumb is there because the link wraps it, as
 * on the Switch. arm64 macOS (docs/macos.md) has the same watchdog
 * without the breadcrumb: Apple's linker has no --wrap. */
#include <pthread.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>

#include "gdl_platform.h"

int gdl_stub_recent(int k, const char **name, const void **caller); /* stub_log.c */
unsigned long gdl_stub_calls(void);

static pthread_t wd_thread;
static volatile int wd_stop;
static int wd_secs;
static void *volatile wd_endframe_caller;
static volatile unsigned long wd_endframes;
#ifdef __linux__
void __real_MBEndFrame(void);

void __wrap_MBEndFrame(void)
{
    wd_endframe_caller = __builtin_return_address(0);
    wd_endframes++;
    __real_MBEndFrame();
}
#endif

static double wd_now(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + ts.tv_nsec / 1e9;
}

static void put_log_tail(FILE *out)
{
    char buf[4096];
    const char *path = getenv("GDL_LOG");
    FILE *f = path && *path ? fopen(path, "rb") : NULL;
    long size;
    size_t n;
    char *p;
    int lines = 0;

    if (!f) {
        fprintf(out, "gdl: watchdog: no log file (the log is on the console; GDL_LOG names one)\n");
        return;
    }
    fseek(f, 0, SEEK_END);
    size = ftell(f);
    fseek(f, size > (long)sizeof(buf) - 1 ? size - (long)sizeof(buf) + 1 : 0, SEEK_SET);
    n = fread(buf, 1, sizeof(buf) - 1, f);
    fclose(f);
    buf[n] = 0;
    for (p = buf + n; p > buf && lines < 21; p--)
        if (p[-1] == '\n')
            lines++;
    fprintf(out, "gdl: watchdog: the end of the log:\n%s", p);
}

static void report(FILE *out, uint64_t frame, double idle)
{
    const char *name;
    const void *caller;
    int k;

    fprintf(out, "gdl: watchdog: no new frame for %.0f s (frame %llu, GDL_WATCHDOG=%d); "
            "stopping the game (watchdog code 73)\n", idle, (unsigned long long)frame, wd_secs);
    fprintf(out, "gdl: watchdog: MBEndFrame calls %lu, the last from %p\n", wd_endframes,
            wd_endframe_caller);
    fprintf(out, "gdl: watchdog: %lu stub calls so far; the last ones, newest first:\n",
            gdl_stub_calls());
    for (k = 0; gdl_stub_recent(k, &name, &caller); k++)
        fprintf(out, "gdl: watchdog:   %s from %p\n", name, caller);
    fflush(out);
    put_log_tail(out);
}

static void fire(uint64_t frame, double idle)
{
    FILE *f = fopen(gdl_run_path("fatal.txt"), "w");

    report(stdout, frame, idle);
    fflush(stdout);
    if (f) {
        report(f, frame, idle);
        fclose(f);
    }
    f = fopen(gdl_run_path("exit-state.txt"), "w");
    if (f) {
        fputs("watchdog\n", f);
        fclose(f);
    }
    /* The main thread is stuck, so this thread ends the process, code 73. */
    _exit(73);
}

static void *wd_run(void *arg)
{
    uint64_t last = gdl_clock_frame();
    double since = wd_now();

    (void)arg;
    while (!wd_stop) {
        uint64_t frame;
        double idle;

        usleep(250000);
        frame = gdl_clock_frame();
        if (frame != last) {
            last = frame;
            since = wd_now();
            continue;
        }
        idle = wd_now() - since;
        if (idle >= wd_secs)
            fire(frame, idle);
    }
    return NULL;
}

static void wd_stop_and_join(void)
{
    __atomic_store_n(&wd_stop, 1, __ATOMIC_SEQ_CST);
    pthread_join(wd_thread, NULL);
}

void gdl_watchdog_start(void)
{
    const char *e = getenv("GDL_WATCHDOG");

    wd_secs = e ? atoi(e) : 0;
    if (wd_secs <= 0)
        return;
    if (pthread_create(&wd_thread, NULL, wd_run, NULL) != 0) {
        printf("gdl: watchdog: no thread; off\n");
        return;
    }
    atexit(wd_stop_and_join);
    printf("gdl: watchdog: on, %d s without a frame stops the game\n", wd_secs);
    fflush(stdout);
}
#else
void gdl_watchdog_start(void)
{
}
#endif
