/* A saves file (.lus) as a player picks one, a download brings one or a
 * backup holds one (src/platform/xdk/xapi/savebundle.c): refused, or read
 * into characters that pack and read back the same. The input's own check
 * sum is put right three times in four, so the fuzzer gets past it. Every
 * 64th good one is also imported into a user folder and read back.
 *
 * SOURCES: src/platform/xdk/xapi/savebundle.c src/platform/xdk/xapi/charrec.c
 * LIBS: -lm
 */
#include "filefuzz.h"
#include "gdl_savebundle.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint32_t fnv(const uint8_t *p, size_t n)
{
    uint32_t h = 2166136261u;
    while (n--)
        h = (h ^ *p++) * 16777619u;
    return h;
}

static void need(int ok, const char *what)
{
    if (!ok) {
        fprintf(stderr, "fuzz_lus: %s\n", what);
        abort();
    }
}

static void import(const GdlLus *b)
{
    static GdlLus back;
    char user[600], err[300], path[GDL_LUS_PATH];
    const char *tmp = getenv("TMPDIR");

    snprintf(user, sizeof user, "%s/user", tmp && *tmp ? tmp : "/tmp");
    need(gdl_lus_apply(user, b, NULL, path, sizeof path, err, sizeof err) == 0, "a good file wasn't imported");
    gdl_lus_read(user, &back);
    need(gdl_lus_hash(&back) == gdl_lus_hash(b), "the import isn't what the file held");
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    static GdlLus a, b;
    static uint8_t out[GDL_LUS_MAX];
    static unsigned good;
    uint8_t *d = malloc(size ? size : 1);
    size_t n;

    memcpy(d, data, size);
    if (size >= GDL_LUS_HEAD && (data[8] & 3)) {
        uint32_t h = fnv(d + GDL_LUS_HEAD, size - GDL_LUS_HEAD);
        d[8] = (uint8_t)h;
        d[9] = (uint8_t)(h >> 8);
        d[10] = (uint8_t)(h >> 16);
        d[11] = (uint8_t)(h >> 24);
    }
    if (gdl_lus_parse(d, size, &a) == GDL_LUS_OK) {
        for (int s = -1; s <= GDL_CHAR_SLOTS; s++) {
            GdlLusSlotInfo i;
            char when[40];
            gdl_lus_slot_info(&a, s, &i);
            gdl_lus_time_text(i.time, when, sizeof when);
        }
        n = gdl_lus_pack(&a, out);
        need(n == size, "packed to another size");
        need(gdl_lus_parse(out, n, &b) == GDL_LUS_OK, "its own file refused");
        need(gdl_lus_hash(&a) == gdl_lus_hash(&b), "read back as other saves");
        if ((good++ & 63) == 0)
            import(&a);
    }
    free(d);
    return 0;
}

size_t fuzz_seed(unsigned i, uint8_t *out, size_t max)
{
    static const int slots[] = {0, 1, 3, 8};
    GdlLus *b;
    size_t n;

    if (i >= 4 || max < GDL_LUS_MAX)
        return 0;
    b = calloc(1, sizeof *b);
    for (int s = 0; s < slots[i]; s++) {
        b->present[s] = 1;
        b->time[s] = 1700000000 + s;
        memcpy(b->body[s], "HERO    ", 8);
        b->body[s][8] = (uint8_t)s;
        b->body[s][0x10 + s * 0x18] = 100;
    }
    n = gdl_lus_pack(b, out);
    free(b);
    return n;
}
