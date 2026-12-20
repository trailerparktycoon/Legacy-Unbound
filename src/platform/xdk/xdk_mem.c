/* Memory for objects the game reads itself (include/xdk/xdk_types.h). */
#include "xdk/xdk_types.h"

#include <SDL.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/* Host targets (docs/livecopy.md, "Host pointers"): every block of the
 * port's own memory that game memory may point at, by address and size.
 * A live copy's image takes a word for a host pointer ("local": each
 * console keeps its own) only when it points into one of these; any other
 * word is the game's data and is copied as it is. An open-addressed table,
 * keyed by the block's address; a removed one leaves a tombstone. */
typedef struct {
    uintptr_t p; /* 0 empty, 1 removed */
    size_t n;
} Target;

static Target *tg;
static size_t tg_cap, tg_used, tg_live;
static SDL_SpinLock tg_lock;

static size_t tg_slot(uintptr_t p, size_t cap)
{
    uint64_t h = (uint64_t)p * 0x9E3779B97F4A7C15ull;
    return (size_t)(h >> 20) & (cap - 1);
}

static void tg_put(Target *t, size_t cap, uintptr_t p, size_t n)
{
    size_t i = tg_slot(p, cap);
    while (t[i].p > 1 && t[i].p != p)
        i = (i + 1) & (cap - 1);
    t[i].p = p;
    t[i].n = n;
}

void gdl_host_target_add(const void *p, size_t n)
{
    if (!p)
        return;
    SDL_AtomicLock(&tg_lock);
    if ((tg_used + 1) * 2 > tg_cap) {
        size_t cap = tg_cap ? tg_cap : 1024;
        Target *t;
        while ((tg_live + 1) * 2 > cap)
            cap *= 2;
        if (tg_live * 4 > cap)
            cap *= 2;
        t = (Target *)calloc(cap, sizeof *t);
        if (!t) {
            SDL_AtomicUnlock(&tg_lock);
            return;
        }
        for (size_t i = 0; i < tg_cap; i++)
            if (tg[i].p > 1)
                tg_put(t, cap, tg[i].p, tg[i].n);
        free(tg);
        tg = t;
        tg_cap = cap;
        tg_used = tg_live;
    }
    {
        size_t i = tg_slot((uintptr_t)p, tg_cap);
        while (tg[i].p > 1 && tg[i].p != (uintptr_t)p)
            i = (i + 1) & (tg_cap - 1);
        if (tg[i].p != (uintptr_t)p) {
            tg_live++;
            if (tg[i].p == 0)
                tg_used++;
        }
        tg[i].p = (uintptr_t)p;
        tg[i].n = n ? n : 1;
    }
    SDL_AtomicUnlock(&tg_lock);
}

/* A freed block stays a target: the game keeps pointers into memory it
 * has let go (wall_col's world object after a level change, a texture of
 * the level before), which on the Xbox were as stale and never read, and
 * a copy must keep each console's own of those too. A block allocated at
 * the same address later replaces it. */
void gdl_host_target_remove(const void *p)
{
    (void)p;
}

/* The targets as (start, end) pairs ordered by start (they may overlap: a
 * freed block and one allocated inside it later) in a malloc'd
 * array; their count, or -1. */
static int by_start(const void *a, const void *b)
{
    uintptr_t x = ((const uintptr_t *)a)[0], y = ((const uintptr_t *)b)[0];
    return x < y ? -1 : x > y;
}

int gdl_host_targets(uintptr_t **out)
{
    uintptr_t *r;
    size_t k = 0;

    SDL_AtomicLock(&tg_lock);
    r = (uintptr_t *)malloc((tg_live ? tg_live : 1) * 2 * sizeof *r);
    if (r)
        for (size_t i = 0; i < tg_cap; i++)
            if (tg[i].p > 1) {
                r[2 * k] = tg[i].p;
                r[2 * k + 1] = tg[i].p + tg[i].n;
                k++;
            }
    SDL_AtomicUnlock(&tg_lock);
    if (!r)
        return -1;
    qsort(r, k, 2 * sizeof *r, by_start);
    *out = r;
    return (int)k;
}

#ifdef __APPLE__
/* The Mac's host targets above 1 TB, as every other desktop's heap is
 * (docs/livecopy.md, "Host pointers"). Its malloc keeps blocks a few GB
 * up, where two small ints side by side (12 and 12: 0xC'0000000C) read as
 * an address in one; a target there took such a pair for a host pointer
 * in one process and not in the next, and two consoles' images of the
 * same game differed. Size classes of 16 bytes to 1 MB, each block with a
 * 16-byte header saying its class, carved from slabs at 0x6700'xxxxxxxx
 * (big_alloc.c's pool and shadow are at 0x6635'); a bigger block is a
 * mapping of its own. Freed blocks go on their class's list. */
#include <sys/mman.h>

#define HC_MIN_SHIFT 4
#define HC_MAX_SHIFT 20
#define HC_SLAB (8u << 20)
static uintptr_t hc_next = 0x670000000000ull;
static unsigned char *hc_slab, *hc_slab_end;
static void *hc_free[HC_MAX_SHIFT + 1];
static SDL_SpinLock hc_lock;

static void *hc_map(size_t n)
{
    void *p = mmap((void *)hc_next, n, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
    if (p == MAP_FAILED)
        return NULL;
    hc_next = ((uintptr_t)p + n + 0xFFFFull) & ~(uintptr_t)0xFFFFull;
    return p;
}

static void *hc_alloc(size_t n)
{
    unsigned k = HC_MIN_SHIFT;
    unsigned char *b;
    size_t need = n + 16;

    while (k <= HC_MAX_SHIFT && ((size_t)1 << k) < need)
        k++;
    SDL_AtomicLock(&hc_lock);
    if (k > HC_MAX_SHIFT) {
        size_t m = (need + 0xFFFF) & ~(size_t)0xFFFF;
        b = (unsigned char *)hc_map(m);
        SDL_AtomicUnlock(&hc_lock);
        if (!b)
            return NULL;
        memcpy(b, &m, sizeof m);
        b[15] = 0xFF; /* a mapping of its own */
        return b + 16;
    }
    if (hc_free[k]) {
        b = (unsigned char *)hc_free[k];
        memcpy(&hc_free[k], b + 16, sizeof(void *));
    } else {
        size_t sz = (size_t)1 << k;
        if (!hc_slab || (size_t)(hc_slab_end - hc_slab) < sz) {
            hc_slab = (unsigned char *)hc_map(HC_SLAB);
            hc_slab_end = hc_slab ? hc_slab + HC_SLAB : NULL;
        }
        if (!hc_slab) {
            SDL_AtomicUnlock(&hc_lock);
            return NULL;
        }
        b = hc_slab;
        hc_slab += sz;
    }
    SDL_AtomicUnlock(&hc_lock);
    memset(b, 0, (size_t)1 << k);
    b[15] = (unsigned char)k;
    return b + 16;
}

static void hc_release(void *p)
{
    unsigned char *b = (unsigned char *)p - 16;
    unsigned k = b[15];

    if (k == 0xFF) {
        size_t m;
        memcpy(&m, b, sizeof m);
        munmap(b, m);
        return;
    }
    SDL_AtomicLock(&hc_lock);
    memcpy(b + 16, &hc_free[k], sizeof(void *));
    hc_free[k] = b;
    SDL_AtomicUnlock(&hc_lock);
}

/* Ours, or the C library's (one from before, or a fallback). */
static int hc_ours(const void *p)
{
    return (uintptr_t)p >= 0x670000000000ull && (uintptr_t)p < 0x680000000000ull;
}
#endif

/* A block of the port's own that game memory points at: a host target,
 * zeroed (on the Mac above 1 TB, as above). */
void *gdl_host_calloc(size_t count, size_t size)
{
    void *p = NULL;
    if (size && count > (size_t)-1 / size)
        return NULL;
#ifdef __APPLE__
    p = hc_alloc(count * size);
#endif
    if (!p)
        p = calloc(count, size);
    gdl_host_target_add(p, count * size);
    return p;
}

void gdl_host_free(void *p)
{
    if (!p)
        return;
    gdl_host_target_remove(p);
#ifdef __APPLE__
    if (hc_ours(p)) {
        hc_release(p);
        return;
    }
#endif
    free(p);
}

void *gdl_xdk_calloc(size_t count, size_t size)
{
    return gdl_host_calloc(count, size);
}

void *gdl_xdk_calloc_data(size_t count, size_t size)
{
    return calloc(count, size);
}

void gdl_xdk_free(void *p)
{
    gdl_host_free(p);
}
