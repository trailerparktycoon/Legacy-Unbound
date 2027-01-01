/* HD texture packs: keys and reading (include/gdl_texpack.h). */
#include "gdl_texpack.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct GdlTexPack {
    FILE *f;
    GdlTexPackHeader h; /* its count: the entries that can be used */
    GdlTexPackEntry *e;
    uint32_t bad;       /* entries left out */
};

static int seek64(FILE *f, uint64_t off)
{
#ifdef _WIN32
    return _fseeki64(f, (long long)off, SEEK_SET);
#else
    return fseeko(f, (off_t)off, SEEK_SET);
#endif
}

static uint64_t size_of(FILE *f)
{
    long long n;

#ifdef _WIN32
    n = _fseeki64(f, 0, SEEK_END) == 0 ? _ftelli64(f) : 0;
#else
    n = fseeko(f, 0, SEEK_END) == 0 ? (long long)ftello(f) : 0;
#endif
    return n > 0 ? (uint64_t)n : 0;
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
        return ((uint32_t)w + 3) / 4 * (((uint32_t)h + 3) / 4) * 16;
    return (uint32_t)w * (uint32_t)h * 4;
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

/* Whether e is a texture that can be read and drawn: a format this version
 * knows, a size and levels that go together (at most GDL_TEXPACK_MAX_SIZE,
 * so no size here passes 32 bits), and exactly those levels' bytes, all of
 * them between the header and the index. */
static int entry_ok(const GdlTexPackEntry *e, uint64_t index_offset)
{
    uint64_t size = 0;
    int w = e->width, h = e->height, l;

    if ((e->format != GDL_TEXPACK_BC7 && e->format != GDL_TEXPACK_RGBA8) || w < 1 || h < 1 ||
        w > GDL_TEXPACK_MAX_SIZE || h > GDL_TEXPACK_MAX_SIZE || e->levels < 1 ||
        e->levels > gdl_texpack_level_count(w, h))
        return 0;
    for (l = 0; l < e->levels; l++) {
        size += gdl_texpack_level_size(e->format, w, h);
        w = w > 1 ? w / 2 : 1;
        h = h > 1 ? h / 2 : 1;
    }
    return size == e->size && e->offset >= sizeof(GdlTexPackHeader) && e->offset <= index_offset &&
           size <= index_offset - e->offset;
}

/* Reads f's header; 0 if it is a pack's and its index is all there. The
 * index is the file's end, so a pack cut short has none, and it never takes
 * more memory than the file really holds. */
static int read_header(FILE *f, GdlTexPackHeader *h, uint64_t *size)
{
    *size = size_of(f);
    return seek64(f, 0) == 0 && fread(h, sizeof *h, 1, f) == 1 && memcmp(h->magic, GDL_TEXPACK_MAGIC, 8) == 0 &&
                   h->version == GDL_TEXPACK_VERSION && h->count > 0 && h->count <= (1u << 24) &&
                   h->index_offset >= sizeof *h && h->index_offset <= *size &&
                   (uint64_t)h->count * sizeof(GdlTexPackEntry) <= *size - h->index_offset
               ? 0
               : -1;
}

int gdl_texpack_info(const char *path, GdlTexPackHeader *h, uint64_t *bytes)
{
    FILE *f = fopen(path, "rb");
    int r = f ? read_header(f, h, bytes) : -1;

    if (f)
        fclose(f);
    return r;
}

GdlTexPack *gdl_texpack_open(const char *path)
{
    GdlTexPack *p;
    uint64_t size;
    uint32_t i, n = 0;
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
    if (read_header(f, &p->h, &size) != 0)
        goto fail;
    p->e = (GdlTexPackEntry *)malloc((size_t)p->h.count * sizeof(GdlTexPackEntry));
    if (!p->e || seek64(f, p->h.index_offset) != 0 ||
        fread(p->e, sizeof(GdlTexPackEntry), p->h.count, f) != p->h.count)
        goto fail;
    /* A bad entry is left out, as if the pack didn't have the texture. */
    for (i = 0; i < p->h.count; i++)
        if (entry_ok(&p->e[i], p->h.index_offset))
            p->e[n++] = p->e[i];
    p->bad = p->h.count - n;
    p->h.count = n;
    if (!n)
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

uint32_t gdl_texpack_left_out(const GdlTexPack *p)
{
    return p->bad;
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
