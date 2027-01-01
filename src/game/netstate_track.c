/* Rollback's write tracking (GDL_WRITE_TRACK, docs/netstate.md).
 *
 * With GDL_WRITE_TRACK=ON the game's code is built with the thread
 * sanitizer's instrumentation and no runtime, so each store the game makes
 * calls one of the __tsan_write hooks here with its address (each load a
 * __tsan_read one, which does nothing). memcpy, memset and memmove are
 * wrapped at link time for the copies and fills the compiler leaves as
 * calls, and the C library's string, format and sort functions that write
 * the game's memory are wrapped too. A hook marks the 4 KB page of the
 * address when it lies in one of the spans netstate.c asks for (the game's
 * data and bss, the pool), so netstate.c knows exactly which pages the game
 * wrote since it last looked: no comparing.
 *
 * Every game source is instrumented and the tracker is armed all frame: the
 * pc64 write census (GDL_WT_CENSUS, netstate.c) found the pages logic-only
 * tracking missed in code/mb, code/iop and MBEndFrame's walk.
 *
 * Writes from code that isn't instrumented (the platform layer filling a
 * buffer the game gave it) aren't seen; netstate.c's sync test with the
 * tracker on is what shows none matter.
 *
 * Without GDL_WRITE_TRACK nothing calls the hooks and gdl_wt_on() is 0. */
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define WT_SPANS 2
#define WT_PAGE_SHIFT 12

static struct {
    uintptr_t lo, hi;
    unsigned char *bits; /* one byte a page from lo */
} span[WT_SPANS];

/* Stores count only while armed (always, so far: gdl_wt_arm is for
 * experiments). */
static int armed = 1;

void gdl_wt_arm(int on)
{
    armed = on;
}

/* ---- The undo log (GDL_WT_UNDO, netstate.c's undo slots) ---------------
 *
 * Every hook runs before its store, so the first store to a page in an
 * interval (the frames between two saves) can copy the page aside first.
 * A save then only closes the interval; going back to a save puts the pages
 * of every later interval back, newest first. The log is a ring of entries
 * (the page's address, then its 4 KB); an interval is its range of the
 * ring's running offsets, and is whole while the ring hasn't come round
 * over it. Interval ids only grow, so a page's stamp (the interval that
 * logged it last) is never taken for the current one by mistake. */
#define UNDO_PAGE (1u << WT_PAGE_SHIFT)
#define UNDO_ENTRY (sizeof(uintptr_t) + UNDO_PAGE)
#define UNDO_IVS 64

static struct {
    int on;
    uint32_t *stamp[WT_SPANS]; /* each page of the span: the id that logged it last */
    uint32_t *rstamp[WT_SPANS]; /* each page: the go-back (rgen) that put it back last */
    uint32_t rgen;
    size_t npg[WT_SPANS];
    unsigned char *ring;
    size_t cap;                /* whole entries */
    uint64_t head;             /* the next entry's running offset (in entries) */
    uint32_t cur;              /* the open interval's id (from 1) */
    struct {
        uint32_t id;
        uint64_t start, end;   /* entries [start, end); end of the open one is head */
    } iv[UNDO_IVS];            /* the timeline: iv[n - 1] is the open interval */
    int n;
    unsigned long long logged, lost;
} undo;

static void undo_log(int i, uintptr_t p)
{
    uintptr_t page = span[i].lo + (p << WT_PAGE_SHIFT);
    unsigned char *e;

    if (undo.stamp[i][p] == undo.cur)
        return;
    undo.stamp[i][p] = undo.cur;
    e = undo.ring + (size_t)(undo.head % undo.cap) * UNDO_ENTRY;
    memcpy(e, &page, sizeof page);
    memcpy(e + sizeof page, (const void *)page, UNDO_PAGE);
    undo.head++;
    undo.logged++;
}

/* Only the game's own thread is tracked: the sound engine's thread writes
 * the sound side, which a snapshot leaves out (netstate.c's holes and
 * SIDE units), and logging from two threads at once raced on the undo
 * log's ring. gdl_wt_undo_start marks the thread it runs on. */
#if defined(_MSC_VER)
static __declspec(thread) int wt_main;
#elif defined(__APPLE__)
/* No thread-local on the Mac: the program is linked above 1 TB
 * (CMakeLists.txt), where ld64 can't place one. The thread's id instead. */
#include <pthread.h>
static pthread_t wt_main_thread;
static int wt_main_set;
#define WT_MAIN_MARK() (wt_main_thread = pthread_self(), wt_main_set = 1)
#define wt_main (wt_main_set && pthread_equal(wt_main_thread, pthread_self()))
#else
static __thread int wt_main;
#endif
#ifndef WT_MAIN_MARK
#define WT_MAIN_MARK() (wt_main = 1)
#endif

static void mark_any(uintptr_t a, size_t n)
{
    for (int i = 0; i < WT_SPANS; i++) {
        uintptr_t lo = span[i].lo;
        if (a - lo < span[i].hi - lo) {
            uintptr_t e = a + (n ? n - 1 : 0);
            if (e >= span[i].hi)
                e = span[i].hi - 1;
            for (uintptr_t p = (a - lo) >> WT_PAGE_SHIFT; p <= (e - lo) >> WT_PAGE_SHIFT; p++) {
                if (undo.on && undo.stamp[i])
                    undo_log(i, p);
                span[i].bits[p] = 1;
            }
            return;
        }
    }
}

/* A new interval: no page logged in it yet (hook()'s bits). */
static void undo_new_interval(void)
{
    for (int i = 0; i < WT_SPANS; i++)
        if (span[i].bits && span[i].hi > span[i].lo)
            memset(span[i].bits, 0, ((span[i].hi - span[i].lo) >> WT_PAGE_SHIFT) + 1);
}

/* netstate.c: the log on (cap_bytes of ring) or off; the spans must be set
 * first. Starts a fresh timeline with one open interval. */
int gdl_wt_undo_start(size_t cap_bytes)
{
    size_t cap = cap_bytes / UNDO_ENTRY;
    WT_MAIN_MARK();
    undo.on = 0;
    for (int i = 0; i < WT_SPANS; i++) {
        size_t n = span[i].hi > span[i].lo ? ((span[i].hi - span[i].lo) >> WT_PAGE_SHIFT) + 1 : 0;
        if (n > undo.npg[i]) {
            free(undo.stamp[i]);
            free(undo.rstamp[i]);
            undo.stamp[i] = (uint32_t *)calloc(n, sizeof(uint32_t));
            undo.rstamp[i] = (uint32_t *)calloc(n, sizeof(uint32_t));
            undo.npg[i] = undo.stamp[i] && undo.rstamp[i] ? n : 0;
        }
        if ((!undo.stamp[i] || !undo.rstamp[i]) && n)
            return -1;
    }
    if (cap > undo.cap) {
        free(undo.ring);
        undo.ring = (unsigned char *)malloc(cap * UNDO_ENTRY);
        undo.cap = undo.ring ? cap : 0;
    }
    if (!undo.ring || !cap)
        return -1;
    undo.cur++;
    undo_new_interval();
    undo.n = 1;
    undo.iv[0].id = undo.cur;
    undo.iv[0].start = undo.head;
    undo.on = 1;
    return 0;
}

void gdl_wt_undo_stop(void)
{
    undo.on = 0;
}

/* A save: the open interval closes; its id names the save. A new one opens. */
uint32_t gdl_wt_undo_cut(void)
{
    uint32_t id = undo.cur;
    if (!undo.on)
        return 0;
    undo.iv[undo.n - 1].end = undo.head;
    if (undo.n == UNDO_IVS) { /* the oldest goes */
        memmove(&undo.iv[0], &undo.iv[1], sizeof(undo.iv[0]) * (UNDO_IVS - 1));
        undo.n--;
    }
    undo.cur++;
    undo_new_interval();
    undo.iv[undo.n].id = undo.cur;
    undo.iv[undo.n].start = undo.head;
    undo.n++;
    return id;
}

/* Back to the save `id`: each page logged since, through put(), newest
 * interval first, newest entry first; then the intervals after it go and a
 * new one opens. -1 (nothing put back) when an interval since is gone. */
int gdl_wt_undo_back(uint32_t id, void (*put)(uintptr_t page, const void *data))
{
    int k;
    if (!undo.on)
        return -1;
    undo.iv[undo.n - 1].end = undo.head;
    for (k = undo.n - 1; k >= 0 && undo.iv[k].id != id; k--)
        ;
    if (k < 0 || undo.head - undo.iv[k + 1 < undo.n ? k + 1 : k].start > undo.cap) {
        undo.lost++;
        return -1;
    }
    undo.on = 0; /* put()'s own copies (memcpy is wrapped) log nothing */
    /* A page's bytes at the save are its copy in the first interval after
     * it that logged it: oldest interval first, each page put back once
     * (the same few hundred pages are logged in every frame's interval, so
     * newest-first put most of them back k times). */
    undo.rgen++;
    for (int j = k + 1; j < undo.n; j++)
        for (uint64_t o = undo.iv[j].start; o < undo.iv[j].end; o++) {
            const unsigned char *e = undo.ring + (size_t)(o % undo.cap) * UNDO_ENTRY;
            uintptr_t page;
            int done = 0;
            memcpy(&page, e, sizeof page);
            for (int i = 0; i < WT_SPANS; i++)
                if (undo.rstamp[i] && page - span[i].lo < span[i].hi - span[i].lo) {
                    uint32_t *r = &undo.rstamp[i][(page - span[i].lo) >> WT_PAGE_SHIFT];
                    done = *r == undo.rgen;
                    *r = undo.rgen;
                    break;
                }
            if (!done)
                put(page, e + sizeof page);
        }
    undo.on = 1;
    /* The ring forgets what came after; the next interval starts there. */
    undo.head = undo.n > k + 1 ? undo.iv[k + 1].start : undo.head;
    undo.n = k + 1;
    undo.cur++;
    undo_new_interval();
    undo.iv[undo.n].id = undo.cur;
    undo.iv[undo.n].start = undo.head;
    undo.n++;
    return 0;
}

/* Whether save `id` can still be gone back to. */
int gdl_wt_undo_has(uint32_t id)
{
    for (int k = undo.n - 1; k >= 0; k--)
        if (undo.iv[k].id == id)
            return k + 1 < undo.n && undo.head - undo.iv[k + 1].start <= undo.cap;
    return 0;
}

void gdl_wt_undo_stats(unsigned long long *logged, unsigned long long *lost)
{
    *logged = undo.logged;
    *lost = undo.lost;
}

static void mark(uintptr_t a, size_t n)
{
    if (armed && !(undo.on && !wt_main))
        mark_any(a, n);
}

/* netstate_wp.c (page protection): copy the page of a aside, from whatever
 * thread faulted on it (the caller holds its lock). */
void gdl_wt_log(uintptr_t a)
{
    mark_any(a, 1);
}

/* The hooks' hot path (n <= 16): a page the interval has seen already (its
 * byte in the span's bits set) returns after one compare and one load;
 * everything else (a first store to a page, a store across two pages, out
 * of the spans) takes mark(). With the undo log on, the bits are cleared at
 * each cut and go back, so they mean "logged in this interval"; without it
 * they are never cleared ("written since the layout"). */
#if defined(__GNUC__)
#define WT_INLINE static inline __attribute__((always_inline))
#else
#define WT_INLINE static __inline
#endif

WT_INLINE void hook(uintptr_t a, size_t n)
{
    for (int i = 0; i < WT_SPANS; i++) {
        uintptr_t off = a - span[i].lo;
        if (off < span[i].hi - span[i].lo) {
            uintptr_t p = off >> WT_PAGE_SHIFT;
            if (span[i].bits[p] && ((off + n - 1) >> WT_PAGE_SHIFT) == p)
                return;
            break;
        }
    }
    mark(a, n);
}

/* Game code the tracker doesn't instrument marks what it writes itself
 * (src/game/patches.txt). Without the tracker no span is set: nothing. */
void gdl_wt_mark(void *p, unsigned long n)
{
    mark((uintptr_t)p, (size_t)n);
}

/* The platform's file reads into the game's memory (file.c's
 * gdl_disc_fread, through its hook), armed or not. */
static void fread_mark(void *p, size_t n)
{
    mark_any((uintptr_t)p, n);
}

/* netstate.c: which spans to watch (bits sized (hi - lo) / 4 KB, rounded
 * up, zeroed by the caller), and whether the build has the hooks. */
extern void (*gdl_disc_fread_hook)(void *buf, size_t n);     /* file.c */
extern void (*gdl_disc_fread_pre_hook)(void *buf, size_t n); /* file.c */

void gdl_wt_set_span(int i, uintptr_t lo, uintptr_t hi, unsigned char *bits)
{
#ifdef GDL_WRITE_TRACK
    gdl_disc_fread_hook = fread_mark;
    gdl_disc_fread_pre_hook = fread_mark; /* the undo log: before the read */
#endif
    if (i < 0 || i >= WT_SPANS)
        return;
    span[i].hi = 0; /* off while it changes */
    span[i].bits = bits;
    span[i].lo = lo;
    span[i].hi = bits ? hi : 0;
}

int gdl_wt_on(void)
{
#ifdef GDL_WRITE_TRACK
    return 1;
#else
    return 0;
#endif
}

#ifdef GDL_WRITE_TRACK
/* The thread sanitizer's calls (no runtime: these are the whole of it). */
void __tsan_init(void) {}
void __tsan_write1(uintptr_t a) { hook(a, 1); }
void __tsan_write2(uintptr_t a) { hook(a, 2); }
void __tsan_write4(uintptr_t a) { hook(a, 4); }
void __tsan_write8(uintptr_t a) { hook(a, 8); }
void __tsan_write16(uintptr_t a) { hook(a, 16); }
void __tsan_unaligned_write2(uintptr_t a) { hook(a, 2); }
void __tsan_unaligned_write4(uintptr_t a) { hook(a, 4); }
void __tsan_unaligned_write8(uintptr_t a) { hook(a, 8); }
void __tsan_unaligned_write16(uintptr_t a) { hook(a, 16); }
void __tsan_write_range(uintptr_t a, size_t n) { mark(a, n); }
void __tsan_read1(uintptr_t a) { (void)a; }
void __tsan_read2(uintptr_t a) { (void)a; }
void __tsan_read4(uintptr_t a) { (void)a; }
void __tsan_read8(uintptr_t a) { (void)a; }
void __tsan_read16(uintptr_t a) { (void)a; }
void __tsan_unaligned_read2(uintptr_t a) { (void)a; }
void __tsan_unaligned_read4(uintptr_t a) { (void)a; }
void __tsan_unaligned_read8(uintptr_t a) { (void)a; }
void __tsan_unaligned_read16(uintptr_t a) { (void)a; }
void __tsan_read_range(uintptr_t a, size_t n) { (void)a; (void)n; }
void __tsan_vptr_update(void **p, void *v) { mark((uintptr_t)p, sizeof *p); (void)v; }
void __tsan_vptr_read(void **p) { (void)p; }

void *__real_memcpy(void *d, const void *s, size_t n);
void *__real_memset(void *d, int c, size_t n);
void *__real_memmove(void *d, const void *s, size_t n);

void *__wrap_memcpy(void *d, const void *s, size_t n)
{
    mark((uintptr_t)d, n);
    return __real_memcpy(d, s, n);
}

void *__wrap_memset(void *d, int c, size_t n)
{
    mark((uintptr_t)d, n);
    return __real_memset(d, c, n);
}

void *__wrap_memmove(void *d, const void *s, size_t n)
{
    mark((uintptr_t)d, n);
    return __real_memmove(d, s, n);
}

/* The C library's other writers: what they will write, before the call
 * (the undo log copies a page before its first store). */
int __real_vsprintf(char *s, const char *f, va_list ap);
int __real_vsnprintf(char *s, size_t n, const char *f, va_list ap);
char *__real_strcpy(char *d, const char *s);
char *__real_strncpy(char *d, const char *s, size_t n);
char *__real_strcat(char *d, const char *s);
char *__real_strncat(char *d, const char *s, size_t n);
char *__real_stpcpy(char *d, const char *s);
void __real_gdl_qsort(void *b, uint32_t n, uint32_t sz, int (*cmp)(const void *, const void *));
double __real_modf(double x, double *ip);

int __wrap_vsprintf(char *s, const char *f, va_list ap)
{
    va_list aq;
    int len;
    va_copy(aq, ap);
    len = __real_vsnprintf(NULL, 0, f, aq);
    va_end(aq);
    if (len >= 0)
        mark((uintptr_t)s, (size_t)len + 1);
    return __real_vsprintf(s, f, ap);
}

int __wrap_sprintf(char *s, const char *f, ...)
{
    va_list ap;
    int r;
    va_start(ap, f);
    r = __wrap_vsprintf(s, f, ap);
    va_end(ap);
    return r;
}

int __wrap_vsnprintf(char *s, size_t n, const char *f, va_list ap)
{
    if (s && n)
        mark((uintptr_t)s, n);
    return __real_vsnprintf(s, n, f, ap);
}

int __wrap_snprintf(char *s, size_t n, const char *f, ...)
{
    va_list ap;
    int r;
    va_start(ap, f);
    r = __wrap_vsnprintf(s, n, f, ap);
    va_end(ap);
    return r;
}

char *__wrap_strcpy(char *d, const char *s)
{
    mark((uintptr_t)d, strlen(s) + 1);
    return __real_strcpy(d, s);
}

char *__wrap_strncpy(char *d, const char *s, size_t n)
{
    mark((uintptr_t)d, n);
    return __real_strncpy(d, s, n);
}

char *__wrap_strcat(char *d, const char *s)
{
    mark((uintptr_t)d + strlen(d), strlen(s) + 1);
    return __real_strcat(d, s);
}

char *__wrap_strncat(char *d, const char *s, size_t n)
{
    size_t l = strlen(s);
    mark((uintptr_t)d + strlen(d), (l < n ? l : n) + 1);
    return __real_strncat(d, s, n);
}

char *__wrap_stpcpy(char *d, const char *s)
{
    mark((uintptr_t)d, strlen(s) + 1);
    return __real_stpcpy(d, s);
}

void __wrap_gdl_qsort(void *b, uint32_t n, uint32_t sz, int (*cmp)(const void *, const void *))
{
    mark((uintptr_t)b, (size_t)n * sz);
    __real_gdl_qsort(b, n, sz, cmp);
}

double __wrap_modf(double x, double *ip)
{
    mark((uintptr_t)ip, sizeof *ip);
    return __real_modf(x, ip);
}
#endif
