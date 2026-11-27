/* The decomp's data tables from the player's XBE at start-up
 * (GDL_DATA_AT_RUNTIME, docs/data-at-runtime.md).
 *
 * gen_game.py gives every src/data and src/rdata unit a fill function
 * (tools/scripts/datarun.py) that hands each value's Xbox address, kind and
 * Xbox width to put(), with the host slot it belongs in: the C designator
 * of that slot, so the host compiler laid it out, and sizeof it. With
 * GDL_DATA_AT_RUNTIME the units hold zeros where the values were and put()
 * stores each one. A normal build has the values compiled in; there
 * GDL_DATA_VERIFY=1 checks every row against them (what the run-time fill
 * would store must be what the compiler made of the literal) and stops. */
#include "datarun.h"
#include "datafill.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define GDL_K_UINT 1
#define GDL_K_SINT 2
#define GDL_K_FLOAT 3
#define GDL_K_STR 4
#define LOG_MAX 12

typedef void (*gdl_datarun_put)(unsigned int xva, int kind, unsigned int xsize, void *host,
                                unsigned int hsize);
typedef void (*gdl_datarun_fn)(gdl_datarun_put put);

extern const gdl_datarun_fn gdl_datarun_units[]; /* datarun_table.c, generated */
extern const int gdl_datarun_at_runtime;

static const GdlXbe *cur;
static int verify;
static unsigned rows, bad, differ, logged;

/* The bytes the slot gets: an integer widened by its sign to the host
 * width, as C converts the constant (a 32-bit Xbox pointer slot's number
 * into an 8-byte pointer, a long on the Switch); a float as it is; a
 * string's bytes, the rest of the array zero. 0 on success. */
static int value(const uint8_t *p, int kind, unsigned xsize, unsigned hsize, uint8_t *out)
{
    memset(out, 0, hsize);
    if (kind == GDL_K_STR) {
        if (xsize > hsize)
            return -1;
        memcpy(out, p, xsize);
        return 0;
    }
    if (kind == GDL_K_FLOAT) {
        if (xsize != hsize || (xsize != 4 && xsize != 8))
            return -1;
        memcpy(out, p, xsize);
        return 0;
    }
    if ((kind != GDL_K_UINT && kind != GDL_K_SINT) || xsize > 8 || hsize > 8 || hsize < xsize)
        return -1;
    {
        uint64_t v = 0;
        for (unsigned i = 0; i < xsize; i++)
            v |= (uint64_t)p[i] << (8 * i);
        if (kind == GDL_K_SINT && xsize < 8 && (v >> (8 * xsize - 1)) & 1)
            v |= ~(uint64_t)0 << (8 * xsize);
        for (unsigned i = 0; i < hsize; i++)    /* little-endian on every host */
            out[i] = (uint8_t)(v >> (8 * i));
    }
    return 0;
}

static void put(unsigned int xva, int kind, unsigned int xsize, void *host, unsigned int hsize)
{
    uint8_t want[256];
    const uint8_t *p = gdl_xbe_at(cur, xva, xsize);

    rows++;
    if (!p || hsize > sizeof want || value(p, kind, xsize, hsize, want) != 0) {
        bad++;
        if (logged++ < LOG_MAX)
            printf("gdl: data: %08X (kind %d, %u bytes into %u): %s\n", xva, kind, xsize, hsize,
                   p ? "doesn't fit its slot" : "not in the XBE's file bytes");
        return;
    }
    if (!verify) {
        memcpy(host, want, hsize);
        return;
    }
    if (memcmp(host, want, hsize) != 0) {
        differ++;
        if (logged++ < LOG_MAX) {
            printf("gdl: data: verify: %08X (kind %d, %u bytes into %u): built", xva, kind, xsize,
                   hsize);
            for (unsigned i = 0; i < hsize && i < 16; i++)
                printf(" %02X", ((const uint8_t *)host)[i]);
            printf(", the fill would store");
            for (unsigned i = 0; i < hsize && i < 16; i++)
                printf(" %02X", want[i]);
            printf("\n");
        }
    }
}

int gdl_datarun_fill(const GdlXbe *x)
{
    const char *v = getenv("GDL_DATA_VERIFY");
    unsigned units = 0;

    verify = v && *v && strcmp(v, "0") != 0;
    if (gdl_datarun_at_runtime && verify) {
        printf("gdl: data: GDL_DATA_VERIFY needs a build with the values compiled in "
               "(this one fills them at start-up)\n");
        exit(1);
    }
    if (!gdl_datarun_at_runtime && !verify)
        return 0;
    if (!gdl_data_sha1[0]) {   /* the values must come from the XBE the decomp was made from */
        printf("gdl: data: the build has no default.sha1 to check the XBE against\n");
        return -1;
    }
    cur = x;
    for (const gdl_datarun_fn *f = gdl_datarun_units; *f; f++) {
        (*f)(put);
        units++;
    }
    cur = NULL;
    if (verify) {
        printf("gdl: data: verify: %u values in %u units, %u differ from the build, %u don't "
               "fit\n", rows, units, differ, bad);
        fflush(stdout);
        exit(differ || bad ? 1 : 0);
    }
    printf("gdl: data: %u values from %s into %u data units%s\n", rows, x->path, units,
           bad ? "; some failed" : "");
    fflush(stdout);
    return bad ? -1 : 0;
}
