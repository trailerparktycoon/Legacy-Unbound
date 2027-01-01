/* The run files and crash report for the Android game build
 * (docs/android.md), the trail linux_crash.c leaves on Linux: exit-state.txt
 * and crash-*.txt in the app's files folder with gdl.ini and gdl.log
 * (main.c sends the log there). The newest 5 crash reports are kept.
 *
 * - exit-state.txt is removed at start and written "clean" at a normal
 *   exit (gdl_run_exit_state: "no game data" when the disc couldn't be
 *   used); a crash leaves it missing, the watchdog writes "watchdog".
 * - A fatal signal on any thread (SIGSEGV, SIGBUS, SIGILL, SIGFPE,
 *   SIGABRT) writes crash-<UTC time>.txt and the log with the signal, the
 *   faulting address, the registers and the call chain, each address as
 *   gdl+0x<offset> in libmain.so (llvm-addr2line -e libmain.so -f -C on
 *   the unstripped one in the build). Then Android's own handler runs as
 *   it would have (debuggerd's tombstone and the logcat backtrace).
 *
 * Started from gdl_game_main (entry.c), not before main as on Linux: the
 * app's folders are only known once SDLActivity is up. Rollback's page
 * protection (netstate_wp.c) installs its SIGSEGV handler after this one
 * and hands it every fault that isn't its own. */

#include <dlfcn.h>
#include <pthread.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <ucontext.h>
#include <unistd.h>
#include <unwind.h>

#include "gdl_run.h"
#include "gdl_update.h"

#define GDL_CRASH_FRAMES 32

static const int sigs[] = {SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGABRT};
static struct sigaction prev[sizeof(sigs) / sizeof(sigs[0])];

static uintptr_t exe_base(void)
{
    Dl_info di;
    if (dladdr((void *)&exe_base, &di) && di.dli_fbase)
        return (uintptr_t)di.dli_fbase;
    return 0;
}

static void put_addr(FILE *f, const char *label, uintptr_t a)
{
    Dl_info di;
    uintptr_t base = exe_base();

    if (dladdr((void *)a, &di) && di.dli_fbase && (uintptr_t)di.dli_fbase != base) {
        const char *name = di.dli_fname ? strrchr(di.dli_fname, '/') : NULL;
        fprintf(f, "%s %016llx %s+0x%llx\n", label, (unsigned long long)a,
                name ? name + 1 : (di.dli_fname ? di.dli_fname : "?"),
                (unsigned long long)(a - (uintptr_t)di.dli_fbase));
    } else {
        fprintf(f, "%s %016llx gdl+0x%llx\n", label, (unsigned long long)a,
                (unsigned long long)(a - base));
    }
}

static const char *sig_name(int sig)
{
    switch (sig) {
    case SIGSEGV: return "SIGSEGV (access violation)";
    case SIGBUS: return "SIGBUS (misaligned or unmapped access)";
    case SIGILL: return "SIGILL (illegal instruction)";
    case SIGFPE: return "SIGFPE (arithmetic)";
    case SIGABRT: return "SIGABRT (abort)";
    default: return "signal";
    }
}

/* bionic has backtrace() only from API 33: the unwinder's walk instead. */
typedef struct Walk {
    FILE *f;
    int n;
} Walk;

static _Unwind_Reason_Code walk_frame(struct _Unwind_Context *ctx, void *arg)
{
    Walk *w = (Walk *)arg;
    char label[32];
    uintptr_t pc = (uintptr_t)_Unwind_GetIP(ctx);

    if (!pc || w->n >= GDL_CRASH_FRAMES)
        return _URC_END_OF_STACK;
    snprintf(label, sizeof(label), "gdl: crash:   #%-2d", w->n++);
    put_addr(w->f, label, pc);
    return _URC_NO_REASON;
}

static _Unwind_Reason_Code walk_none(struct _Unwind_Context *ctx, void *arg)
{
    (void)ctx;
    (void)arg;
    return _URC_END_OF_STACK;
}

static void report(FILE *f, int sig, siginfo_t *si, ucontext_t *uc)
{
    char label[32];
    int i;
    uintptr_t fault = (uintptr_t)si->si_addr;
    Walk w = {f, 0};

    fprintf(f, "gdl: crash: %s, signal %d code %d\n", sig_name(sig), sig, si->si_code);
    if (sig == SIGSEGV || sig == SIGBUS)
        fprintf(f, "gdl: crash: address %016llx\n", (unsigned long long)fault);
    /* tools/symbolize.py picks the version's symbols by this line. */
    fprintf(f, "gdl: crash: version %s\n", gdl_version());
    fprintf(f, "gdl: crash: gdl (libmain.so) at %016llx\n", (unsigned long long)exe_base());
    if (uc) {
        const struct sigcontext *m = &uc->uc_mcontext;
        put_addr(f, "gdl: crash: pc", (uintptr_t)m->pc);
        put_addr(f, "gdl: crash: lr", (uintptr_t)m->regs[30]);
        for (i = 0; i < 29; i++)
            fprintf(f, "gdl: crash:   x%-2d %016llx\n", i, (unsigned long long)m->regs[i]);
        fprintf(f, "gdl: crash:   fp  %016llx\ngdl: crash:   sp  %016llx\n", (unsigned long long)m->regs[29],
                (unsigned long long)m->sp);
        /* The frame records from the faulting frame (the game builds with
         * them, the top CMakeLists.txt). */
        {
            const uintptr_t *fp = (const uintptr_t *)(uintptr_t)m->regs[29];
            /* A library built without frame pointers leaves anything there:
             * followed only up this thread's own stack. */
            uintptr_t sp = (uintptr_t)m->sp;
            for (i = 0; i < 16 && ((uintptr_t)fp & 7) == 0 && (uintptr_t)fp - sp < (8u << 20); i++) {
                if (!fp[1])
                    break;
                snprintf(label, sizeof(label), "gdl: crash:   fp#%-2d", i);
                put_addr(f, label, fp[1]);
                if ((const uintptr_t *)fp[0] <= fp)
                    break;
                fp = (const uintptr_t *)fp[0];
            }
        }
    }
    _Unwind_Backtrace(walk_frame, &w);
    fflush(f);
}

static FILE *spare; /* opened at start: fopen needs malloc, whose lock a heap error may hold */

static void on_crash(int sig, siginfo_t *si, void *ctx)
{
    static volatile int busy;
    static volatile pthread_t owner;
    char path[1200];
    time_t t = time(NULL);
    struct tm tm;
    FILE *f;
    size_t i;

    if (__atomic_exchange_n(&busy, 1, __ATOMIC_SEQ_CST)) {
        if (pthread_equal(owner, pthread_self())) /* the report itself crashed */
            _exit(128 + sig);
        for (;;) /* a second thread: let the first finish */
            pause();
    }
    owner = pthread_self();
    signal(SIGALRM, SIG_DFL);
    alarm(5); /* the report may wait for a lock the crash holds: end the game anyway */
    gmtime_r(&t, &tm);
    snprintf(path, sizeof(path), "%s/crash-%04d%02d%02d-%02d%02d%02d.txt", gdl_run_dir(), tm.tm_year + 1900,
             tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec);
    fflush(stdout);
    report(stderr, sig, si, (ucontext_t *)ctx);
    f = spare ? freopen(path, "w", spare) : fopen(path, "w");
    if (f) {
        setvbuf(f, NULL, _IONBF, 0);
        report(f, sig, si, (ucontext_t *)ctx);
        fclose(f);
        fprintf(stderr, "gdl: crash: report %s\n", path);
    }
    fflush(stderr);
    alarm(0);
    /* Android's handlers back, then the same signal: a fault happens
     * again on return, an abort is raised again. */
    for (i = 0; i < sizeof(sigs) / sizeof(sigs[0]); i++)
        sigaction(sigs[i], &prev[i], NULL);
    if (sig == SIGABRT)
        raise(sig);
}

static void exit_clean(void)
{
    FILE *f = fopen(gdl_run_path("exit-state.txt"), "w");

    if (f) {
        fprintf(f, "%s\n", gdl_run_exit_state);
        fclose(f);
    }
}

void gdl_android_game_start(void)
{
    static unsigned char altstack[64 * 1024];
    struct sigaction sa;
    stack_t ss;
    size_t i;

    gdl_run_dir();
    {
        /* Ready now, for the report: the unwinder, the time zone, a file. */
        time_t now = time(NULL);
        struct tm tm;
        _Unwind_Backtrace(walk_none, NULL);
        gmtime_r(&now, &tm);
        spare = fopen("/dev/null", "w");
    }
    memset(&ss, 0, sizeof ss);
    ss.ss_sp = altstack;
    ss.ss_size = sizeof altstack;
    sigaltstack(&ss, NULL);
    memset(&sa, 0, sizeof sa);
    sa.sa_sigaction = on_crash;
    sa.sa_flags = SA_SIGINFO | SA_ONSTACK;
    sigemptyset(&sa.sa_mask);
    for (i = 0; i < sizeof(sigs) / sizeof(sigs[0]); i++)
        sigaction(sigs[i], &sa, &prev[i]);
    remove(gdl_run_path("exit-state.txt"));
    gdl_run_prune();
    atexit(exit_clean);
    printf("gdl: Android game build (the Switch's C), libmain.so at %p\n", (void *)exe_base());
    fflush(stdout);
}
