/* HD texture packs: keys and reading (include/gdl_texpack.h). */
#include "gdl_texpack.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct GdlTexPack {
    FILE *f;
    GdlTexPackHeader h;
    GdlTexPackEntry *e;
};

static int seek64(FILE *f, uint64_t off)
{
#ifdef _WIN32
    return _fseeki64(f, (long long)off, SEEK_SET);
#else
    return fseeko(f, (off_t)off, SEEK_SET);
#endif
}

uint64_t gdl_texpack_fnv(uint64_t h, const void *data, size_t n)
{
    const unsigned char *p = (const unsigned char *)data;
    size_t i;

    for (i = 0; i < n; i++) {
        h ^= p[i];
        h *= 0x100000001B3ull;
    }
    return h;
}

uint64_t gdl_texpack_key(const void *rgba, int w, int h)
{
    unsigned char dim[8];
    uint64_t k;

    dim[0] = (unsigned char)w; dim[1] = (unsigned char)(w >> 8);
    dim[2] = (unsigned char)(w >> 16); dim[3] = (unsigned char)(w >> 24);
    dim[4] = (unsigned char)h; dim[5] = (unsigned char)(h >> 8);
    dim[6] = (unsigned char)(h >> 16); dim[7] = (unsigned char)(h >> 24);
    k = gdl_texpack_fnv(GDL_TEXPACK_FNV_INIT, dim, sizeof dim);
    return gdl_texpack_fnv(k, rgba, (size_t)w * (size_t)h * 4);
}

uint32_t gdl_texpack_level_size(int format, int w, int h)
{
    if (format == GDL_TEXPACK_BC7)
        return (uint32_t)(((w + 3) / 4) * ((h + 3) / 4) * 16);
    return (uint32_t)(w * h * 4);
}

int gdl_texpack_level_count(int w, int h)
{
    int n = 1;

    while (w > 1 || h > 1) {
        w = w > 1 ? w / 2 : 1;
        h = h > 1 ? h / 2 : 1;
        n++;
    }
    return n;
}

GdlTexPack *gdl_texpack_open(const char *path)
{
    GdlTexPack *p;
    FILE *f = fopen(path, "rb");

    if (!f)
        return NULL;
    p = (GdlTexPack *)calloc(1, sizeof(*p));
    if (!p) {
        fclose(f);
        return NULL;
    }
    p->f = f;
    /* Unbuffered: each texture is one seek and one read of exactly its
     * bytes. Through newlib's 1 KB buffer a 70 KB texture was some 70 SD
     * card reads on the Switch (docs/load-speed.md). */
    setvbuf(f, NULL, _IONBF, 0);
    if (fread(&p->h, sizeof p->h, 1, f) != 1 || memcmp(p->h.magic, GDL_TEXPACK_MAGIC, 8) != 0 ||
        p->h.version != GDL_TEXPACK_VERSION || p->h.count == 0 || p->h.count > (1u << 24))
        goto fail;
    p->e = (GdlTexPackEntry *)malloc((size_t)p->h.count * sizeof(GdlTexPackEntry));
    if (!p->e || seek64(f, p->h.index_offset) != 0 ||
        fread(p->e, sizeof(GdlTexPackEntry), p->h.count, f) != p->h.count)
        goto fail;
    return p;
fail:
    gdl_texpack_close(p);
    return NULL;
}

void gdl_texpack_close(GdlTexPack *p)
{
    if (!p)
        return;
    if (p->f)
        fclose(p->f);
    free(p->e);
    free(p);
}

const GdlTexPackHeader *gdl_texpack_header(const GdlTexPack *p)
{
    return &p->h;
}

const GdlTexPackEntry *gdl_texpack_find(const GdlTexPack *p, uint64_t key)
{
    size_t lo = 0, hi = p->h.count;

    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2;
        if (p->e[mid].key < key)
            lo = mid + 1;
        else
            hi = mid;
    }
    return lo < p->h.count && p->e[lo].key == key ? &p->e[lo] : NULL;
}

const GdlTexPackEntry *gdl_texpack_entry_at(const GdlTexPack *p, uint32_t i)
{
    return i < p->h.count ? &p->e[i] : NULL;
}

int gdl_texpack_read(GdlTexPack *p, const GdlTexPackEntry *e, void *buf)
{
    if (seek64(p->f, e->offset) != 0)
        return -1;
    return fread(buf, 1, e->size, p->f) == e->size ? 0 : -1;
}
