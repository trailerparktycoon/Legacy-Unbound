/* The player's default.xbe at run time (include/gdl_xbe.h). The layout is
 * the public XBE format: base at 0x104, header size 0x108, image size
 * 0x10C, time stamp 0x114, section count 0x11C, section headers 0x120,
 * each 56 bytes (flags, address, size, raw offset, raw size, name). */
#include "gdl_xbe.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

FILE *gdl_fopen(const char *xbox_path, const char *mode);

/* The most an XBE's file or its image can be: a development console's
 * memory. The game's are a few megabytes. */
#define XBE_MAX (128u << 20)

static uint32_t rd32(const uint8_t *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

int gdl_xbe_open(GdlXbe *x, const char *path)
{
    FILE *f = path && *path ? fopen(path, "rb") : NULL;
    long n;
    uint32_t sh, i;
    memset(x, 0, sizeof *x);
    if (!f) {
        path = "D:\\default.xbe";
        f = gdl_fopen(path, "rb");
    }
    if (!f)
        return -1;
    snprintf(x->path, sizeof x->path, "%s", path);
    fseek(f, 0, SEEK_END);
    n = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (n < 0x178 || n > (long)XBE_MAX || !(x->file = malloc((size_t)n)) ||
        fread(x->file, 1, (size_t)n, f) != (size_t)n || memcmp(x->file, "XBEH", 4) != 0) {
        fclose(f);
        gdl_xbe_close(x);
        return -2;
    }
    fclose(f);
    x->size = (size_t)n;
    x->base = rd32(x->file + 0x104);
    x->headers = rd32(x->file + 0x108);
    x->image = rd32(x->file + 0x10C);
    x->time = rd32(x->file + 0x114);
    x->nsec = rd32(x->file + 0x11C);
    sh = rd32(x->file + 0x120) - x->base;
    /* The headers load at the base, so they fit the image too. */
    if (x->headers > x->size || x->headers > x->image || (uint64_t)x->base + x->image > XBE_MAX ||
        x->nsec > GDL_XBE_MAX_SECTIONS || sh > x->size || sh + 56u * x->nsec > x->size) {
        gdl_xbe_close(x);
        return -2;
    }
    for (i = 0; i < x->nsec; i++) {
        const uint8_t *s = x->file + sh + 56u * i;
        GdlXbeSection *d = &x->sec[i];
        uint32_t name = rd32(s + 20) - x->base;
        size_t k;
        d->va = rd32(s + 4);
        d->vsize = rd32(s + 8);
        d->raw = rd32(s + 12);
        d->rsize = rd32(s + 16);
        if ((uint64_t)d->raw + d->rsize > x->size || d->va < x->base ||
            (uint64_t)d->va + (d->rsize > d->vsize ? d->rsize : d->vsize) > (uint64_t)x->base + x->image) {
            gdl_xbe_close(x);
            return -2;
        }
        for (k = 0; name < x->size && k + 1 < sizeof d->name && k < x->size - name && x->file[name + k]; k++)
            d->name[k] = (char)x->file[name + k];
    }
    return 0;
}

int gdl_xbe_is(const GdlXbe *x, uint32_t time, uint32_t image)
{
    return x->file && x->time == time && x->image == image;
}

const uint8_t *gdl_xbe_at(const GdlXbe *x, uint32_t va, uint32_t n)
{
    uint32_t i;
    if (!x->file)
        return NULL;
    if (va >= x->base && (uint64_t)va + n <= (uint64_t)x->base + x->headers)
        return x->file + (va - x->base);
    for (i = 0; i < x->nsec; i++) {
        const GdlXbeSection *s = &x->sec[i];
        if (va >= s->va && (uint64_t)va + n <= (uint64_t)s->va + s->rsize)
            return x->file + s->raw + (va - s->va);
    }
    return NULL;
}

void gdl_xbe_load_into(const GdlXbe *x, uint8_t *dst)
{
    uint32_t i;
    memcpy(dst + x->base, x->file, x->headers);
    for (i = 0; i < x->nsec; i++)
        memcpy(dst + x->sec[i].va, x->file + x->sec[i].raw, x->sec[i].rsize);
}

void gdl_xbe_close(GdlXbe *x)
{
    free(x->file);
    x->file = NULL;
}
