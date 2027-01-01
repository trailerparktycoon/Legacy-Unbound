/* The game's two big blocks, its memory pool and the Xbox image's shadow
 * (src/platform/big_alloc.c). They go at fixed addresses, so that a live copy of
 * a running game reads the same on every console (docs/livecopy.md, "The pool's
 * address"), and where something else is there already, an overlay's DLL say, the
 * game has to start all the same, on memory that is just as empty.
 *
 * big_alloc.c is included for the system's headers it picks. */
#include "../../platform/big_alloc.c"

#include <string.h>

#include "../../platform/xdk/xapi/tests/check.h"

#define FIRST ((3u << 20) + 123)
#define SECOND ((1u << 20) + 7)
#define SMALL 5000

static int all(const unsigned char *p, size_t n, int value)
{
    for (size_t i = 0; i < n; i++)
        if (p[i] != value)
            return 0;
    return 1;
}

#ifdef FIXED_BASE
/* Where the block after p's n bytes goes: at the next 16 MB. */
static uintptr_t after(const void *p, size_t n)
{
    return ((uintptr_t)p + n + 0xFFFFFFu) & ~(uintptr_t)0xFFFFFFu;
}

/* Somebody else's page at address `at`; NULL where the system won't put it
 * there. */
static unsigned char *take(uintptr_t at)
{
#ifdef _WIN32
    return (unsigned char *)VirtualAlloc((void *)at, 4096, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
#else
    void *p = mmap((void *)at, 4096, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
    return (uintptr_t)p == at ? (unsigned char *)p : NULL;
#endif
}
#endif

int main(void)
{
    static unsigned char *a, *b, *c; /* never freed, as the game's aren't */
    unsigned char *theirs = NULL;
    volatile unsigned char *old; /* volatile, or the compiler leaves its stores out */

    a = (unsigned char *)gdl_big_alloc(FIRST);
    b = (unsigned char *)gdl_big_alloc(SECOND);
    CHECK(a != NULL && b != NULL);
    if (!a || !b)
        return check_result("big_alloc");
    /* Empty, and apart. */
    CHECK(all(a, FIRST, 0));
    CHECK(all(b, SECOND, 0));
    memset(a, 0xA5, FIRST);
    CHECK(all(b, SECOND, 0));
    memset(b, 0x5A, SECOND);
    CHECK(all(a, FIRST, 0xA5));

#ifdef FIXED_BASE
#ifndef __APPLE__ /* the Mac keeps a block that was put elsewhere */
    /* The second at its own place too: wherever malloc likes, one run in ten
     * took a word of a level's data for a pointer into the block. */
    CHECK_EQ((uintptr_t)b, after(a, FIRST));
#endif
    theirs = take(after(b, SECOND));
    if (theirs)
        memset(theirs, 0x77, 4096);
#endif
    /* With the address taken, or in a build without one, the block is the
     * heap's: empty too, over whatever was there before. */
    old = (volatile unsigned char *)malloc(SMALL);
    for (size_t i = 0; old && i < SMALL; i++)
        old[i] = 0xEE;
    free((void *)old);
    c = (unsigned char *)gdl_big_alloc(SMALL);
    CHECK(c != NULL);
    if (c) {
        CHECK(all(c, SMALL, 0));
        memset(c, 0xC3, SMALL);
    }
    CHECK(!theirs || all(theirs, 4096, 0x77));
    CHECK(all(a, FIRST, 0xA5) && all(b, SECOND, 0x5A));
    return check_result("big_alloc");
}
