/* The allocators for what game memory points at (xdk_mem.c): each block goes
 * back to the heap it came from, wherever the system puts the C library's.
 * xdk_mem.c is built into this file over a stand-in for the C library's
 * heap. On the desktops that one puts its blocks in the arena's terabyte
 * every time, as glibc does in about 1 start in 16 on Linux with
 * mmap_rnd_bits=32: such a block was taken for the arena's, and its memory
 * was never given back. */
#include "xdk/xdk_types.h"

#include <SDL.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void *lib_calloc(size_t count, size_t size);
static void lib_free(void *p);
#define calloc lib_calloc
#define free lib_free
#include "../xdk_mem.c"
#undef calloc
#undef free

static int failures;

#define CHECK(c)                                                         \
    do {                                                                 \
        if (!(c)) {                                                      \
            fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #c); \
            failures++;                                                  \
        }                                                                \
    } while (0)

static int lib_live; /* the stand-in's blocks not given back yet */

#ifdef HC_ARENA
/* With lib_near set, a block of the stand-in's is a mapping of its own at
 * the next free place from lib_at, lib_front bytes into it; else malloc's. */
#define LIB_MAX 256
static struct {
    unsigned char *p, *map;
    size_t n;
} lib[LIB_MAX];
static int lib_near;
static uintptr_t lib_at;
static size_t lib_front;
static SDL_SpinLock lib_lock;

static unsigned char *map_at(uintptr_t at, size_t n)
{
#ifdef _WIN32
    return (unsigned char *)VirtualAlloc((void *)at, n, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
#else
    void *p = mmap((void *)at, n, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
    if (p == MAP_FAILED)
        return NULL;
    if (p != (void *)at) {
        munmap(p, n);
        return NULL;
    }
    return (unsigned char *)p;
#endif
}
#endif

static void *lib_calloc(size_t count, size_t size)
{
#ifdef HC_ARENA
    /* The table of targets (a count of 1,024 and up) stays malloc's. */
    if (lib_near && count == 1) {
        size_t n = (size + lib_front + 0xFFFF) & ~(size_t)0xFFFF;
        void *p = NULL;
        int i = 0;
        SDL_AtomicLock(&lib_lock);
        while (i < LIB_MAX && lib[i].p)
            i++;
        for (int tries = 0; i < LIB_MAX && !p && tries < 64; tries++) {
            unsigned char *map = map_at(lib_at, n);
            lib_at += n + 0x10000; /* nothing mapped between two blocks */
            if (map) {
                lib[i].map = map;
                lib[i].n = n;
                p = lib[i].p = map + lib_front;
                lib_live++;
            }
        }
        SDL_AtomicUnlock(&lib_lock);
        return p;
    }
#endif
    return calloc(count, size);
}

static void lib_free(void *p)
{
#ifdef HC_ARENA
    SDL_AtomicLock(&lib_lock);
    for (int i = 0; p && i < LIB_MAX; i++)
        if (lib[i].p == p) {
            hc_unmap(lib[i].map, lib[i].n);
            lib[i].p = NULL;
            lib_live--;
            p = NULL;
        }
    SDL_AtomicUnlock(&lib_lock);
#endif
    free(p);
}

static int all(const unsigned char *p, size_t n, unsigned char v)
{
    for (size_t i = 0; i < n; i++)
        if (p[i] != v)
            return 0;
    return 1;
}

/* Blocks of every size class and of a mapping of their own, from both
 * allocators: zeroed, aligned, none in another's bytes, all given back. */
static void test_mix(void)
{
    enum { N = 64 };
    static unsigned char *p[N];
    static size_t n[N];
    unsigned r = 1;
    int zeroed = 1, kept = 1, aligned = 1;

    for (int i = 0; i < 6000 + N; i++) {
        int k = i < 6000 ? (int)((r = r * 1103515245u + 12345u) >> 16) % N : i - 6000;
        if (p[k]) {
            kept &= all(p[k], n[k], (unsigned char)(k + 1));
            gdl_xdk_free(p[k]);
            p[k] = NULL;
        } else if (i < 6000) {
            r = r * 1103515245u + 12345u;
            n[k] = ((size_t)1 << (r >> 16) % (i % 64 ? 17 : 22)) + (r >> 8) % 16;
            p[k] = (unsigned char *)((r >> 5) & 1 ? gdl_xdk_calloc_data(1, n[k]) : gdl_xdk_calloc(1, n[k]));
            if (!p[k]) {
                CHECK(!"memory");
                return;
            }
            aligned &= !((uintptr_t)p[k] & (2 * sizeof(void *) - 1)); /* malloc's: 8 on x86 */
            zeroed &= all(p[k], n[k], 0);
            memset(p[k], k + 1, n[k]);
        }
    }
    CHECK(zeroed);
    CHECK(kept);
    CHECK(aligned);
    CHECK(lib_live == 0);
}

/* Blocks made in one thread and freed in another. */
typedef struct {
    size_t n;
    unsigned char v, bytes[1];
} Shared;
static void *slots[32];
static SDL_atomic_t broken;

static void check_free(Shared *s)
{
    if (s && !all(s->bytes, s->n, s->v))
        SDL_AtomicAdd(&broken, 1);
    gdl_xdk_free(s);
}

static int SDLCALL trader(void *arg)
{
    unsigned r = (unsigned)(uintptr_t)arg;
    for (int i = 0; i < 2000; i++) {
        size_t n;
        Shared *s;
        r = r * 1103515245u + 12345u;
        n = i % 128 ? (r >> 16) % 5000 : (size_t)2 << 20;
        s = (Shared *)((r >> 8) & 1 ? gdl_xdk_calloc_data(1, sizeof *s + n) : gdl_xdk_calloc(1, sizeof *s + n));
        if (!s) {
            SDL_AtomicAdd(&broken, 1);
            return 0;
        }
        s->n = n;
        s->v = (unsigned char)(r >> 24);
        memset(s->bytes, s->v, n);
        check_free((Shared *)SDL_AtomicSetPtr(&slots[(r >> 11) % 32], s));
    }
    return 0;
}

static void test_threads(void)
{
    SDL_Thread *t[4];
    for (int i = 0; i < 4; i++)
        t[i] = SDL_CreateThread(trader, "trader", (void *)(uintptr_t)(i + 1));
    for (int i = 0; i < 4; i++)
        SDL_WaitThread(t[i], NULL);
    for (int i = 0; i < 32; i++)
        check_free((Shared *)SDL_AtomicSetPtr(&slots[i], NULL));
    CHECK(SDL_AtomicGet(&broken) == 0);
    CHECK(lib_live == 0);
}

#ifdef HC_ARENA
static int in_arena(const void *p)
{
    return (uintptr_t)p >= HC_BASE && (uintptr_t)p < HC_END;
}

/* One data block of the C library's at `at`: given back once freed. */
static int given_back(uintptr_t at, size_t front)
{
    void *p;
    lib_near = 1;
    lib_at = at;
    lib_front = front;
    p = gdl_xdk_calloc_data(1, 256 << 10);
    CHECK(p && lib_live == 1 && in_arena(p));
    if (p && front) /* glibc's header: the block's size, and that it's a mapping */
        ((size_t *)p)[-1] = (256 << 10) + 4096 + 2;
    gdl_xdk_free(p);
    return lib_live == 0;
}

static int test_places(void)
{
    const uintptr_t far_up = HC_BASE + (1ull << 39);
    static void *big[100];
    void *a, *b;
    uintptr_t next;

    /* As glibc's lie: a header in front. */
    if (!given_back(far_up, 16)) {
        fprintf(stderr, "test_xdk_mem: a data block in the arena's terabyte was never given back\n");
        failures++;
        return 0;
    }
    /* Nothing mapped in front, as with a big block of the Mac's malloc:
     * looking for a header there is a crash. */
    CHECK(given_back(far_up, 0));

    /* Right behind the arena's own memory. */
    a = gdl_xdk_calloc(1, 100);
    next = hc_next;
    CHECK(given_back(next, 0));

    /* Where a big block of the arena's was, with others around it (more of
     * them than its list of mappings starts with). */
    lib_near = 0;
    for (int i = 0; i < 100; i++) {
        big[i] = gdl_xdk_calloc(1, 1 << 20);
        CHECK(in_arena(big[i]));
    }
    for (int i = 0; i < 100; i++) {
        void *p = big[i * 37 % 100];
        gdl_xdk_free(p);
        CHECK(given_back((uintptr_t)p - 16, 0));
    }

    /* The arena takes its own back: a freed block is the next of its size. */
    gdl_xdk_free(a);
    b = gdl_xdk_calloc(1, 100);
    CHECK(b == a);
    gdl_xdk_free(b);

    /* No place left in the arena: a big object is the C library's too. */
    next = hc_next;
    hc_next = HC_END;
    lib_at = far_up;
    a = gdl_xdk_calloc(1, 3 << 20);
    CHECK(a && lib_live == 1);
    gdl_xdk_free(a);
    CHECK(lib_live == 0);
    hc_next = next;
    return 1;
}
#endif

int main(void)
{
    void *p = gdl_xdk_calloc(1, 0);
    gdl_xdk_free(p);
    gdl_xdk_free(NULL);
#ifdef HC_ARENA
    p = gdl_xdk_calloc(1, 200);
    if (!in_arena(p))
        printf("test_xdk_mem: no arena here, the C library's heap only\n");
    else if (!test_places())
        return 1;
    gdl_xdk_free(p);
#endif
    test_mix();
    test_threads();
    if (failures) {
        fprintf(stderr, "test_xdk_mem: %d check(s) failed\n", failures);
        return 1;
    }
    printf("test_xdk_mem: ok\n");
    return 0;
}
