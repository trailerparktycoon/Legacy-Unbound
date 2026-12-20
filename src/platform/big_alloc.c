/* The game's two big blocks, the pool (ml_mem.c's InitMemHandler, through
 * src/game/patches.txt) and the Xbox image's shadow (src/game/datafill.c),
 * zeroed. On every 64-bit desktop and Android they go at 0x6635'7A480000 and up,
 * the same address on each build and each run (docs/livecopy.md, "The
 * pool's address"): a live copy's image takes a word for a pool pointer by
 * its value, so a word of the game's data that happens to read as an
 * address in the pool does so on every console alike, and two runs or two
 * builds make the same image of the same game. That address is apart from
 * the rest of each process too (on the Mac the large mallocs would
 * otherwise share the pool's top word, 0x100, just past the 1 TB main.c's
 * mac_memory_high keeps free). Where the address is taken or out of reach
 * (Android's 39-bit address spaces, the Switch, 32-bit builds) the block
 * comes from calloc, and gdl: says so. */
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>

#include <stdio.h>

#if UINTPTR_MAX > 0xFFFFFFFFu && defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#define FIXED_BASE 1
#elif UINTPTR_MAX > 0xFFFFFFFFu && (defined(__APPLE__) || defined(__linux__)) && !defined(__SWITCH__)
#include <sys/mman.h>
#define FIXED_BASE 1
#endif

void *gdl_big_alloc(size_t n);

void *gdl_big_alloc(size_t n)
{
#ifdef FIXED_BASE
    /* Not a round number: the Xbox image's shadow first sat at
     * 0x6600'00000000, and a pair of ints 0 and 0x6600 in the game's data
     * read as a pointer to its first byte on the desktops and as data on
     * the Switch (docs/livecopy.md, "The pool's address"). */
    static uintptr_t next = 0x66357A480000ull;
    void *p;
#ifdef _WIN32
    p = VirtualAlloc((void *)next, n, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
#else
    p = mmap((void *)next, n, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
    if (p == MAP_FAILED)
        p = NULL;
#ifndef __APPLE__ /* the Mac keeps a block mmap put elsewhere: apart from the heap still */
    else if ((uintptr_t)p != next) { /* only a hint: somewhere else instead */
        munmap(p, n);
        p = NULL;
    }
#endif
#endif
    if (p) {
        next = ((uintptr_t)p + n + 0xFFFFFFull) & ~(uintptr_t)0xFFFFFFull;
        return p;
    }
    printf("gdl: big_alloc: 0x%llx is taken, %zu bytes from the heap instead (live copies "
           "between builds may send more)\n", (unsigned long long)next, n);
#endif
    return calloc(1, n);
}
