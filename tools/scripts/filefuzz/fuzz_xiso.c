/* filefuzz target: the disc image reader (xiso.c): open, look a path up,
 * list every folder, read from each file, and whether the image is whole.
 * discimg.h has the input's shape.
 *
 * SOURCES: src/platform/xdk/xapi/xiso.c
 * FLAGS: -Isrc/platform/xdk/xapi
 */
#include "discimg.h"
#include "filefuzz.h"
#include "xapi_internal.h"

int gdl_host_seek(FILE *f, int64_t pos)
{
    return fseeko(f, (off_t)pos, SEEK_SET);
}

typedef struct {
    GdlXiso *iso;
    int left, depth;
} Look;

static int visit(const char *name, const GdlXisoEntry *e, void *ctx)
{
    Look *l = (Look *)ctx;
    uint8_t buf[64];
    size_t n = e->size < sizeof buf ? e->size : sizeof buf;

    if (strlen(name) > 255)
        abort();
    if (--l->left < 0)
        return 1;
    if (e->attributes & GDL_XISO_ATTR_DIRECTORY) {
        if (l->depth < 4) {
            l->depth++;
            gdl_xiso_list(l->iso, e, visit, l);
            l->depth--;
        }
        return 0;
    }
    gdl_xiso_read(l->iso, e, 0, buf, n);
    gdl_xiso_read(l->iso, e, e->size - n, buf, n);
    return 0;
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    static const char *const paths[] = {"default.xbe", "LEVELS\\A1\\objects.ps2", "levels/a1/TEXTURES.PS2", "none.txt",
                                        "a\\b\\c",     "\\\\",                    "zzzz"};
    GdlXisoEntry e;
    GdlXiso iso;

    if (size < 1)
        return 0;
    if (gdl_xiso_open(&iso, di_file(data[0], data + 1, size - 1)) != 0) {
        gdl_xiso_close(&iso);
        return 0;
    }
    for (size_t i = 0; i < sizeof paths / sizeof paths[0]; i++)
        gdl_xiso_lookup(&iso, paths[i], &e);
    if (gdl_xiso_lookup(&iso, "", &e) == 0) {
        Look l = {&iso, 2000, 0};
        gdl_xiso_list(&iso, &e, visit, &l);
    }
    gdl_xiso_whole(&iso);
    gdl_xiso_close(&iso);
    return 0;
}

size_t fuzz_seed(unsigned i, uint8_t *out, size_t max)
{
    size_t n;

    if (i > 5 || !(n = di_image(out + 1, max - 1)))
        return 0;
    out[0] = (uint8_t)(i & 3);
    if (i == 4)
        n -= 3 * DI_SECTOR; /* cut short */
    if (i == 5)             /* a folder that holds itself */
        di_w32(out + 1 + 2 * DI_SECTOR + 4, 34);
    return n + 1;
}
