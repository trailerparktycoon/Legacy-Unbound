/* The Windows update's zip (launcher/lc_zip.c, docs/updater.md): these bytes
 * as the downloaded zip, unpacked with an allow-list as the launcher does.
 * CRCs are put right first, so a mutated zip gets as far as its files.
 * Whatever it says, nothing but the allowed names may appear, in the folder
 * it is unpacked into.
 *
 * SOURCES: launcher/lc_zip.c
 * FLAGS: -Ilauncher
 */
#include "filefuzz.h"
#include "lc_zip.h"

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define TOP "legacy-unbound"
static const char *const allowed[] = {"gdl.exe", "SDL2.dll", "README.txt", NULL};

static uint32_t crc32_of(const uint8_t *p, size_t n)
{
    uint32_t c = 0xFFFFFFFFu;
    int k;

    while (n--) {
        c ^= *p++;
        for (k = 0; k < 8; k++)
            c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1;
    }
    return ~c;
}

static uint32_t rd32(const uint8_t *p)
{
    return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static void wr32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}

/* Each central entry's CRC (and its local header's) made its data's. */
static void fix_crcs(uint8_t *z, size_t n)
{
    size_t i;

    for (i = 0; i + 46 <= n; i++) {
        uint64_t lho, data, size;
        uint32_t c;
        if (rd32(z + i) != 0x02014b50u)
            continue;
        lho = rd32(z + i + 42);
        size = rd32(z + i + 24);
        if (lho + 30 > n || rd32(z + lho) != 0x04034b50u)
            continue;
        data = lho + 30 + (z[lho + 26] | z[lho + 27] << 8) + (z[lho + 28] | z[lho + 29] << 8);
        if (data + size > n)
            continue;
        c = crc32_of(z + data, (size_t)size);
        wr32(z + i + 16, c);
        wr32(z + lho + 14, c);
    }
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    static char base[900], zip[1024], dir[1024];
    int present[3], i, r;
    char err[512] = "";
    uint8_t *z = (uint8_t *)malloc(size ? size : 1);
    struct dirent *d;
    DIR *dd;
    FILE *f;

    if (!z)
        return 0;
    if (!base[0]) {
        const char *t = getenv("TMPDIR");
        snprintf(base, sizeof base, "%s/lczip", t && *t ? t : "/tmp");
        snprintf(zip, sizeof zip, "%s/u.zip", base);
        snprintf(dir, sizeof dir, "%s/in", base);
        mkdir(base, 0755);
        mkdir(dir, 0755);
    }
    memcpy(z, data, size);
    fix_crcs(z, size);
    if (!(f = fopen(zip, "wb")) || fwrite(z, 1, size, f) != size || fclose(f) != 0)
        abort();
    free(z);
    memset(present, 0, sizeof present);
    r = lc_zip_unpack(zip, TOP, allowed, present, dir, err, (int)sizeof err);
    if (r != 0 && !err[0])
        abort(); /* refused without saying why */
    if (!(dd = opendir(dir)))
        abort();
    while ((d = readdir(dd)) != NULL) {
        char p[1400];
        struct stat st;
        if (!strcmp(d->d_name, ".") || !strcmp(d->d_name, ".."))
            continue;
        for (i = 0; allowed[i] && strcmp(allowed[i], d->d_name); i++)
            ;
        snprintf(p, sizeof p, "%s/%s", dir, d->d_name);
        if (!allowed[i] || lstat(p, &st) != 0 || !S_ISREG(st.st_mode) || (size_t)st.st_size > size)
            abort(); /* not one of ours, or bigger than the zip */
        unlink(p);
    }
    closedir(dd);
    if (!(dd = opendir(base)))
        abort();
    for (i = 0; (d = readdir(dd)) != NULL;)
        i++;
    closedir(dd);
    if (i != 4)
        abort(); /* something beside the folder: ".", "..", in, u.zip */
    return 0;
}

static size_t put(uint8_t *out, size_t at, const void *p, size_t n)
{
    memcpy(out + at, p, n);
    return at + n;
}

static void head(uint8_t *h, uint32_t sig, int central, const char *name, uint32_t crc, uint32_t size, uint32_t lho)
{
    memset(h, 0, 46);
    wr32(h, sig);
    if (central) {
        h[4] = 20;
        h[6] = 20;
        wr32(h + 16, crc);
        wr32(h + 20, size);
        wr32(h + 24, size);
        h[28] = (uint8_t)strlen(name);
        wr32(h + 42, lho);
    } else {
        h[4] = 20;
        wr32(h + 14, crc);
        wr32(h + 18, size);
        wr32(h + 22, size);
        h[26] = (uint8_t)strlen(name);
    }
}

size_t fuzz_seed(unsigned i, uint8_t *out, size_t max)
{
    static const char *const names[] = {TOP "/", TOP "/gdl.exe", TOP "/SDL2.dll", TOP "/README.txt"};
    static const char *const text[] = {"", "MZ the game", "MZ a library, a little longer than the game", "Read me.\n"};
    uint32_t lho[4];
    uint8_t h[46];
    size_t at = 0, cd;
    int k, n = i == 0 ? 4 : i == 1 ? 2 : 1;

    if (i > 2 || max < 4096)
        return 0;
    for (k = 0; k < n; k++) {
        uint32_t size = (uint32_t)strlen(text[k]);
        lho[k] = (uint32_t)at;
        head(h, 0x04034b50u, 0, names[k], crc32_of((const uint8_t *)text[k], size), size, 0);
        at = put(out, at, h, 30);
        at = put(out, at, names[k], strlen(names[k]));
        at = put(out, at, text[k], size);
    }
    cd = at;
    for (k = 0; k < n; k++) {
        uint32_t size = (uint32_t)strlen(text[k]);
        head(h, 0x02014b50u, 1, names[k], crc32_of((const uint8_t *)text[k], size), size, lho[k]);
        at = put(out, at, h, 46);
        at = put(out, at, names[k], strlen(names[k]));
    }
    memset(h, 0, 22);
    wr32(h, 0x06054b50u);
    h[8] = h[10] = (uint8_t)n;
    wr32(h + 12, (uint32_t)(at - cd));
    wr32(h + 16, (uint32_t)cd);
    return put(out, at, h, 22);
}
