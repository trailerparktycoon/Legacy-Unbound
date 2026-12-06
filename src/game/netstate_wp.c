/* Rollback's page-protection write tracking (GDL_WT_PROTECT=1, off by
 * default; docs/netstate.md).
 *
 * The undo log (netstate_track.c) needs each page of the game's data, bss
 * and pool copied aside before its first store in an interval. Here the
 * hardware finds those stores: at each interval's start every page of
 * those regions is made read-only; the first store to one faults, the
 * handler copies the page into the undo log and makes it writable again,
 * and the store runs. Every store is seen, whatever code or thread makes
 * it, at a few microseconds per page per interval and nothing per store.
 *
 * - The edges: a region's first and last pages may hold other data
 *   (the platform's, the C library's) that the kernel writes into; they
 *   are never protected and are logged at each interval's start instead.
 * - The kernel's own writes into protected pages (a disc read into the
 *   pool) fail instead of faulting: file.c's pre-read hook makes those
 *   pages writable, logged, first.
 * - Any fault that isn't a store to a protected page of ours goes on as it
 *   would have: the Windows handler returns "continue search"; the
 *   Switch's exception entry hands it to libnx's own (copied below), which
 *   runs the port's crash report (nx_crash.c).
 * - Any thread may fault: the handler takes a spin lock, and so do the
 *   interval's cut and the restore (gdl_wp_lock).
 *
 * pc64 uses VirtualProtect and a vectored exception handler; the Switch
 * svcSetMemoryPermission and an exception entry of its own. */
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "gdl_netstate.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#elif defined(__SWITCH__)
#include <switch.h>
#elif defined(__linux__)
#include <signal.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <ucontext.h>
#include <unistd.h>
#elif defined(__APPLE__)
#include <pthread.h>
#include <signal.h>
#include <sys/mman.h>
#include <sys/ucontext.h>
#include <unistd.h>
#endif

#if defined(__linux__) || defined(__APPLE__)
/* The kernel's page size, read at run time: 16 KB on arm64 macOS
 * (docs/macos.md) and on some Android devices (docs/android.md), 4 KB on
 * x86-64 Linux. */
static uintptr_t wp_page_size(void)
{
    static uintptr_t n;
    if (!n) {
        long v = sysconf(_SC_PAGESIZE);
        n = v >= 4096 ? (uintptr_t)v : 4096u;
    }
    return n;
}
#define WP_PAGE wp_page_size()
#else
#define WP_PAGE 4096u
#endif
#define WP_MAX_RUNS 64
#define WP_MAX_EAGER 512

void gdl_wt_log(uintptr_t a); /* netstate_track.c: copy the page aside (undo log) */

/* The undo log's pages are 4 KB (netstate_track.c); where the kernel's
 * are bigger (16 KB on Apple Silicon and some Android devices), every one of them in the page at a
 * is logged. Elsewhere this is gdl_wt_log. */
static void wt_log_page(uintptr_t a)
{
#if defined(__linux__) || defined(__APPLE__)
    uintptr_t page = a & ~(uintptr_t)(WP_PAGE - 1);
    for (uintptr_t o = 0; o < WP_PAGE; o += 4096u)
        gdl_wt_log(page + o);
#else
    gdl_wt_log(a);
#endif
}

/* The regions become runs of pages the platform lets us make read-only
 * (probed at the start: a run spanning two of the kernel's memory blocks
 * may refuse), and eager pages: the regions' edges and any page that
 * refuses, logged at each interval's start instead. */
static struct {
    int on;
    int nrun;
    struct {
        uintptr_t lo, hi;    /* page aligned */
        unsigned char *prot; /* each page from lo: 1 read-only now */
        unsigned char *hot;  /* intervals a page stays open, logged at each start (hot_n after a fault) */
        size_t npg;
    } r[WP_MAX_RUNS];
    unsigned hot_n;          /* GDL_WT_HOT: 32; 0 every page protected every interval */
    unsigned long long hot_logged;
    int neager;
    uintptr_t eager[WP_MAX_EAGER]; /* an address in each page, inside its region */
    unsigned long long faults, foreign, intervals, unprotectable, stuck;
    size_t pages;
} wp;

static uintptr_t rep_page; /* fault(): the last page faulted, how often running */
static unsigned rep_n;

#ifndef _WIN32
static volatile int wp_lock_word;
#endif

#ifdef _WIN32
static volatile LONG wp_lock_l;

void gdl_wp_lock(void)
{
    while (InterlockedExchange(&wp_lock_l, 1))
        YieldProcessor();
}

void gdl_wp_unlock(void)
{
    InterlockedExchange(&wp_lock_l, 0);
}
#else
void gdl_wp_lock(void)
{
    while (__atomic_exchange_n(&wp_lock_word, 1, __ATOMIC_ACQUIRE))
        ;
}

void gdl_wp_unlock(void)
{
    __atomic_store_n(&wp_lock_word, 0, __ATOMIC_RELEASE);
}
#endif

static int set_ro(uintptr_t a, size_t n, int ro)
{
#ifdef _WIN32
    DWORD old;
    return VirtualProtect((void *)a, n, ro ? PAGE_READONLY : PAGE_READWRITE, &old) ? 0 : -1;
#elif defined(__SWITCH__)
    Result rc = svcSetMemoryPermission((void *)a, n, ro ? Perm_R : Perm_Rw);
    return R_SUCCEEDED(rc) ? 0 : (int)(rc ? rc : 1);
#elif defined(__linux__)
    return mprotect((void *)a, n, ro ? PROT_READ : PROT_READ | PROT_WRITE) == 0 ? 0 : -1;
#elif defined(__APPLE__)
    return mprotect((void *)a, n, ro ? PROT_READ : PROT_READ | PROT_WRITE) == 0 ? 0 : -1;
#else
    (void)a;
    (void)n;
    (void)ro;
    return -1;
#endif
}

int gdl_wp_wanted(void)
{
    static int want = -1;
    if (want < 0) {
        const char *e = getenv("GDL_WT_PROTECT");
#if defined(__SWITCH__)
        want = !(e && *e && atoi(e) <= 0); /* on: the Switch's rollback needs it */
#elif defined(_WIN32) || defined(__linux__) || defined(__APPLE__)
        want = e && atoi(e) > 0; /* off: the PC's checked save is fast enough (the Deck's too) */
#else
        want = 0;
#endif
    }
    return want;
}

int gdl_wp_on(void)
{
    return wp.on;
}

static void install(void);
void gdl_wp_before_write(void *buf, size_t n);

static int add_eager(uintptr_t a)
{
    if (wp.neager >= WP_MAX_EAGER)
        return -1;
    wp.eager[wp.neager++] = a;
    return 0;
}

/* [lo, hi): a run if the whole of it can be made read-only, else its halves
 * in turn, down to single pages, which go eager. */
static int add_run(uintptr_t lo, uintptr_t hi)
{
    if (hi <= lo)
        return 0;
    int r1 = set_ro(lo, hi - lo, 1), r0 = r1 == 0 ? set_ro(lo, hi - lo, 0) : 0;
    if (r1 == 0 || r0 != 0)
        printf("gdl: wt protect: probe 0x%llx-0x%llx (%u pages): read-only rc %d, writable again rc %d\n",
               (unsigned long long)lo, (unsigned long long)hi, (unsigned)((hi - lo) / WP_PAGE), r1, r0);
    if (r0 != 0)
        return -1; /* can't be made writable again: stop (it stays as it is) */
    if (r1 == 0) {
        if (wp.nrun >= WP_MAX_RUNS)
            return -1;
        wp.r[wp.nrun].lo = lo;
        wp.r[wp.nrun].hi = hi;
        wp.r[wp.nrun].npg = (hi - lo) / WP_PAGE;
        wp.r[wp.nrun].prot = (unsigned char *)calloc(wp.r[wp.nrun].npg + 1, 1);
        wp.r[wp.nrun].hot = (unsigned char *)calloc(wp.r[wp.nrun].npg + 1, 1);
        if (!wp.r[wp.nrun].prot || !wp.r[wp.nrun].hot)
            return -1;
        wp.pages += wp.r[wp.nrun].npg;
        wp.nrun++;
        return 0;
    }
    if (hi - lo == WP_PAGE)
        return add_eager(lo);
    {
        uintptr_t mid = lo + ((hi - lo) / WP_PAGE / 2) * WP_PAGE;
        return add_run(lo, mid) != 0 ? -1 : add_run(mid, hi);
    }
}

static void show_log(void);

static void summary(void)
{
    show_log();
    printf("gdl: wt protect: %llu faults in %llu intervals (%llu not ours), %u pages in %d runs, %d logged eagerly; "
           "%llu intervals with a page left writable, %llu restores with one left read-only\n",
           wp.faults, wp.intervals, wp.foreign, (unsigned)wp.pages, wp.nrun, wp.neager, wp.unprotectable, wp.stuck);
    printf("gdl: wt protect: hot pages (GDL_WT_HOT=%u): %llu logged at an interval's start, %.1f an interval\n",
           wp.hot_n, wp.hot_logged, wp.intervals ? (double)wp.hot_logged / (double)wp.intervals : 0.0);
}

/* Run i's pages all read-only (ro 1) or all writable (0), its prot marks
 * kept true. The Switch refuses one call over pages whose permissions
 * differ (some opened by faults), so then each stretch of pages that need
 * the change goes by itself, and a page by itself if that fails too.
 * Returns how many pages couldn't be changed (their marks say so). */
static size_t set_run(int i, int ro)
{
    size_t bad = 0, n = wp.r[i].npg;
    unsigned char *pr = wp.r[i].prot;
    if (!n)
        return 0;
    if (set_ro(wp.r[i].lo, n * WP_PAGE, ro) == 0) {
        memset(pr, ro, n);
        return 0;
    }
    for (size_t p = 0; p < n;) {
        size_t q = p;
        if (pr[p] == ro) {
            p++;
            continue;
        }
        while (q < n && pr[q] != ro)
            q++;
        if (set_ro(wp.r[i].lo + p * WP_PAGE, (q - p) * WP_PAGE, ro) == 0) {
            memset(pr + p, ro, q - p);
        } else {
            for (size_t k = p; k < q; k++)
                if (set_ro(wp.r[i].lo + k * WP_PAGE, WP_PAGE, ro) == 0)
                    pr[k] = (unsigned char)ro;
                else
                    bad++;
        }
        p = q;
    }
    return bad;
}

/* A new interval for run i with hot pages: a page written in the last
 * hot_n intervals (a fault reset its count) stays writable and is logged
 * now, at the interval's start, before any store to it (a copy costs a
 * microsecond, a fault tens on the Switch); every other page goes
 * read-only. The pages that change go stretch by stretch (and page by page
 * if a stretch is refused). Returns the pages that couldn't be protected,
 * left writable and logged. */
static size_t protect_cold(int i)
{
    size_t bad = 0, n = wp.r[i].npg;
    unsigned char *pr = wp.r[i].prot, *hot = wp.r[i].hot;
    for (size_t p = 0; p < n; p++)
        if (hot[p]) {
            hot[p]--;
            if (hot[p]) {
                wt_log_page(wp.r[i].lo + p * WP_PAGE);
                wp.hot_logged++;
            }
        }
    for (size_t p = 0; p < n;) {
        int want = !hot[p];
        size_t q = p;
        if (pr[p] == want) {
            p++;
            continue;
        }
        while (q < n && !hot[q] == want && pr[q] != want)
            q++;
        if (set_ro(wp.r[i].lo + p * WP_PAGE, (q - p) * WP_PAGE, want) == 0) {
            memset(pr + p, want, q - p);
        } else {
            for (size_t k = p; k < q; k++)
                if (set_ro(wp.r[i].lo + k * WP_PAGE, WP_PAGE, want) == 0)
                    pr[k] = (unsigned char)want;
                else if (want)
                    bad++;
        }
        p = q;
    }
    return bad;
}

/* netstate.c's undo_begin: the regions to watch (the game's data, bss and
 * pool; not the host heap blocks, which every save copies whole). */
int gdl_wp_set_regions(const GdlNetRegion *r, int n)
{
    static int said;
    int bad = 0;
    gdl_wp_lock();
    for (int i = 0; i < wp.nrun; i++) {
        if (set_run(i, 0))
            printf("gdl: wt protect: run 0x%llx: pages left read-only\n", (unsigned long long)wp.r[i].lo);
        free(wp.r[i].prot);
        free(wp.r[i].hot);
    }
    wp.nrun = 0;
    wp.neager = 0;
    wp.pages = 0;
    for (int i = 0; i < n && !bad; i++) {
        uintptr_t elo = (uintptr_t)r[i].addr, ehi = elo + r[i].len;
        uintptr_t lo = (elo + WP_PAGE - 1) & ~(uintptr_t)(WP_PAGE - 1), hi = ehi & ~(uintptr_t)(WP_PAGE - 1);
        if (r[i].kind == GDL_NET_REGION_HOST || !r[i].len)
            continue;
        if (hi < lo)
            hi = lo;
        /* The edges, which may hold other data (the platform's, the C
         * library's) that the kernel writes into: never protected. */
        if (elo < lo)
            bad |= add_eager(elo);
        if (hi < ehi)
            bad |= add_eager(hi); /* hi >= lo: never the first edge's page */
        bad |= add_run(lo, hi);
    }
    if (bad) {
        printf("gdl: wt protect: the regions need more than %d runs or %d eager pages\n", WP_MAX_RUNS, WP_MAX_EAGER);
        for (int i = 0; i < wp.nrun; i++) {
            free(wp.r[i].prot);
            free(wp.r[i].hot);
        }
        wp.nrun = 0;
        wp.neager = 0;
        gdl_wp_unlock();
        return -1;
    }
    {
        const char *h = getenv("GDL_WT_HOT");
        wp.hot_n = h && *h ? (unsigned)atoi(h) : 32u;
        if (wp.hot_n > 255)
            wp.hot_n = 255;
    }
    install();
    {
        extern void (*gdl_disc_fread_pre_hook)(void *buf, size_t n); /* file.c */
        gdl_disc_fread_pre_hook = gdl_wp_before_write;
    }
    wp.on = 1;
    gdl_wp_unlock();
    if (!said) {
        said = 1;
        printf("gdl: wt protect: on, %u pages in %d runs, %d logged eagerly\n", (unsigned)wp.pages, wp.nrun,
               wp.neager);
        atexit(summary);
    }
    return 0;
}

/* A new interval: every page read-only again; the eager pages logged now.
 * _held: the caller holds the lock (netstate.c, around the undo log's cut). */
void gdl_wp_interval_held(void)
{
    if (!wp.on)
        return;
    wp.intervals++;
    rep_page = 0; /* a page's first fault of the interval is no repeat */
    show_log();
    for (int i = 0; i < wp.nrun; i++)
        if (wp.hot_n ? protect_cold(i) : set_run(i, 1)) {
            /* Not expected (probed at the start): a page that stays
             * writable is logged now rather than miss a store. */
            for (size_t p = 0; p < wp.r[i].npg; p++)
                if (!wp.r[i].prot[p])
                    wt_log_page(wp.r[i].lo + p * WP_PAGE);
            wp.unprotectable++;
        }
    for (int i = 0; i < wp.neager; i++)
        wt_log_page(wp.eager[i]);
}

void gdl_wp_interval(void)
{
    if (!wp.on)
        return;
    gdl_wp_lock();
    gdl_wp_interval_held();
    gdl_wp_unlock();
}

/* Before a restore (it writes the pages back): everything writable. */
void gdl_wp_open_all_held(void)
{
    if (!wp.on)
        return;
    for (int i = 0; i < wp.nrun; i++)
        if (set_run(i, 0))
            wp.stuck++; /* a page left read-only: its fault opens it later */
}

/* Before a restore writes [a, a + n): its read-only pages writable, without
 * logging them (the caller holds the lock; the restore's writes are the
 * state going back, not a store to log). Only the pages a go-back puts
 * back are opened, and the next interval protects them again: opening
 * every page and protecting them all again cost a system call for each
 * stretch between two hot pages, twice, at every go-back. */
void gdl_wp_open_range_held(uintptr_t a, size_t n)
{
    uintptr_t e = a + n;
    if (!wp.on || !n)
        return;
    for (uintptr_t p = a & ~(uintptr_t)(WP_PAGE - 1); p < e; p += WP_PAGE)
        for (int i = 0; i < wp.nrun; i++)
            if (p >= wp.r[i].lo && p < wp.r[i].hi) {
                size_t k = (p - wp.r[i].lo) / WP_PAGE;
                if (wp.r[i].prot[k]) {
                    if (set_ro(p, WP_PAGE, 0) == 0)
                        wp.r[i].prot[k] = 0;
                    else if (set_run(i, 0))
                        wp.stuck++; /* as gdl_wp_open_all_held */
                }
                break;
            }
}

/* The first faults, for the log (printed at the next interval start, out
 * of the handler): what each was, and the platform call's result. */
#define WP_LOGN 16
static struct {
    unsigned esr, what;
    int rc;
    uintptr_t fa, page;
    unsigned long tid;
} wplog[WP_LOGN];
static volatile int wplog_n, wplog_shown;

static unsigned long wp_tid(void)
{
#ifdef _WIN32
    return (unsigned long)GetCurrentThreadId();
#elif defined(__SWITCH__)
    return (unsigned long)threadGetCurHandle();
#elif defined(__linux__)
    return (unsigned long)syscall(SYS_gettid);
#elif defined(__APPLE__)
    uint64_t t = 0;
    pthread_threadid_np(NULL, &t);
    return (unsigned long)t;
#else
    return 0;
#endif
}

static void note(unsigned esr, uintptr_t fa_, uintptr_t page, int rc, unsigned what)
{
    int n = wplog_n;
    if (n < WP_LOGN) {
        wplog[n].esr = esr;
        wplog[n].fa = fa_;
        wplog[n].page = page;
        wplog[n].rc = rc;
        wplog[n].what = what;
        wplog[n].tid = wp_tid();
        wplog_n = n + 1;
    }
}

/* One page of a store: 1 handled (logged and writable now, or writable
 * already: a race), 0 not ours. */
static int open_page(uintptr_t a, unsigned esr, uintptr_t fa_)
{
    for (int i = 0; i < wp.nrun; i++)
        if (a >= wp.r[i].lo && a < wp.r[i].hi) {
            size_t p = (a - wp.r[i].lo) / WP_PAGE;
            uintptr_t page = wp.r[i].lo + p * WP_PAGE;
            int rc;
            if (!wp.r[i].prot[p]) {
                /* Writable again by the time we had the lock (another
                 * thread's fault on it, the start's probe, a restore):
                 * the store runs again and goes through. Made writable
                 * again in case it isn't. */
                rc = set_ro(page, WP_PAGE, 0);
                note(esr, fa_, page, rc, 3);
                return rc == 0;
            }
            wt_log_page(page);
            rc = set_ro(page, WP_PAGE, 0);
            note(esr, fa_, page, rc, rc == 0 ? 1 : 2);
            if (rc != 0)
                return 0;
            wp.r[i].prot[p] = 0;
            wp.r[i].hot[p] = (unsigned char)(wp.hot_n ? wp.hot_n + 1 : 0); /* +1: the next start counts it down */
            wp.faults++;
            return 1;
        }
    return 0;
}

/* The core: a store to address a faulted. 1 when it was a protected page of
 * ours (now logged and writable), else 0 (the crash path). A store that
 * crosses into the next page (up to 64 bytes: a pair of q registers, a
 * cache-line zeroing) may report the first page's address: the next page
 * is opened too. The same page faulting 8 times running is not ours to
 * handle: the crash path, with the log. Caller holds no lock. */
static int fault(uintptr_t a, unsigned esr)
{
    int done;
    uintptr_t page = a & ~(uintptr_t)(WP_PAGE - 1), next = (a + 63) & ~(uintptr_t)(WP_PAGE - 1);
    gdl_wp_lock();
    if (page == rep_page) {
        if (++rep_n >= 8) {
            note(esr, a, page, 0, 9);
            wp.foreign++;
            gdl_wp_unlock();
            return 0;
        }
    } else {
        rep_page = page;
        rep_n = 0;
    }
    done = open_page(a, esr, a);
    if (next != page)
        done |= open_page(next, esr, a);
    if (!done) {
        note(esr, a, page, 0, 0);
        wp.foreign++;
    }
    gdl_wp_unlock();
    return done;
}

static void show_log(void)
{
    static const char *what[] = {"not ours", "opened", "open failed", "already open", "", "", "", "", "", "repeat"};
    while (wplog_shown < wplog_n) {
        int k = wplog_shown++;
        printf("gdl: wt protect: fault %d: esr 0x%08x far 0x%llx page 0x%llx thread 0x%lx: %s (rc %d)\n", k,
               wplog[k].esr, (unsigned long long)wplog[k].fa, (unsigned long long)wplog[k].page, wplog[k].tid,
               what[wplog[k].what < 10 ? wplog[k].what : 0], wplog[k].rc);
    }
}

/* file.c's pre-read hook: the kernel's write into a read-only page would
 * fail; each page in the buffer is logged and made writable first. */
void gdl_wp_before_write(void *buf, size_t n)
{
    uintptr_t a = (uintptr_t)buf, e = a + n;
    if (!wp.on || !n)
        return;
    for (uintptr_t p = a & ~(uintptr_t)(WP_PAGE - 1); p < e; p += WP_PAGE)
        for (int i = 0; i < wp.nrun; i++)
            if (p >= wp.r[i].lo && p < wp.r[i].hi && wp.r[i].prot[(p - wp.r[i].lo) / WP_PAGE]) {
                fault(p, 0);
                break;
            }
}

void gdl_wp_stats(unsigned long long *faults, unsigned long long *foreign)
{
    *faults = wp.faults;
    *foreign = wp.foreign;
}

#ifdef _WIN32
static LONG CALLBACK veh(PEXCEPTION_POINTERS e)
{
    if (e->ExceptionRecord->ExceptionCode != EXCEPTION_ACCESS_VIOLATION || e->ExceptionRecord->NumberParameters < 2 ||
        e->ExceptionRecord->ExceptionInformation[0] != 1)
        return EXCEPTION_CONTINUE_SEARCH;
    return fault((uintptr_t)e->ExceptionRecord->ExceptionInformation[1], 0) ? EXCEPTION_CONTINUE_EXECUTION
                                                                          : EXCEPTION_CONTINUE_SEARCH;
}

static void install(void)
{
    static int done;
    if (!done) {
        AddVectoredExceptionHandler(1, veh);
        done = 1;
    }
}
#elif defined(__SWITCH__)
static void install(void)
{
}

/* The exception entry (libnx's is weak): x0 the kind, x1 the kernel's
 * frame (x0-x8, lr, sp, pc, pstate, afsr0, afsr1, esr, far). A store to a
 * protected page of ours: handled, and the store resumes. Anything else:
 * every register as it came, then libnx's own entry (copied below as
 * wp_libnx_entry), which runs __libnx_exception_handler (nx_crash.c). */
__attribute__((used, aligned(16))) unsigned char wp_stack[0x4000];

__attribute__((target("general-regs-only"), used)) int wp_switch_fault(uint32_t desc, const uint8_t *frame)
{
    uint64_t far = *(const uint64_t *)(frame + 112);
    uint32_t esr = *(const uint32_t *)(frame + 108);
    (void)desc;
    /* EC 0x24 (data abort from EL0), WnR (a write), a permission fault. */
    if (!wp.on || (esr >> 26) != 0x24 || !(esr & (1u << 6)) || ((esr & 0x3C) != 0x0C))
        return 0;
    return fault((uintptr_t)(far & 0x00FFFFFFFFFFFFFFull), esr);
}

__asm__(
    ".section .text.__libnx_exception_entry,\"ax\",%progbits\n"
    ".global __libnx_exception_entry\n"
    ".type __libnx_exception_entry,%function\n"
    "__libnx_exception_entry:\n"
    /* A stack of our own (the kernel runs one user exception at a time). */
    "  mov  x3, sp\n"
    "  adrp x4, wp_stack\n"
    "  add  x4, x4, :lo12:wp_stack\n"
    "  add  x4, x4, #0x4000\n"
    "  mov  sp, x4\n"
    "  stp  x3, xzr, [sp, #-16]!\n"
    "  stp  x29, x30, [sp, #-16]!\n"
    "  stp  x27, x28, [sp, #-16]!\n"
    "  stp  x25, x26, [sp, #-16]!\n"
    "  stp  x23, x24, [sp, #-16]!\n"
    "  stp  x21, x22, [sp, #-16]!\n"
    "  stp  x19, x20, [sp, #-16]!\n"
    "  stp  x17, x18, [sp, #-16]!\n"
    "  stp  x15, x16, [sp, #-16]!\n"
    "  stp  x13, x14, [sp, #-16]!\n"
    "  stp  x11, x12, [sp, #-16]!\n"
    "  stp  x9, x10, [sp, #-16]!\n"
    "  stp  x0, x1, [sp, #-16]!\n"
    "  stp  q30, q31, [sp, #-32]!\n"
    "  stp  q28, q29, [sp, #-32]!\n"
    "  stp  q26, q27, [sp, #-32]!\n"
    "  stp  q24, q25, [sp, #-32]!\n"
    "  stp  q22, q23, [sp, #-32]!\n"
    "  stp  q20, q21, [sp, #-32]!\n"
    "  stp  q18, q19, [sp, #-32]!\n"
    "  stp  q16, q17, [sp, #-32]!\n"
    "  stp  q14, q15, [sp, #-32]!\n"
    "  stp  q12, q13, [sp, #-32]!\n"
    "  stp  q10, q11, [sp, #-32]!\n"
    "  stp  q8, q9, [sp, #-32]!\n"
    "  stp  q6, q7, [sp, #-32]!\n"
    "  stp  q4, q5, [sp, #-32]!\n"
    "  stp  q2, q3, [sp, #-32]!\n"
    "  stp  q0, q1, [sp, #-32]!\n"
    "  bl   wp_switch_fault\n"
    "  mov  w2, w0\n"
    "  ldp  q0, q1, [sp], #32\n"
    "  ldp  q2, q3, [sp], #32\n"
    "  ldp  q4, q5, [sp], #32\n"
    "  ldp  q6, q7, [sp], #32\n"
    "  ldp  q8, q9, [sp], #32\n"
    "  ldp  q10, q11, [sp], #32\n"
    "  ldp  q12, q13, [sp], #32\n"
    "  ldp  q14, q15, [sp], #32\n"
    "  ldp  q16, q17, [sp], #32\n"
    "  ldp  q18, q19, [sp], #32\n"
    "  ldp  q20, q21, [sp], #32\n"
    "  ldp  q22, q23, [sp], #32\n"
    "  ldp  q24, q25, [sp], #32\n"
    "  ldp  q26, q27, [sp], #32\n"
    "  ldp  q28, q29, [sp], #32\n"
    "  ldp  q30, q31, [sp], #32\n"
    "  ldp  x0, x1, [sp], #16\n"
    "  ldp  x9, x10, [sp], #16\n"
    "  ldp  x11, x12, [sp], #16\n"
    "  ldp  x13, x14, [sp], #16\n"
    "  ldp  x15, x16, [sp], #16\n"
    "  ldp  x17, x18, [sp], #16\n"
    "  ldp  x19, x20, [sp], #16\n"
    "  ldp  x21, x22, [sp], #16\n"
    "  ldp  x23, x24, [sp], #16\n"
    "  ldp  x25, x26, [sp], #16\n"
    "  ldp  x27, x28, [sp], #16\n"
    "  ldp  x29, x30, [sp], #16\n"
    "  ldr  x3, [sp], #16\n"
    "  mov  sp, x3\n"
    "  cbz  w2, wp_libnx_entry\n"
    "  mov  w0, wzr\n"
    "  b    svcReturnFromException\n"
    /* libnx's own __libnx_exception_entry, instruction for instruction. */
    "wp_libnx_entry:\n"
    "  cmp  x1, #0x0\n"
    "  b.eq 9f\n"
    "  adrp x5, :got:__libnx_exception_handler\n"
    "  ldr  x5, [x5, :got_lo12:__libnx_exception_handler]\n"
    "  cmp  x5, #0x0\n"
    "  b.eq 9f\n"
    "  stp  x9, x10, [sp, #-16]!\n"
    "  stp  x11, x12, [sp, #-16]!\n"
    "  stp  x13, x14, [sp, #-16]!\n"
    "  stp  x15, x16, [sp, #-16]!\n"
    "  stp  x17, x18, [sp, #-16]!\n"
    "  stp  x19, x20, [sp, #-16]!\n"
    "  str  x21, [sp, #-16]!\n"
    "  stp  x0, x1, [sp, #-16]!\n"
    "  sub  sp, sp, #0x10\n"
    "  mov  x0, sp\n"
    "  mov  x1, #0x8\n"
    "  mov  w2, wzr\n"
    "  mov  x3, #0x0\n"
    "  bl   svcGetInfo\n"
    "  mov  w6, w0\n"
    "  ldr  x7, [sp], #16\n"
    "  ldp  x0, x1, [sp], #16\n"
    "  ldr  x21, [sp], #16\n"
    "  ldp  x19, x20, [sp], #16\n"
    "  ldp  x17, x18, [sp], #16\n"
    "  ldp  x15, x16, [sp], #16\n"
    "  ldp  x13, x14, [sp], #16\n"
    "  ldp  x11, x12, [sp], #16\n"
    "  ldp  x9, x10, [sp], #16\n"
    "  cbnz w6, 9f\n"
    "  adrp x6, __nx_exception_ignoredebug\n"
    "  ldr  w5, [x6, :lo12:__nx_exception_ignoredebug]\n"
    "  cbnz w5, 1f\n"
    "  cbnz x7, 9f\n"
    "1:\n"
    "  adrp x2, __nx_exceptiondump\n"
    "  add  x2, x2, :lo12:__nx_exceptiondump\n"
    "  mov  x5, x2\n"
    "  str  w0, [x2], #4\n"
    "  str  wzr, [x2], #4\n"
    "  str  wzr, [x2], #4\n"
    "  str  wzr, [x2], #4\n"
    "  ldp  x3, x4, [x1]\n"
    "  str  x5, [x1], #16\n"
    "  stp  x3, x4, [x2], #16\n"
    "  ldp  x3, x4, [x1], #16\n"
    "  stp  x3, x4, [x2], #16\n"
    "  ldp  x3, x4, [x1], #16\n"
    "  stp  x3, x4, [x2], #16\n"
    "  ldp  x3, x4, [x1], #16\n"
    "  stp  x3, x4, [x2], #16\n"
    "  ldr  x3, [x1], #8\n"
    "  str  x3, [x2], #8\n"
    "  str  x9, [x2], #8\n"
    "  stp  x10, x11, [x2], #16\n"
    "  stp  x12, x13, [x2], #16\n"
    "  stp  x14, x15, [x2], #16\n"
    "  stp  x16, x17, [x2], #16\n"
    "  stp  x18, x19, [x2], #16\n"
    "  stp  x20, x21, [x2], #16\n"
    "  stp  x22, x23, [x2], #16\n"
    "  stp  x24, x25, [x2], #16\n"
    "  stp  x26, x27, [x2], #16\n"
    "  str  x28, [x2], #8\n"
    "  str  x29, [x2], #8\n"
    "  ldr  x3, [x1], #8\n"
    "  str  x3, [x2], #8\n"
    "  adrp x4, __nx_exception_stack\n"
    "  add  x4, x4, :lo12:__nx_exception_stack\n"
    "  adrp x5, __nx_exception_stack_size\n"
    "  ldr  x5, [x5, :lo12:__nx_exception_stack_size]\n"
    "  add  x4, x4, x5\n"
    "  ldr  x3, [x1]\n"
    "  str  x4, [x1], #8\n"
    "  str  x3, [x2], #8\n"
    "  adrp x4, __libnx_exception_returnentry\n"
    "  add  x4, x4, :lo12:__libnx_exception_returnentry\n"
    "  ldr  x3, [x1]\n"
    "  str  x4, [x1], #8\n"
    "  str  x3, [x2], #8\n"
    "  str  xzr, [x2], #8\n"
    "  stp  q0, q1, [x2], #32\n"
    "  stp  q2, q3, [x2], #32\n"
    "  stp  q4, q5, [x2], #32\n"
    "  stp  q6, q7, [x2], #32\n"
    "  stp  q8, q9, [x2], #32\n"
    "  stp  q10, q11, [x2], #32\n"
    "  stp  q12, q13, [x2], #32\n"
    "  stp  q14, q15, [x2], #32\n"
    "  stp  q16, q17, [x2], #32\n"
    "  stp  q18, q19, [x2], #32\n"
    "  stp  q20, q21, [x2], #32\n"
    "  stp  q22, q23, [x2], #32\n"
    "  stp  q24, q25, [x2], #32\n"
    "  stp  q26, q27, [x2], #32\n"
    "  stp  q28, q29, [x2], #32\n"
    "  stp  q30, q31, [x2], #32\n"
    "  ldr  w3, [x1], #4\n"
    "  str  w3, [x2], #4\n"
    "  ldr  w3, [x1], #4\n"
    "  str  w3, [x2], #4\n"
    "  ldr  w3, [x1], #4\n"
    "  str  w3, [x2], #4\n"
    "  ldr  w3, [x1], #4\n"
    "  str  w3, [x2], #4\n"
    "  ldr  x3, [x1], #8\n"
    "  str  x3, [x2], #8\n"
    "  mov  w0, wzr\n"
    "  b    8f\n"
    "9:\n"
    "  mov  w0, #0xf801\n"
    "8:\n"
    "  bl   svcReturnFromException\n"
    "7:\n"
    "  b    7b\n"
    ".previous\n");
#elif defined(__linux__)
/* 64-bit Linux (docs/linux.md) and Android: mprotect and a SIGSEGV
 * handler. A store to a protected page of ours (x86-64's page-fault error
 * code has bit 1 set for a write; arm64's ESR, wp_esr) is handled and the store runs again on return. Anything
 * else goes to the handler that was there before (the crash report,
 * linux_crash.c), or the default action. On its own stack: the game's may
 * be what faulted. */
static struct sigaction wp_prev;

#ifdef __aarch64__
/* arm64 Linux and Android (docs/android.md): the fault's ESR is a record
 * in the signal frame's reserved area (the kernel's struct esr_context,
 * magic ESR_MAGIC). A data abort (EC 0x24 or 0x25) with WnR (bit 6) set
 * is a store. 0 when the frame has none. */
static unsigned wp_esr(const ucontext_t *uc)
{
    const unsigned char *p = (const unsigned char *)uc->uc_mcontext.__reserved;
    const unsigned char *end = p + sizeof uc->uc_mcontext.__reserved;

    while (p + 8 <= end) {
        uint32_t magic, size;
        memcpy(&magic, p, 4);
        memcpy(&size, p + 4, 4);
        if (!magic || size < 8 || size > (size_t)(end - p))
            break;
        if (magic == 0x45535201u && size >= 16) {
            uint64_t esr;
            memcpy(&esr, p + 8, 8);
            return (unsigned)esr;
        }
        p += size;
    }
    return 0;
}
#endif

static void wp_segv(int sig, siginfo_t *si, void *ctx)
{
    ucontext_t *uc = (ucontext_t *)ctx;
#ifdef __aarch64__
    unsigned err = wp_esr(uc), ec = err >> 26;
    if (wp.on && (ec == 0x24 || ec == 0x25) && (err & (1u << 6)) && fault((uintptr_t)si->si_addr, err))
        return;
#else
    unsigned long err = (unsigned long)uc->uc_mcontext.gregs[REG_ERR];
    if (wp.on && (err & 2) && fault((uintptr_t)si->si_addr, (unsigned)err))
        return;
#endif
    if (wp_prev.sa_flags & SA_SIGINFO) {
        if (wp_prev.sa_sigaction) {
            wp_prev.sa_sigaction(sig, si, ctx);
            return;
        }
    } else if (wp_prev.sa_handler != SIG_DFL && wp_prev.sa_handler != SIG_IGN) {
        wp_prev.sa_handler(sig);
        return;
    }
    /* No handler before ours: the default action, from the same store. */
    signal(sig, SIG_DFL);
}

static void install(void)
{
    static int done;
    static unsigned char altstack[64 * 1024];
    struct sigaction sa;
    stack_t ss;

    if (done)
        return;
    done = 1;
    memset(&ss, 0, sizeof ss);
    if (sigaltstack(NULL, &ss) != 0 || (ss.ss_flags & SS_DISABLE)) {
        ss.ss_sp = altstack;
        ss.ss_size = sizeof altstack;
        ss.ss_flags = 0;
        sigaltstack(&ss, NULL);
    }
    memset(&sa, 0, sizeof sa);
    sa.sa_sigaction = wp_segv;
    sa.sa_flags = SA_SIGINFO | SA_ONSTACK | SA_NODEFER;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGSEGV, &sa, &wp_prev);
}
#elif defined(__APPLE__)
/* arm64 macOS (docs/macos.md): mprotect, and a handler for SIGBUS (what
 * macOS raises for a store to a read-only page) and SIGSEGV. A store to a
 * protected page of ours (a data abort, ESR's EC 0x24 or 0x25, with WnR,
 * bit 6, set) is handled and the store runs again on return. Anything
 * else goes to the handler that was there before for that signal (the
 * crash report, mac_crash.c), or the default action. On its own stack. */
static struct sigaction wp_prev_bus, wp_prev_segv;

static void wp_fault(int sig, siginfo_t *si, void *ctx)
{
    ucontext_t *uc = (ucontext_t *)ctx;
    const struct sigaction *prev = sig == SIGBUS ? &wp_prev_bus : &wp_prev_segv;
    unsigned esr = uc && uc->uc_mcontext ? (unsigned)uc->uc_mcontext->__es.__esr : 0;
    unsigned ec = esr >> 26;
    if (wp.on && (ec == 0x24 || ec == 0x25) && (esr & (1u << 6)) &&
        fault((uintptr_t)si->si_addr, esr))
        return;
    if (prev->sa_flags & SA_SIGINFO) {
        if (prev->sa_sigaction) {
            prev->sa_sigaction(sig, si, ctx);
            return;
        }
    } else if (prev->sa_handler != SIG_DFL && prev->sa_handler != SIG_IGN) {
        prev->sa_handler(sig);
        return;
    }
    /* No handler before ours: the default action, from the same store. */
    signal(sig, SIG_DFL);
}

static void install(void)
{
    static int done;
    static unsigned char altstack[64 * 1024];
    struct sigaction sa;
    stack_t ss;

    if (done)
        return;
    done = 1;
    memset(&ss, 0, sizeof ss);
    if (sigaltstack(NULL, &ss) != 0 || (ss.ss_flags & SS_DISABLE)) {
        ss.ss_sp = altstack;
        ss.ss_size = sizeof altstack;
        ss.ss_flags = 0;
        sigaltstack(&ss, NULL);
    }
    memset(&sa, 0, sizeof sa);
    sa.sa_sigaction = wp_fault;
    sa.sa_flags = SA_SIGINFO | SA_ONSTACK | SA_NODEFER;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGBUS, &sa, &wp_prev_bus);
    sigaction(SIGSEGV, &sa, &wp_prev_segv);
}
#else
static void install(void)
{
}
#endif
