/* HD texture packs (src/texpack/texpack.c, docs/hd-textures.md): a pack from
 * these bytes, opened as the game and the launcher open it, then every
 * texture it says it has read and walked level by level as the renderer's
 * upload does (hd_upload in gl_d3d.c), each level's bytes touched.
 *
 * SOURCES: src/texpack/texpack.c
 */
#include "filefuzz.h"
#include "gdl_texpack.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *input(const uint8_t *data, size_t size)
{
    static char path[1024];
    const char *t = getenv("TMPDIR");
    FILE *f;

    snprintf(path, sizeof path, "%s/fuzz.gtp", t && *t ? t : "/tmp");
    if (!(f = fopen(path, "wb")) || fwrite(data, 1, size, f) != size || fclose(f) != 0)
        abort();
    return path;
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    static volatile uint32_t sum;
    const char *path = input(data, size);
    GdlTexPackHeader h;
    uint64_t bytes = 0;
    int info = gdl_texpack_info(path, &h, &bytes);
    GdlTexPack *p = gdl_texpack_open(path);
    uint32_t i, n;

    if (!p)
        return 0;
    if (info != 0 || bytes != size)
        abort(); /* the launcher would call a pack the game takes missing */
    n = gdl_texpack_header(p)->count;
    if (n == 0 || n + gdl_texpack_left_out(p) != h.count || n > size / sizeof(GdlTexPackEntry))
        abort();
    if (gdl_texpack_entry_at(p, n))
        abort();
    for (i = 0; i < n && i < 64; i++) {
        const GdlTexPackEntry *e = gdl_texpack_entry_at(p, i);
        const GdlTexPackEntry *found = gdl_texpack_find(p, e->key);
        uint8_t *b;
        size_t at = 0, k;
        int w = e->width, hh = e->height, l;

        if (found && found->key != e->key)
            abort();
        if (e->size > size)
            abort(); /* more than the file holds */
        b = (uint8_t *)malloc(e->size ? e->size : 1);
        if (!b || gdl_texpack_read(p, e, b) != 0)
            abort(); /* checked at open: it must read */
        for (l = 0; l < e->levels; l++) {
            uint32_t sz = gdl_texpack_level_size(e->format, w, hh);
            for (k = 0; k < sz; k += 512)
                sum += b[at + k];
            if (sz)
                sum += b[at + sz - 1];
            at += sz;
            w = w > 1 ? w / 2 : 1;
            hh = hh > 1 ? hh / 2 : 1;
        }
        if (at != e->size)
            abort();
        free(b);
    }
    gdl_texpack_close(p);
    return 0;
}

static size_t add(uint8_t *out, size_t at, GdlTexPackEntry *e, uint64_t key, int w, int h, int format, int levels)
{
    uint32_t size = 0;
    int l;

    memset(e, 0, sizeof *e);
    e->key = key;
    e->width = (uint16_t)w;
    e->height = (uint16_t)h;
    e->levels = (uint8_t)levels;
    e->format = (uint8_t)format;
    e->offset = at;
    for (l = 0; l < levels; l++) {
        size += gdl_texpack_level_size(format, w, h);
        w = w > 1 ? w / 2 : 1;
        h = h > 1 ? h / 2 : 1;
    }
    e->size = size;
    memset(out + at, (int)key, size);
    return at + size;
}

size_t fuzz_seed(unsigned i, uint8_t *out, size_t max)
{
    GdlTexPackHeader h;
    GdlTexPackEntry e[5];
    size_t at = sizeof h;
    int n = 0;

    if (i > 2 || max < 65536)
        return 0;
    if (i != 1) {
        at = add(out, at, &e[n++], 0x11, 16, 16, GDL_TEXPACK_BC7, 5);
        at = add(out, at, &e[n++], 0x22, 8, 4, GDL_TEXPACK_BC7, 4);
    }
    if (i != 0) {
        at = add(out, at, &e[n++], 0x33, 5, 3, GDL_TEXPACK_RGBA8, 3);
        at = add(out, at, &e[n++], 0x44, 1, 1, GDL_TEXPACK_RGBA8, 1);
        at = add(out, at, &e[n++], 0x55, 32, 2, GDL_TEXPACK_RGBA8, 6);
    }
    memset(&h, 0, sizeof h);
    memcpy(h.magic, GDL_TEXPACK_MAGIC, 8);
    h.version = GDL_TEXPACK_VERSION;
    h.count = (uint32_t)n;
    h.scale = i == 1 ? 2 : 4;
    h.index_offset = at;
    memcpy(out, &h, sizeof h);
    memcpy(out + at, e, (size_t)n * sizeof e[0]);
    return at + (size_t)n * sizeof e[0];
}
