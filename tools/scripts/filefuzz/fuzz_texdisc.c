/* filefuzz target: the HD textures' reading of the disc (texpack_disc.c):
 * the walk over an image (discimg.h), or one model's two files, which the
 * input is with its second and third bytes saying where it is split.
 *
 * SOURCES: src/texpack/texpack_disc.c src/texpack/texpack.c src/platform/xdk/xapi/xiso.c
 * FLAGS: -Isrc/texpack -Isrc/platform/xdk/xapi -I/usr/include/SDL2 -D_GNU_SOURCE
 * LIBS: -lSDL2 -lm
 */
#include "discimg.h"
#include "filefuzz.h"

#include "texpack_disc.h"

int gdl_host_seek(FILE *f, int64_t pos)
{
    return fseeko(f, (off_t)pos, SEEK_SET);
}

static int got(void *u, uint64_t key, int w, int h, const unsigned char *rgba, const char *dir)
{
    int *left = (int *)u;

    if (w < 1 || h < 1 || w > 4096 || h > 4096 || !dir)
        abort();
    /* Each of its bytes is there. */
    (void)*(volatile const unsigned char *)rgba;
    (void)*(volatile const unsigned char *)(rgba + (size_t)w * (size_t)h * 4 - 1);
    return --*left <= 0;
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    int left = 64;

    if (size < 3)
        return 0;
    if (data[0] & 4) {
        size_t n = size - 3, k = (size_t)(data[1] | data[2] << 8);
        unsigned char *objs, *tex;
        if (k > n)
            k = n;
        objs = malloc(k + 1); /* on their own, so a read past either is seen */
        tex = malloc(n - k + 1);
        if (!objs || !tex)
            abort();
        objs = realloc(objs, k ? k : 1);
        tex = realloc(tex, n - k ? n - k : 1);
        memcpy(objs, data + 3, k);
        memcpy(tex, data + 3 + k, n - k);
        tp_disc_model(objs, k, tex, n - k, got, &left, "");
        free(objs);
        free(tex);
        return 0;
    }
    tp_disc_walk(di_file(data[0], data + 1, size - 1), got, &left);
    left = 64;
    tp_disc_folder(di_file(data[0], data + 1, size - 1), "LEVELS/A1", got, &left);
    return 0;
}

size_t fuzz_seed(unsigned i, uint8_t *out, size_t max)
{
    uint8_t *t;
    size_t n;

    if (i > 7 || !(n = di_image(out + 1, max - 3)))
        return 0;
    if (i < 3) {
        out[0] = (uint8_t)i;
        if (i == 1) /* a folder that holds itself */
            di_entry(out + 1 + 2 * DI_SECTOR, 0, 0, 20, 34, DI_SECTOR, 1, "A1");
        return n + 1;
    }
    /* The model alone, its textures in each format in turn. */
    memmove(out + 3, out + 1 + 5 * DI_SECTOR, 3 * DI_SECTOR);
    out[0] = 4;
    out[1] = (uint8_t)DI_SECTOR;
    out[2] = (uint8_t)(DI_SECTOR >> 8);
    t = out + 3 + 0xA0;
    t[0] = (uint8_t[]){0x10, 0x20, 0x40, 0x80, 0x90}[i - 3];
    t[0x40] = (uint8_t[]){0, 1, 2, 3, 4}[i - 3];
    return 3 + 3 * DI_SECTOR;
}
