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

#if (defined(_WIN32) || defined(__APPLE__) || (defined(__linux__) && !defined(__ANDROID__))) && \
    UINTPTR_MAX > 0xFFFFFFFFu
#define HC_ARENA 1
/* The desktops' host targets at one fixed place, 0x7A5C'xxxxxxxx
 * (docs/livecopy.md, "Host pointers"). A word of game memory is taken for
 * a host pointer when its value lands in a target, so a target where the
 * game's data often lands turns that data into a pointer in one process
 * and not the next, and two consoles' images of the same game differ.
 * The Mac's malloc kept blocks a few GB up (12 and 12 side by side:
 * 0xC'0000000C); Windows' heap sits at 0x1xx' to 0x2xx', where an index
 * or a pair of 16-bit numbers beside a zero reads as an address (about
 * 40 words of a level's game memory each 4 GB there; the level route's
 * images differed in about 1 run of 20). No word of the game's memory
 * measured has 0x7A5C in its high half, and the place is the same in
 * every process, so a word reads the same way in each. Size classes of
 * 16 bytes to 1 MB, each block with a 16-byte header saying its class,
 * carved from 8 MB slabs; a bigger block is a mapping of its own. Freed
 * blocks go on their class's list. If the place is taken, the C library's
 * heap as before. */
#ifdef _WIN32
/* kernel32's, declared here: windows.h's types clash with the XDK's. */
__declspec(dllimport) void *__stdcall VirtualAlloc(void *addr, size_t n, unsigned long type, unsigned long protect);
__declspec(dllimport) int __stdcall VirtualFree(void *addr, size_t n, unsigned long type);
#define MEM_COMMIT 0x00001000
#define MEM_RESERVE 0x00002000
#define MEM_RELEASE 0x00008000
#define PAGE_READWRITE 0x04
#else
#include <sys/mman.h>
#endif

#define HC_BASE 0x7A5C00000000ull
#define HC_END (HC_BASE + (1ull << 40))

#define HC_MIN_SHIFT 4
#define HC_MAX_SHIFT 20
#define HC_SLAB (8u << 20)
static uintptr_t hc_next = HC_BASE;
static unsigned char *hc_slab, *hc_slab_end;
static void *hc_free[HC_MAX_SHIFT + 1];
static SDL_SpinLock hc_lock;

/* What the arena has mapped now, in address order (hc_next only goes up).
 * A block is the arena's when it lies in one of these. Its address alone
 * doesn't say: the system may put the C library's blocks in the same
 * terabyte (Linux with mmap_rnd_bits=32, about 1 start in 16), and what is
 * in front of such a block isn't the arena's to read. */
typedef struct {
    uintptr_t p, end;
} HcMap;
static HcMap *hc_maps;
static size_t hc_nmaps, hc_maps_cap;

static void hc_unmap(void *p, size_t n)
{
#ifdef _WIN32
    (void)n;
    VirtualFree(p, 0, MEM_RELEASE);
#else
    munmap(p, n);
#endif
}

/* n bytes at the next free place of the arena, zeroed and on the list
 * above; NULL when the arena is full or the system puts it elsewhere. */
static void *hc_map(size_t n)
{
    if (hc_nmaps == hc_maps_cap) {
        size_t cap = hc_maps_cap ? hc_maps_cap * 2 : 64;
        HcMap *m = (HcMap *)realloc(hc_maps, cap * sizeof *m);
        if (!m)
            return NULL;
        hc_maps = m;
        hc_maps_cap = cap;
    }
    for (int tries = 0; tries < 64 && hc_next + n <= HC_END; tries++) {
#ifdef _WIN32
        void *p = VirtualAlloc((void *)hc_next, n, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
        if (!p) { /* taken: past it */
            hc_next += (n + 0xFFFFull) & ~(uintptr_t)0xFFFFull;
            continue;
        }
#else
        void *p = mmap((void *)hc_next, n, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
        if (p == MAP_FAILED)
            return NULL;
#endif
        if ((uintptr_t)p != hc_next) { /* a hint the system didn't take: past it */
            hc_unmap(p, n);
            hc_next += (n + 0xFFFFull) & ~(uintptr_t)0xFFFFull;
            continue;
        }
        hc_next = ((uintptr_t)p + n + 0xFFFFull) & ~(uintptr_t)0xFFFFull;
        hc_maps[hc_nmaps].p = (uintptr_t)p;
        hc_maps[hc_nmaps].end = (uintptr_t)p + n;
        hc_nmaps++;
        return p;
    }
    return NULL;
}

static void *hc_alloc(size_t n)
{
    unsigned k = HC_MIN_SHIFT;
    unsigned char *b;
    size_t need = (n ? n : 1) + 16; /* a byte at least, so every block lies in its mapping */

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

/* The mapping p lies in, or hc_nmaps for none; under hc_lock. */
static size_t hc_find(uintptr_t p)
{
    size_t lo = 0, hi = hc_nmaps;
    while (lo < hi) { /* the first one that ends past p */
        size_t mid = (lo + hi) / 2;
        if (hc_maps[mid].end <= p)
            lo = mid + 1;
        else
            hi = mid;
    }
    return lo < hc_nmaps && p >= hc_maps[lo].p ? lo : hc_nmaps;
}

/* Takes a block of the arena's back; 0 for one of the C library's (bulk
 * data, or a block from when the arena had no place), which is left alone. */
static int hc_release(void *p)
{
    unsigned char *b = (unsigned char *)p - 16;
    size_t i;
    unsigned k;

    SDL_AtomicLock(&hc_lock);
    i = hc_find((uintptr_t)p);
    if (i == hc_nmaps) {
        SDL_AtomicUnlock(&hc_lock);
        return 0;
    }
    k = b[15];
    if (k == 0xFF) {
        size_t m;
        /* Off the list first: once unmapped, the place may be the C library's. */
        hc_nmaps--;
        memmove(hc_maps + i, hc_maps + i + 1, (hc_nmaps - i) * sizeof *hc_maps);
        SDL_AtomicUnlock(&hc_lock);
        memcpy(&m, b, sizeof m);
        hc_unmap(b, m);
        return 1;
    }
    memcpy(b + 16, &hc_free[k], sizeof(void *));
    hc_free[k] = b;
    SDL_AtomicUnlock(&hc_lock);
    return 1;
}
#endif

/* A block of the port's own that game memory points at: a host target,
 * zeroed (on the desktops in the arena above). */
void *gdl_host_calloc(size_t count, size_t size)
{
    void *p = NULL;
    if (size && count > (size_t)-1 / size)
        return NULL;
#ifdef HC_ARENA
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
#ifdef HC_ARENA
    if (hc_release(p))
        return;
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
