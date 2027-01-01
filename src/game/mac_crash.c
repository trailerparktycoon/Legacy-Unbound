/* The run files and crash report for the arm64 macOS game build
 * (docs/macos.md), linux_crash.c's trail on a Mac: gdl.log,
 * exit-state.txt, missing.txt, fatal.txt and crash-*.txt in the settings
 * folder with gdl.ini (gdl_run.h; gdl-user in the working folder for
 * headless runs). The newest 5 crash reports are kept.
 *
 * - GDL_LOG=<file> sends stdout and stderr there; the last run's becomes
 *   previous-run.log in the settings folder. Without it the log stays on
 *   the terminal (or the launcher's last-run.log).
 * - exit-state.txt is removed at start and written "clean" at a normal
 *   exit (gdl_run_exit_state: "no game data" when the disc couldn't be
 *   used); a crash leaves it missing, the watchdog writes "watchdog".
 * - A fatal signal on any thread (SIGSEGV, SIGBUS, SIGILL, SIGFPE,
 *   SIGABRT) writes crash-<UTC time>.txt and the log with the signal, the
 *   faulting address, the registers and the call chain, each address as
 *   gdl+0x<offset> (atos -o gdl -l 0x100000000 0x100000000+<offset>, or
 *   lldb's image lookup, turns those into functions and lines). Then the
 *   process ends with the signal.
 * - Below 4 GB nothing is mapped already: an arm64 macOS executable's
 *   __PAGEZERO is the whole low 4 GB, so a pointer cut to 32 bits faults
 *   as on the Switch, with nothing to reserve.
 *
 * Rollback's page protection (netstate_wp.c) installs its SIGBUS and
 * SIGSEGV handler after this one and hands it every fault that isn't its
 * own. */

#include <dlfcn.h>
#include <execinfo.h>
#include <pthread.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ucontext.h>
#include <time.h>
#include <unistd.h>

#include "gdl_run.h"
#include "gdl_update.h"

#define GDL_CRASH_FRAMES 32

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
    case SIGBUS: return "SIGBUS (protection fault, misaligned or unmapped access)";
    case SIGILL: return "SIGILL (illegal instruction)";
    case SIGFPE: return "SIGFPE (arithmetic)";
    case SIGABRT: return "SIGABRT (abort)";
    default: return "signal";
    }
}

static void report(FILE *f, int sig, siginfo_t *si, ucontext_t *uc)
{
    void *frames[GDL_CRASH_FRAMES];
    char label[32];
    int n, i;
    uintptr_t fault = (uintptr_t)si->si_addr;

    fprintf(f, "gdl: crash: %s, signal %d code %d\n", sig_name(sig), sig, si->si_code);
    if (sig == SIGSEGV || sig == SIGBUS) {
        fprintf(f, "gdl: crash: address %016llx%s\n", (unsigned long long)fault,
                fault < 0x100000000ull && fault >= 0x10000
                    ? " (below 4 GB: a pointer cut to 32 bits?)" : "");
    }
    /* tools/symbolize.py picks the version's symbols by this line. */
    fprintf(f, "gdl: crash: version %s\n", gdl_version());
    fprintf(f, "gdl: crash: gdl at %016llx\n", (unsigned long long)exe_base());
    if (uc && uc->uc_mcontext) {
        const struct __darwin_arm_thread_state64 *ss = &uc->uc_mcontext->__ss;
        uintptr_t pc = (uintptr_t)__darwin_arm_thread_state64_get_pc(*ss);
        uintptr_t lr = (uintptr_t)__darwin_arm_thread_state64_get_lr(*ss);
        uintptr_t fp0 = (uintptr_t)__darwin_arm_thread_state64_get_fp(*ss);

        put_addr(f, "gdl: crash: pc", pc);
        put_addr(f, "gdl: crash: lr", lr);
        fprintf(f, "gdl: crash:   esr %08x far %016llx\n", (unsigned)uc->uc_mcontext->__es.__esr,
                (unsigned long long)uc->uc_mcontext->__es.__far);
        for (i = 0; i < 29; i++)
            fprintf(f, "gdl: crash:   x%-2d %016llx\n", i, (unsigned long long)ss->__x[i]);
        fprintf(f, "gdl: crash:   fp  %016llx\n", (unsigned long long)fp0);
        fprintf(f, "gdl: crash:   sp  %016llx\n",
                (unsigned long long)__darwin_arm_thread_state64_get_sp(*ss));
        /* The frame-pointer chain from the faulting frame (the game builds
         * with frame records, the top CMakeLists.txt). */
        {
            const uintptr_t *fp = (const uintptr_t *)fp0;
            /* A library built without frame pointers leaves anything there:
             * followed only up this thread's own stack. */
            uintptr_t sp = (uintptr_t)__darwin_arm_thread_state64_get_sp(*ss);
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
    n = backtrace(frames, GDL_CRASH_FRAMES);
    for (i = 0; i < n; i++) {
        snprintf(label, sizeof(label), "gdl: crash:   #%-2d", i);
        put_addr(f, label, (uintptr_t)frames[i]);
    }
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
    /* The folder was found at start (mac_game_start). */
    snprintf(path, sizeof(path), "%s/crash-%04d%02d%02d-%02d%02d%02d.txt", gdl_run_dir(),
             tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec);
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
    signal(sig, SIG_DFL);
    raise(sig);
    _exit(128 + sig);
}

static void exit_clean(void)
{
    FILE *f = fopen(gdl_run_path("exit-state.txt"), "w");

    if (f) {
        fprintf(f, "%s\n", gdl_run_exit_state);
        fclose(f);
    }
}

/* Before main and the game's C++ constructors (this object links ahead of
 * the game's), as linux_crash.c's, so the whole run is in the log and
 * under the crash handler. */
__attribute__((constructor)) static void mac_game_start(void)
{
    static unsigned char altstack[64 * 1024];
    const char *log = getenv("GDL_LOG");
    static const int sigs[] = {SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGABRT};
    struct sigaction sa;
    stack_t ss;
    size_t i;

    gdl_run_dir();
    if (log && *log) {
        /* Started again at the start screen after a netplay session
         * (net_title.c): the same log goes on. */
        const char *again = getenv("GDL_RESTARTED");
        gdl_run_keep_log(log);
        if (freopen(log, again && *again ? "a" : "w", stdout)) {
            setvbuf(stdout, NULL, _IONBF, 0);
            dup2(fileno(stdout), fileno(stderr));
            setvbuf(stderr, NULL, _IONBF, 0);
        }
        printf("gdl: log to %s\n", log);
    }
    {
        /* Ready now, for the report: the unwinder, the time zone, a file. */
        void *one[1];
        time_t now = time(NULL);
        struct tm tm;
        backtrace(one, 1);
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
        sigaction(sigs[i], &sa, NULL);
    remove(gdl_run_path("exit-state.txt"));
    gdl_run_prune();
    atexit(exit_clean);
    printf("gdl: arm64 macOS game build (the Switch's C), gdl at %p, %ld-byte pages\n",
           (void *)exe_base(), (long)getpagesize());
    fflush(stdout);
}
