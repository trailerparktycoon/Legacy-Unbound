/* 64-bit host half of the recompiled code's runtime (docs/recomp.md).
 *
 * There is no x86 to fall back to here: the game's memory is a 4 GB window
 * (rc_mem, the game's address 0 at its start) holding the player's
 * default.xbe at its base address, the game's stack, its heap and the
 * lanes' game-visible objects. The C reads and writes it through RD32 and
 * WR32. Cut functions (the XDK, the host C runtime) are imports, called
 * through wrappers that take their arguments from the game's stack
 * (rc_wraps.c, generated, and rc_wrap_x64.c). Anything else the C can't
 * reach as C stops the run with what and where (rc_hole). */
#include "rc_x64.h"

#include "gdl_xbe.h"
#include "xdk/d3d8.h"
#include "xdk/xapi.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#if defined(_M_X64) || defined(__x86_64__)
#include <xmmintrin.h>
#else
#include <fenv.h>
#endif

void gdl_boot_exit(int code, const char *why);

uint8_t *rc_mem;
uint32_t rc_redir[256];
uint32_t rc_fs = RC_KDATA + 0x100;  /* the C's fs: thread block */

/* ---- the window ---- */

static int commit(uint32_t lo, uint32_t hi)
{
    if (hi <= lo)
        return 1;
    return rc_os_commit(rc_mem + lo, hi - lo);
}

/* Host objects the game holds but never reads: an address of their own in
 * the handle range. Few and long-lived, so a list does. */
#define MAX_HANDLES 65536
static const void *handles[MAX_HANDLES];
static uint32_t nhandles;

/* Game data a lane has its own copy of and compares by address
 * (XDEVICE_TYPE_GAMEPAD): the game's range stands for the lane's object. */
typedef struct { uint32_t va, size; uint8_t *host; } Alias;
static Alias aliases[4];
static uint32_t naliases;

void *rc_g2h(uint32_t g)
{
    uint32_t i;
    if (!g)
        return NULL;
    for (i = 0; i < naliases; i++)
        if (g - aliases[i].va < aliases[i].size)
            return aliases[i].host + (g - aliases[i].va);
    if (g == 0xFFFFFFFFu)
        return (void *)(intptr_t)-1;
    if (g >= RC_HANDLE_LO && g < RC_HANDLE_HI) {
        uint32_t i = (g - RC_HANDLE_LO) / 16u;
        if (i < nhandles && (g & 15u) == 0)
            return (void *)handles[i];
        rc_hole("bad handle", g);
    }
    return rc_mem + g;
}

uint32_t rc_h2g(const void *p)
{
    uint64_t off = (uint64_t)((const uint8_t *)p - rc_mem);
    uint32_t i;
    if (!p)
        return 0;
    if (p == (const void *)(intptr_t)-1)
        return 0xFFFFFFFFu;
    for (i = 0; i < naliases; i++)
        if ((uint64_t)((const uint8_t *)p - aliases[i].host) < aliases[i].size)
            return aliases[i].va + (uint32_t)((const uint8_t *)p - aliases[i].host);
    if ((const uint8_t *)p >= rc_mem && off < RC_HANDLE_LO)
        return (uint32_t)off;
    for (i = 0; i < nhandles; i++)
        if (handles[i] == p)
            return RC_HANDLE_LO + 16u * i;
    if (nhandles == MAX_HANDLES)
        rc_hole("out of handles", 0);
    handles[nhandles] = p;
    return RC_HANDLE_LO + 16u * nhandles++;
}

/* ---- the game's heap ----
 * Power-of-two size classes with a free list each; a 16-byte header
 * before every block gives its class and the size asked for. Memory is
 * committed as the top moves up. */
#define HEAP_MAGIC 0x48434447u /* "GDCH" */
#define HEAP_STEP (16u << 20)
static uint32_t heap_free[32], heap_top = RC_HEAP_LO, heap_committed = RC_HEAP_LO;
static uint32_t heap_live, heap_peak;
static uint32_t heap_hi = RC_HEAP_HI;  /* lower when the window is smaller */

static unsigned size_class(uint32_t total)
{
    unsigned c = 5;
    while (c < 31 && (1u << c) < total)
        c++;
    return c;
}

uint32_t rc_heap_alloc(uint32_t size)
{
    uint32_t total = size + 16u, g;
    unsigned c;
    if (size > 0x40000000u)
        return 0;
    c = size_class(total);
    rc_os_lock();
    if (heap_free[c]) {
        g = heap_free[c];
        heap_free[c] = RD32(g + 16);
    } else {
        uint32_t need = heap_top + (1u << c);
        if (need > heap_hi || need < heap_top) {
            rc_os_unlock();
            return 0;
        }
        while (heap_committed < need) {
            if (!commit(heap_committed, heap_committed + HEAP_STEP)) {
                rc_os_unlock();
                return 0;
            }
            heap_committed += HEAP_STEP;
        }
        g = heap_top;
        heap_top = need;
    }
    WR32(g, size);
    WR32(g + 4, c);
    WR32(g + 8, HEAP_MAGIC);
    WR32(g + 12, 0);
    heap_live += 1u << c;
    if (heap_live > heap_peak)
        heap_peak = heap_live;
    rc_os_unlock();
    return g + 16;
}

uint32_t rc_heap_calloc(uint32_t count, uint32_t size)
{
    uint64_t n = (uint64_t)count * size;
    uint32_t g;
    if (n > 0x40000000u)
        return 0;
    g = rc_heap_alloc((uint32_t)n);
    if (g)
        memset(rc_mem + g, 0, (size_t)n);
    return g;
}

static uint32_t block_of(uint32_t g)
{
    if (g < RC_HEAP_LO + 16 || g >= heap_top || RD32(g - 8) != HEAP_MAGIC)
        rc_hole("free or realloc of a block the heap didn't give out", g);
    return g - 16;
}

uint32_t rc_heap_size(uint32_t g)
{
    return RD32(block_of(g));
}

void rc_heap_free(uint32_t g)
{
    uint32_t b;
    unsigned c;
    if (!g)
        return;
    b = block_of(g);
    c = RD32(b + 4);
    rc_os_lock();
    WR32(b + 8, 0);
    WR32(g, heap_free[c]);
    heap_free[c] = b;
    heap_live -= 1u << c;
    rc_os_unlock();
}

uint32_t rc_heap_realloc(uint32_t g, uint32_t size)
{
    uint32_t b, n;
    if (!g)
        return rc_heap_alloc(size);
    if (!size) {
        rc_heap_free(g);
        return 0;
    }
    b = block_of(g);
    if (size + 16u <= (1u << RD32(b + 4))) {
        WR32(b, size);
        return g;
    }
    n = rc_heap_alloc(size);
    if (n) {
        uint32_t old = RD32(b);
        memcpy(rc_mem + n, rc_mem + g, old < size ? old : size);
        rc_heap_free(g);
    }
    return n;
}

static void *lane_calloc(size_t count, size_t size)
{
    uint32_t g = count * size < 0x40000000u ? rc_heap_calloc((uint32_t)count, (uint32_t)size) : 0;
    return g ? rc_mem + g : NULL;
}

static void lane_free(void *p)
{
    if (p)
        rc_heap_free((uint32_t)((uint8_t *)p - rc_mem));
}

/* ---- kernel data ---- */

/* Exports the kept XAPI code reads in place through the thunk table.
 * Ordinals from the public kernel export list. */
static uint32_t kernel_data(uint32_t ordinal)
{
    switch (ordinal) {
    case 156: return RC_KDATA;          /* KeTickCount */
    case 164: return RC_KDATA + 0x10;   /* LaunchDataPage */
    case 322: return RC_KDATA + 0x20;   /* XboxHardwareInfo */
    case 324: return RC_KDATA + 0x30;   /* XboxKrnlVersion */
    }
    return 0;
}

void rc_x64_set_tick(uint32_t ms)
{
    WR32(RC_KDATA, ms);
}

/* ---- imports ---- */

static void (**imp_fn)(void);
static void (**hand_fn)(void);  /* per rc_kept entry, or NULL */
static uint32_t cur_imp;
typedef struct { uint32_t va, k; } ImpAt;
static ImpAt *imp_at;

static void import_stub(void)
{
    uint32_t k = cur_imp, pop = rc_imp_pop[k];
    static uint32_t *calls;
    if (!calls)
        calls = calloc(rc_import_count + 1, sizeof *calls);
    if (++calls[k] <= 8)
        gdl_boot_log("stub %s (no x64 wrapper)%s", rc_imports[k].name,
                     calls[k] == 8 ? " (further calls counted)" : "");
    if (pop == 0xFFFFu)
        rc_hole("import with unknown argument size", rc_imports[k].va);
    R.eax = 0;
    R.esp += pop;
}

/* GDL_RC_PROFILE=1: host time spent in each import (the lanes: GL, audio,
 * files), against the whole run, printed at the stop. The rest is the
 * game's C. Times include game callbacks an import runs. */
static int profiling = -1;
static uint64_t *imp_ticks, prof_start;
static uint32_t prof_depth;

#ifdef RC_TRACK_FN
volatile uint32_t rc_cur_fn;
static uint32_t fn_samples[8192], imp_samples[512], other_samples;

void rc_x64_sample_fn(void)
{
    uint32_t f = rc_cur_fn;
    if (f & RC_FN_IMPORT) {
        if ((f & 511u) < rc_import_count)
            imp_samples[f & 511u]++;
    } else if (f < rc_func_count) {
        fn_samples[f]++;
    } else {
        other_samples++;
    }
}

static void fn_samples_dump(void)
{
    uint64_t total = other_samples;
    uint32_t i, r;
    for (i = 0; i < rc_func_count; i++)
        total += fn_samples[i];
    for (i = 0; i < rc_import_count; i++)
        total += imp_samples[i];
    if (!total)
        return;
    gdl_boot_log("recomp: fn samples: %llu", (unsigned long long)total);
    for (r = 0; r < 40; r++) {
        uint32_t best = 0, bi = 0, i2;
        for (i2 = 0; i2 < rc_func_count; i2++)
            if (fn_samples[i2] > best)
                best = fn_samples[i2], bi = i2;
        for (i2 = 0; i2 < rc_import_count; i2++)
            if (imp_samples[i2] > best)
                best = imp_samples[i2], bi = RC_FN_IMPORT | i2;
        if (!best)
            break;
        if (bi & RC_FN_IMPORT) {
            gdl_boot_log("recomp: fn samples:   %5.1f%% %s", 100.0 * best / total, rc_imports[bi & 511u].name);
            imp_samples[bi & 511u] = 0;
        } else {
            gdl_boot_log("recomp: fn samples:   %5.1f%% %08X", 100.0 * best / total, rc_funcs[bi].va);
            fn_samples[bi] = 0;
        }
    }
}
#endif

void rc_imp_call(uint32_t k)
{
    RC_FN(RC_FN_IMPORT | k);
    if (rc_timer_queued)
        rc_timer_poll();
    cur_imp = k;
    R.fdepth = 0;
    if (profiling) {
        if (profiling < 0) {
            const char *p = getenv("GDL_RC_PROFILE");
            profiling = p && *p == '1';
            if (profiling) {
                imp_ticks = calloc(rc_import_count + 1, sizeof *imp_ticks);
                prof_start = rc_os_ticks();
            }
        }
        if (profiling && !prof_depth++) {
            uint64_t t0 = rc_os_ticks();
            imp_fn[k]();
            imp_ticks[k] += rc_os_ticks() - t0;
            prof_depth--;
            return;
        }
        if (profiling) {
            imp_fn[k]();
            prof_depth--;
            return;
        }
    }
    imp_fn[k]();
}

void gdl_glb_report(void);

#ifdef RC_COUNT_CALLS
uint32_t rc_calls[8192];

static void calls_dump(void)
{
    uint64_t total = 0;
    uint32_t i, r;
    for (i = 0; i < rc_func_count; i++)
        total += rc_calls[i];
    gdl_boot_log("recomp: calls: %llu function entries", (unsigned long long)total);
    for (r = 0; r < 40; r++) {
        uint32_t best = rc_func_count;
        for (i = 0; i < rc_func_count; i++)
            if (rc_calls[i] && (best == rc_func_count || rc_calls[i] > rc_calls[best]))
                best = i;
        if (best == rc_func_count)
            break;
        gdl_boot_log("recomp: calls:   %10u %08X (%u bytes)", rc_calls[best], rc_funcs[best].va,
                     rc_funcs[best].size);
        rc_calls[best] = 0;
    }
}
#endif

uint64_t rc_x64_wait_ticks(void)
{
    static int k = -2;
    uint32_t i;
    if (k == -2) {
        k = -1;
        for (i = 0; i < rc_import_count; i++)
            if (strcmp(rc_imports[i].name, "_GetTickCount@0") == 0)
                k = (int)i;
    }
    return profiling > 0 && k >= 0 ? imp_ticks[k] : 0;
}

static void profile_dump(void)
{
    uint64_t total, in = 0, f = rc_os_tick_freq();
    uint32_t i, r;
    if (profiling <= 0)
        return;
    gdl_glb_report();
    total = rc_os_ticks() - prof_start;
    for (i = 0; i < rc_import_count; i++)
        in += imp_ticks[i];
    gdl_boot_log("recomp: profile: %.2f s since the first import, %.1f%% in imports, %.1f%% in the game's C",
                 (double)total / f, 100.0 * in / total, 100.0 * (total - in) / total);
    for (r = 0; r < 20; r++) {
        uint32_t best = rc_import_count;
        for (i = 0; i < rc_import_count; i++)
            if (imp_ticks[i] && (best == rc_import_count || imp_ticks[i] > imp_ticks[best]))
                best = i;
        if (best == rc_import_count)
            break;
        gdl_boot_log("recomp: profile:   %5.1f%% %8.3f s %9u calls %s", 100.0 * imp_ticks[best] / total,
                     (double)imp_ticks[best] / f, rc_imp_calls[best], rc_imports[best].name);
        imp_ticks[best] = 0;
    }
}

void rc_imp_tail(uint32_t k)
{
    uint32_t ret = RD32(R.esp);
    R.esp += 4;
    rc_imp_call(k);
    R.ret_eip = ret;
}

static int imp_cmp(const void *a, const void *b)
{
    const ImpAt *x = a, *y = b;
    return x->va < y->va ? -1 : x->va > y->va;
}

static int import_at(uint32_t va)
{
    uint32_t lo = 0, hi = rc_import_count;
    while (lo < hi) {
        uint32_t mid = (lo + hi) / 2;
        if (imp_at[mid].va < va)
            lo = mid + 1;
        else
            hi = mid;
    }
    return lo < rc_import_count && imp_at[lo].va == va ? (int)imp_at[lo].k : -1;
}

static void (*find_wrap(const char *name))(void)
{
    const RcWrap *w;
    for (w = rc_wraps_manual; w->name; w++)
        if (strcmp(w->name, name) == 0)
            return w->fn;
    for (w = rc_wraps; w->name; w++)
        if (strcmp(w->name, name) == 0)
            return w->fn;
    return NULL;
}

static void bind_imports(void)
{
    uint32_t k, bound = 0;
    imp_fn = calloc(rc_import_count + 1, sizeof *imp_fn);
    imp_at = calloc(rc_import_count + 1, sizeof *imp_at);
    for (k = 0; k < rc_import_count; k++) {
        imp_fn[k] = find_wrap(rc_imports[k].name);
        if (imp_fn[k])
            bound++;
        else
            imp_fn[k] = import_stub;
        rc_imp_addr[k] = rc_imports[k].va;
        imp_at[k].va = rc_imports[k].va;
        imp_at[k].k = k;
    }
    qsort(imp_at, rc_import_count, sizeof *imp_at, imp_cmp);
    hand_fn = calloc(rc_kept_count + 1, sizeof *hand_fn);
    for (k = 0; k < rc_kept_count; k++) {
        const RcWrap *h;
        for (h = rc_hand; h->name && strcmp(h->name, rc_kept[k].name) != 0; h++)
            ;
        hand_fn[k] = h->fn;
        if (!h->fn)
            gdl_boot_log("recomp: kept %08X %s isn't C on this host", rc_kept[k].va, rc_kept[k].name);
    }
    gdl_boot_log("recomp: %u of %u imports have x64 wrappers", bound, rc_import_count);
    for (k = 0; k < rc_import_count; k++)
        if (imp_fn[k] == import_stub)
            gdl_boot_log("recomp: no wrapper for %s", rc_imports[k].name);
}

/* ---- calls ---- */

void rc_hole(const char *what, uint32_t va)
{
    char why[160];
    gdl_boot_log("recomp: %s %08X (esp %08X, return %08X)", what, va, R.esp,
                 R.esp >= RC_STACK_LO && R.esp < RC_STACK_HI ? RD32(R.esp) : 0);
    snprintf(why, sizeof why, "x64 hole: %s", what);
    gdl_boot_exit(7, why);
}

#define MAX_HOST_FNS 64
static void (*host_fns[MAX_HOST_FNS])(void);
static uint32_t nhost_fns;

uint32_t rc_x64_host_fn(void (*fn)(void))
{
    uint32_t i;
    for (i = 0; i < nhost_fns; i++)
        if (host_fns[i] == fn)
            return RC_HOSTFN + 4u * i;
    if (nhost_fns == MAX_HOST_FNS)
        return 0;
    host_fns[nhost_fns] = fn;
    return RC_HOSTFN + 4u * nhost_fns++;
}

int rc_x64_repoint(uint32_t site, uint32_t from, uint32_t to)
{
    uint32_t k;
    for (k = 0; k < rc_site_count; k++) {
        if (rc_sites[2 * k] == site && rc_sites[2 * k + 1] == from) {
            rc_site_to[k] = to;
            return 0;
        }
    }
    return -1;
}

/* A call to code outside the C, with the arguments on the game's stack and
 * no return address pushed: an import by its address, a host function
 * (rc_x64_host_fn), or lifted C reached that way. */
void rc_native(uint32_t target)
{
    int k = import_at(target);
    const RcFunc *f;
    if (k >= 0) {
        rc_imp_call((uint32_t)k);
        return;
    }
    if (target >= RC_HOSTFN && target < RC_HOSTFN + 4u * nhost_fns) {
        host_fns[(target - RC_HOSTFN) / 4u]();
        return;
    }
    f = rc_find(target);
    if (f) {
        R.esp -= 4;
        WR32(R.esp, RC_RET_HOST);
        f->fn();
        return;
    }
    for (k = 0; k < (int)rc_kept_count; k++) {
        if (rc_kept[k].va == target && hand_fn[k]) {
            hand_fn[k]();
            return;
        }
    }
    if (target >= RC_KTRAP && target < RC_RET_HOST)
        rc_hole("kernel import", (target - RC_KTRAP) / 4u);
    rc_hole("call to code that isn't C", target);
}

uint32_t rc_call_guest(uint32_t va, int n, const uint32_t *args)
{
    RcCpu save = R;
    const RcFunc *f = rc_find(va);
    uint32_t eax;
    int i;
    if (!f)
        rc_hole("host call to code that isn't C", va);
    for (i = n - 1; i >= 0; i--) {
        R.esp -= 4;
        WR32(R.esp, args[i]);
    }
    R.esp -= 4;
    WR32(R.esp, RC_RET_HOST);
    f->fn();
    if (R.ret_eip != RC_RET_HOST)
        rc_hole("host call returned to", R.ret_eip);
    eax = R.eax;
    save.fcw = R.fcw;
    R = save;
    return eax;
}

/* ---- x87 ----
 * The game runs at 53-bit precision (control word 0x027F), so SSE2 doubles
 * give its results. The transcendentals use the host's libm, which can
 * differ from the x87 in the last bit. */

void rc_set_fcw(uint32_t fcw)
{
    static int warned;
#if defined(_M_X64) || defined(__x86_64__)
    static const unsigned modes[4] = {_MM_ROUND_NEAREST, _MM_ROUND_DOWN, _MM_ROUND_UP, _MM_ROUND_TOWARD_ZERO};
    _MM_SET_ROUNDING_MODE(modes[(fcw >> 10) & 3]);
#else
    static const int modes[4] = {FE_TONEAREST, FE_DOWNWARD, FE_UPWARD, FE_TOWARDZERO};
    fesetround(modes[(fcw >> 10) & 3]);
#endif
    if (((fcw >> 8) & 3) != 2 && !warned) {
        warned = 1;
        gdl_boot_log("recomp: x87 precision control %u (not 53-bit); results may differ", (fcw >> 8) & 3);
    }
}

double rc_fsin(double x) { return sin(x); }
double rc_fcos(double x) { return cos(x); }
double rc_fptan(double x) { return tan(x); }
double rc_fpatan(double y, double x) { return atan2(y, x); }
double rc_fyl2x(double y, double x) { return y * log2(x); }
double rc_f2xm1(double x) { return exp2(x) - 1.0; }
double rc_fscale(double x, double y) { return ldexp(x, (int)(y < 0 ? ceil(y) : floor(y))); }

static double fprem_any(double x, double y, uint32_t *fcc, int ieee)
{
    double r = ieee ? remainder(x, y) : fmod(x, y);
    double q = ieee ? nearbyint((x - r) / y) : trunc((x - r) / y);
    uint64_t qi = (uint64_t)fabs(q);
    /* C2 clear (done); C0, C3, C1 the low quotient bits 2, 1, 0. */
    *fcc = ((qi & 4) ? 0x100u : 0) | ((qi & 2) ? 0x4000u : 0) | ((qi & 1) ? 0x200u : 0);
    return r;
}

double rc_fprem(double x, double y, uint32_t *fcc) { return fprem_any(x, y, fcc, 0); }
double rc_fprem1(double x, double y, uint32_t *fcc) { return fprem_any(x, y, fcc, 1); }

double rc_ci1(uint32_t va, int id, double x)
{
    (void)va;
    switch (id) {
    case RC_CI_ID_SIN: return sin(x);
    case RC_CI_ID_COS: return cos(x);
    default: return acos(x);
    }
}

double rc_ci2(uint32_t va, int id, double x, double y)
{
    (void)va;
    (void)id;
    return fmod(x, y);
}

/* ---- loading ---- */

/* The player's default.xbe (include/gdl_xbe.h): the path given (GDL_XBE,
 * else the one the build used), else the disc's own D:\default.xbe. Its
 * headers and sections go to their addresses in the window. */
static int load_xbe(const char *path)
{
    GdlXbe x;
    int rc = gdl_xbe_open(&x, path);
    if (rc == -1) {
        gdl_boot_log("recomp: no default.xbe (GDL_XBE or the disc's)");
        return -1;
    }
    if (rc != 0) {
        gdl_boot_log("recomp: %s is not an XBE, or not one laid out as expected", x.path);
        return -1;
    }
    if (path && *path && strcmp(x.path, path) != 0)
        gdl_boot_log("recomp: can't open %s; using %s", path, x.path);
    /* The C was made from one XBE; its data must come from the same. */
    if (!gdl_xbe_is(&x, rc_boot.xbe_time, rc_boot.xbe_image)) {
        gdl_boot_log("recomp: %s isn't the default.xbe this build was made from", x.path);
        gdl_xbe_close(&x);
        return -1;
    }
    if (x.base + x.image >= RC_KDATA ||
        !commit(x.base & ~0xFFFFu, (x.base + x.image + 0xFFFFu) & ~0xFFFFu)) {
        gdl_boot_log("recomp: the image (base %08X, size %08X) doesn't fit", x.base, x.image);
        gdl_xbe_close(&x);
        return -1;
    }
    gdl_xbe_load_into(&x, rc_mem);
    gdl_boot_log("recomp: %s: image %08X-%08X, %u sections", x.path, x.base, x.base + x.image, x.nsec);
    gdl_xbe_close(&x);
    return 0;
}

static void kernel_thunks(void)
{
    uint32_t t = rc_boot.kthunk, n = 0, i;
    while (RD32(t + 4 * n))
        n++;
    for (i = 0; i < n; i++) {
        uint32_t ord = RD32(t + 4 * i) & 0x7FFFFFFFu, d = kernel_data(ord);
        WR32(t + 4 * i, d ? d : RC_KTRAP + 4u * ord);
    }
    gdl_boot_log("recomp: %u kernel thunks", n);
}

/* The D3D state shadows: the lane points at the game's own copies. */

static void redirects(void)
{
    uint32_t i;
    for (i = 0; i < rc_redirect_count && i < 256; i++) {
        const RcRedirect *r = &rc_redirects[i];
        rc_redir[i] = r->va;
#if GDL_XDK_STATE_PTRS
        if (strcmp(r->name, "_D3D__RenderState") == 0)
            gdl_d3d_render_state = (DWORD *)(rc_mem + r->va);
        else if (strcmp(r->name, "_D3D__TextureState") == 0)
            gdl_d3d_texture_state = (DWORD(*)[D3DTSS_MAX])(rc_mem + r->va);
        else if (strcmp(r->name, "_D3D__DirtyFlags") == 0)
            gdl_d3d_dirty_flags = (DWORD *)(rc_mem + r->va);
#endif
        if (strcmp(r->name, "_XDEVICE_TYPE_GAMEPAD_TABLE") == 0 && naliases < 4) {
            Alias *a = &aliases[naliases++];
            a->va = r->va;
            a->size = r->size;
            a->host = (uint8_t *)&XDEVICE_TYPE_GAMEPAD_TABLE;
        }
    }
}

int rc_x64_init(const char *xbe_path)
{
    uint32_t i;
    uint64_t window = 0;
    /* 4 GB for the game's addresses where the host can reserve that much,
     * else less (rc_os_window says; the heap stops below its end). */
    rc_mem = rc_os_window(&window);
    if (!rc_mem || window < RC_HEAP_LO + (64u << 20)) {
        gdl_boot_log("recomp: can't set up the game's memory window");
        return -1;
    }
    if (window < RC_HEAP_HI)
        heap_hi = (uint32_t)window;
    gdl_boot_log("recomp: window %llu MB at %p; loading %s", (unsigned long long)(window >> 20), (void *)rc_mem,
                 xbe_path && *xbe_path ? xbe_path : "the disc's default.xbe");
    if (load_xbe(xbe_path) != 0)
        return -1;
    if (!commit(RC_KDATA, RC_KDATA + 0x10000) || !commit(RC_STACK_LO, RC_STACK_HI))
        return -1;
    WR32(RC_KDATA + 0x30, 1 | 0u << 16);        /* XboxKrnlVersion 1.0.4242.1 */
    WR32(RC_KDATA + 0x34, 4242 | 1u << 16);
    kernel_thunks();
    redirects();
    bind_imports();
    gdl_xdk_calloc_hook = lane_calloc;
    gdl_xdk_free_hook = lane_free;
    for (i = 0; i < rc_func_count; i++)
        rc_active[i] = 1;
    R.esp = RC_STACK_HI - 64;
    R.fcw = 0x027F;
    rc_set_fcw(R.fcw);
    gdl_boot_log("recomp: %u functions as C, window at %p", rc_func_count, (void *)rc_mem);
    return 0;
}

static void run_table(const char *what, uint32_t a, uint32_t z)
{
    for (; a < z; a += 4) {
        uint32_t fn = RD32(a);
        if (fn == 0 || fn == 0xFFFFFFFFu)
            continue;
        if (!rc_find(fn)) {
            /* Cut start-up code (impure C runtime): a stub on the Win32
             * boot path too. */
            gdl_boot_log("%s %08X isn't C; skipped", what, fn);
            continue;
        }
        gdl_boot_log("%s %08X", what, fn);
        rc_call_guest(fn, 0, NULL);
    }
}

void rc_x64_run(void)
{
    static const uint32_t no_args[3];
    if (rc_boot.fpinit && RD32(rc_boot.fpinit)) {
        /* The C runtime's x87 set-up: the control word rc_x64_init set
         * already, unless it was lifted. */
        if (rc_find(RD32(rc_boot.fpinit))) {
            gdl_boot_log("fp init");
            rc_call_guest(RD32(rc_boot.fpinit), 0, NULL);
        } else {
            gdl_boot_log("fp init %08X isn't C; control word %04X", RD32(rc_boot.fpinit), R.fcw);
        }
    }
    run_table("init", rc_boot.xi_a, rc_boot.xi_z);
    run_table("ctor", rc_boot.xc_a, rc_boot.xc_z);
    gdl_boot_log("main");
    rc_call_guest(rc_boot.main, 3, no_args);
}

void gdl_recomp_dump(void)
{
    const char *on = getenv("GDL_RECOMP_IMPORTS");
    uint32_t i, used = 0;
    gdl_boot_log("recomp: heap %u KB at the top, %u KB live at peak", (heap_top - RC_HEAP_LO) >> 10,
                 heap_peak >> 10);
    profile_dump();
#ifdef RC_TRACK_FN
    fn_samples_dump();
#endif
#ifdef RC_COUNT_CALLS
    calls_dump();
#endif
    if (!on || *on != '1')
        return;
    rc_timer_stats();
    for (i = 0; i < rc_import_count; i++) {
        if (rc_imp_calls[i]) {
            used++;
            gdl_boot_log("recomp: import %s %u calls", rc_imports[i].name, rc_imp_calls[i]);
        }
    }
    gdl_boot_log("recomp: %u of %u imports called", used, rc_import_count);
}
