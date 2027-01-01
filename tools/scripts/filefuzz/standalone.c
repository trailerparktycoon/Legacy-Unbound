/* The main of a filefuzz target built without libFuzzer: writes the
 * target's seeds, runs files, or mutates the seeds for a while.
 *
 *   fuzz_x --seeds <dir>     each seed as a file, for libFuzzer's corpus
 *   fuzz_x <file> ...        those inputs, once each (to repeat a finding)
 *   fuzz_x --run <seconds>   a plain mutating loop over the seeds
 */
#include "filefuzz.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static uint64_t rng = 0x9E3779B97F4A7C15ull;
static uint32_t rnd(uint32_t n)
{
    rng ^= rng << 13;
    rng ^= rng >> 7;
    rng ^= rng << 17;
    return n ? (uint32_t)(rng >> 32) % n : 0;
}

/* The input being run, for a finding to repeat (a sanitizer aborts). */
static void keep_input(const uint8_t *d, size_t n)
{
    const char *path = getenv("FILEFUZZ_LAST");
    FILE *f = path && *path ? fopen(path, "wb") : NULL;
    if (f) {
        fwrite(d, 1, n, f);
        fclose(f);
    }
}

static size_t mutate(uint8_t *d, size_t n)
{
    static const uint32_t odd[] = {0, 1, 0x7F, 0x80, 0xFF, 0x7FFF, 0x8000, 0xFFFF, 0x7FFFFFFF, 0x80000000u, 0xFFFFFFFFu, 2048};
    for (uint32_t k = 1 + rnd(4); k--;) {
        uint32_t what = rnd(6);
        if (what == 0 && n)
            d[rnd((uint32_t)n)] ^= (uint8_t)(1u << rnd(8));
        else if (what == 1 && n)
            d[rnd((uint32_t)n)] = (uint8_t)rnd(256);
        else if (what == 2 && n >= 4) {
            uint32_t v = odd[rnd(sizeof odd / sizeof odd[0])];
            memcpy(d + rnd((uint32_t)n - 3), &v, 4);
        } else if (what == 3 && n)
            n = rnd((uint32_t)n + 1); /* cut off */
        else if (what == 4 && n && n < FILEFUZZ_MAX) {
            size_t at = rnd((uint32_t)n), len = 1 + rnd(64);
            if (n + len > FILEFUZZ_MAX)
                len = FILEFUZZ_MAX - n;
            memmove(d + at + len, d + at, n - at);
            n += len;
        } else if (what == 5 && n > 1) {
            size_t at = rnd((uint32_t)n), len = 1 + rnd(64);
            if (at + len > n)
                len = n - at;
            memmove(d + at, d + at + len, n - at - len);
            n -= len;
        }
    }
    return n;
}

int main(int argc, char **argv)
{
    uint8_t *d = malloc(FILEFUZZ_MAX), *work;
    size_t n;
    unsigned seeds = 0;

    if (!d)
        return 2;
    if (argc == 3 && !strcmp(argv[1], "--seeds")) {
        for (unsigned i = 0; (n = fuzz_seed(i, d, FILEFUZZ_MAX)) != 0; i++) {
            char path[1024];
            FILE *f;
            snprintf(path, sizeof path, "%s/seed-%02u", argv[2], i);
            if (!(f = fopen(path, "wb")) || fwrite(d, 1, n, f) != n || fclose(f) != 0)
                return 2;
        }
        free(d);
        return 0;
    }
    if (argc == 3 && !strcmp(argv[1], "--run")) {
        time_t end = time(NULL) + atoi(argv[2]);
        unsigned long runs = 0;
        while ((n = fuzz_seed(seeds, d, FILEFUZZ_MAX)) != 0)
            seeds++;
        if (!seeds) {
            fprintf(stderr, "no seeds\n");
            return 2;
        }
        do {
            /* An exact-size copy, so a read past the end is seen. */
            n = fuzz_seed(rnd(seeds), d, FILEFUZZ_MAX);
            n = mutate(d, n);
            work = malloc(n ? n : 1);
            memcpy(work, d, n);
            keep_input(work, n);
            LLVMFuzzerTestOneInput(work, n);
            free(work);
            runs++;
        } while ((runs & 15) || time(NULL) < end);
        printf("%lu inputs from %u seeds, no finding\n", runs, seeds);
        free(d);
        return 0;
    }
    for (int i = 1; i < argc; i++) {
        FILE *f = fopen(argv[i], "rb");
        if (!f) {
            fprintf(stderr, "can't open %s\n", argv[i]);
            return 2;
        }
        n = fread(d, 1, FILEFUZZ_MAX, f);
        fclose(f);
        work = malloc(n ? n : 1);
        memcpy(work, d, n);
        LLVMFuzzerTestOneInput(work, n);
        free(work);
        printf("%s: ok\n", argv[i]);
    }
    free(d);
    return 0;
}
