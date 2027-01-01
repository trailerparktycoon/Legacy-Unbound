/* filefuzz target: the player's default.xbe, as the game reads it when it
 * starts: its headers and sections (xbe.c), and the data tables filled from
 * it (datafill.c, datarun.c), over small tables of every kind made up here.
 *
 * The game takes only the US release's file, by its SHA-1. Here every file
 * passes that check, so the fill runs on whatever the input is.
 *
 * SOURCES: src/platform/xbe.c src/game/datafill.c src/game/datarun.c src/platform/button_words.c
 * FLAGS: -Isrc/game -D_GNU_SOURCE -include include/port_compat.h
 */
#include "discimg.h"
#include "filefuzz.h"

#include "datafill.h"
#include "gdl_loadstats.h"
#include "gdl_xbe.h"
#include "xdk/xapi.h"

#define BASE 0x10000u
#define IMAGE 0x4000u

/* ---- the tables ---- */

static unsigned char raw_a[64], raw_tail[256];
static void *one_ptr, *four_ptrs[4];
typedef struct {
    int a;
    char *name[2];
    float f;
} Rec;
static Rec recs[3];
static const GdlField rec_fields[] = {{"a", 0, 4, offsetof(Rec, a), 0, GDL_FIELD_RAW},
                                      {"name", 4, 8, offsetof(Rec, name), 2, GDL_FIELD_PTR},
                                      {"f", 12, 4, offsetof(Rec, f), 0, GDL_FIELD_RAW}};
static const GdlLayout rec_layout = {"Rec", 16, sizeof(Rec), 3, rec_fields};
static unsigned char cdata[32];

const GdlDataSym gdl_data_syms[] = {
    {0x11000, sizeof raw_a, GDL_DATA_RAW, 0, raw_a, "raw_a", NULL},
    {0x11040, 4, GDL_DATA_PTR, 1, &one_ptr, "one_ptr", NULL},
    {0x11050, 16, GDL_DATA_PTRARRAY, 4, four_ptrs, "four_ptrs", NULL},
    {0x11080, 48, GDL_DATA_STRUCT | GDL_DATA_FLAGGED, 3, recs, "recs", &rec_layout},
    {0x110C0, sizeof cdata, GDL_DATA_CDATA, 0, cdata, "cdata", NULL},
    {0x113C0, sizeof raw_tail, GDL_DATA_RAW, 0, raw_tail, "raw_tail", NULL},
};
const unsigned gdl_data_nsyms = sizeof gdl_data_syms / sizeof gdl_data_syms[0];
const char gdl_data_sha1[] = "0000000000000000000000000000000000000000";

typedef void (*gdl_datarun_put)(unsigned int xva, int kind, unsigned int xsize, void *host, unsigned int hsize);
typedef void (*gdl_datarun_fn)(gdl_datarun_put put);
static struct {
    long long wide;
    float f;
    char text[24];
} slots;
static void unit(gdl_datarun_put put)
{
    put(0x11100, 1, 4, &slots.wide, sizeof slots.wide);
    put(0x11104, 2, 2, &slots.wide, sizeof slots.wide);
    put(0x11108, 3, 4, &slots.f, sizeof slots.f);
    put(0x11110, 4, 20, slots.text, sizeof slots.text);
}
const gdl_datarun_fn gdl_datarun_units[] = {unit, NULL};
const int gdl_datarun_at_runtime = 1;

/* ---- what those files call ---- */

FILE *gdl_fopen(const char *p, const char *m) { return NULL; }
int gdl_glyphs_switch(void) { return 1; }
uint64_t gdl_ls_t0(void) { return 0; }
void gdl_ls_step(const char *what, uint64_t t0) {}
HANDLE WINAPI XCalculateSignatureBegin(DWORD f) { return (HANDLE)&rec_layout; }
DWORD WINAPI XCalculateSignatureUpdate(HANDLE h, const BYTE *p, ULONG n) { return 0; }
DWORD WINAPI XCalculateSignatureEnd(HANDLE h, PXCALCSIG_SIGNATURE s)
{
    memset(s, 0, sizeof *s);
    return 0;
}
/* As model_expand.c's, which needs the decomp's headers. */
void gdl_layout_expand(const GdlLayout *l, const void *src, void *dst)
{
    memset(dst, 0, l->hsize);
    for (unsigned i = 0; i < l->nfields; i++) {
        const GdlField *f = &l->fields[i];
        const unsigned char *p = (const unsigned char *)src + f->xoff;
        if (f->kind == GDL_FIELD_PTR)
            for (uint32_t k = 0; k < f->count; k++) {
                uint32_t w;
                memcpy(&w, p + 4 * k, 4);
                *(uintptr_t *)((char *)dst + f->hoff + sizeof(void *) * k) = w;
            }
        else
            memcpy((char *)dst + f->hoff, p, f->xsize);
    }
}
/* The game keeps the image for good; here it goes after each input, and is
 * exactly as big as asked for, so a write past it is seen. */
static void *big;
static size_t big_n;
void *gdl_big_alloc(size_t n)
{
    free(big);
    big_n = n;
    if (n > (256u << 20))
        abort(); /* no Xbox has that much memory */
    return big = calloc(1, n ? n : 1);
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    const char *path = di_raw(data, size);
    static int quiet;
    GdlXbe x;

    if (!quiet++ && !freopen("/dev/null", "w", stdout)) /* the fill's log */
        abort();
    if (gdl_xbe_open(&x, path) == 0) {
        for (uint32_t i = 0; i < x.nsec; i++) {
            const uint8_t *p = gdl_xbe_at(&x, x.sec[i].va, x.sec[i].rsize);
            if (p && x.sec[i].rsize)
                (void)*(volatile const uint8_t *)(p + x.sec[i].rsize - 1);
        }
        gdl_xbe_at(&x, 0xFFFFFFF0u, 0x20);
        gdl_xbe_at(&x, 0, 0xFFFFFFFFu);
        gdl_xbe_close(&x);
        setenv("GDL_XBE", path, 1);
        gdl_game_data_fill();
        gdl_game_data_ok();
    }
    return 0;
}

size_t fuzz_seed(unsigned i, uint8_t *d, size_t max)
{
    size_t n = 0x1400;
    uint8_t *s;

    if (i > 2 || max < n)
        return 0;
    memset(d, 0, n);
    memcpy(d, "XBEH", 4);
    di_w32(d + 0x104, BASE);
    di_w32(d + 0x108, 0x400);
    di_w32(d + 0x10C, IMAGE);
    di_w32(d + 0x114, 0x3C000000);
    di_w32(d + 0x11C, 2);
    di_w32(d + 0x120, BASE + 0x200);
    s = d + 0x200; /* .text, all of it in the file */
    di_w32(s + 4, 0x11000);
    di_w32(s + 8, 0x800);
    di_w32(s + 12, 0x400);
    di_w32(s + 16, 0x800);
    di_w32(s + 20, BASE + 0x300);
    s += 56; /* .data, with a zero tail */
    di_w32(s + 4, 0x12000);
    di_w32(s + 8, 0x1800);
    di_w32(s + 12, 0xC00);
    di_w32(s + 16, 0x800);
    di_w32(s + 20, BASE + 0x308);
    memcpy(d + 0x300, ".text\0\0\0.data", 14);
    s = d + 0x400; /* 0x11000 on */
    for (unsigned k = 0; k < 64; k += 4)
        di_w32(s + k, i == 1 ? 0x11000 + 0x40 * k : k * 0x01010101u);
    di_w32(s + 0x40, 0x12010);            /* one_ptr, to a string */
    di_w32(s + 0x50, 0x12010);            /* four_ptrs */
    di_w32(s + 0x54, 0x11084);            /* into recs */
    di_w32(s + 0x58, 0x11058);            /* into itself */
    di_w32(s + 0x5C, i == 2 ? 0 : 0x110E0); /* the end of cdata */
    for (unsigned k = 0; k < 3; k++) {
        di_w32(s + 0x80 + 16 * k + 4, 0x12010 + 8 * k);
        di_w32(s + 0x80 + 16 * k + 8, 0x11060);
    }
    memcpy(d + 0xC10, "Gold\0\0\0\0Kills\0\0\0Exp.", 20);
    return n;
}
