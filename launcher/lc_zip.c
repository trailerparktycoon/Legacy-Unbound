/* The release's Windows zip (lc_zip.h). The whole zip has already been
 * checked against SHA256SUMS when this runs; these checks keep a release
 * made by hand, or by anything but tools/release.py, from writing anything
 * but the allow-listed files. */
#include "lc_zip.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_ZIP (512L * 1024 * 1024)
#define SEP_CHAR '/'
#ifdef _WIN32
#define PATH_SEP "\\"
#else
#define PATH_SEP "/"
#endif

static int bad(char *err, int errsz, const char *fmt, ...)
{
    va_list ap;

    va_start(ap, fmt);
    vsnprintf(err, (size_t)errsz, fmt, ap);
    va_end(ap);
    return -1;
}

static unsigned rd16(const unsigned char *p)
{
    return (unsigned)p[0] | (unsigned)p[1] << 8;
}

static unsigned long rd32(const unsigned char *p)
{
    return (unsigned long)p[0] | (unsigned long)p[1] << 8 | (unsigned long)p[2] << 16 | (unsigned long)p[3] << 24;
}

static unsigned long crc32_of(const unsigned char *p, unsigned long n)
{
    static unsigned long table[256];
    static int made;
    unsigned long c;
    unsigned long i;
    int k;

    if (!made) {
        for (i = 0; i < 256; i++) {
            c = i;
            for (k = 0; k < 8; k++)
                c = c & 1 ? 0xEDB88320UL ^ (c >> 1) : c >> 1;
            table[i] = c;
        }
        made = 1;
    }
    c = 0xFFFFFFFFUL;
    for (i = 0; i < n; i++)
        c = table[(c ^ p[i]) & 0xFF] ^ (c >> 8);
    return (c ^ 0xFFFFFFFFUL) & 0xFFFFFFFFUL;
}

static unsigned char *slurp(const char *path, unsigned long *n)
{
    FILE *f = fopen(path, "rb");
    unsigned char *buf;
    long size;

    if (!f)
        return NULL;
    if (fseek(f, 0, SEEK_END) != 0 || (size = ftell(f)) < 0 || size > MAX_ZIP || fseek(f, 0, SEEK_SET) != 0) {
        fclose(f);
        return NULL;
    }
    buf = (unsigned char *)malloc(size ? (size_t)size : 1);
    if (buf && fread(buf, 1, (size_t)size, f) != (size_t)size) {
        free(buf);
        buf = NULL;
    }
    fclose(f);
    *n = (unsigned long)size;
    return buf;
}

/* name is "<top>/" (-2), "<top>/<allowed[i]>" (i), or anything else (-1). */
static int classify(const char *name, size_t len, const char *top, const char *const allowed[])
{
    size_t t = strlen(top);
    int i;

    if (len <= t || memcmp(name, top, t) != 0 || name[t] != SEP_CHAR)
        return -1;
    if (len == t + 1)
        return -2;
    for (i = 0; allowed[i]; i++)
        if (strlen(allowed[i]) == len - t - 1 && !memcmp(name + t + 1, allowed[i], len - t - 1))
            return i;
    return -1;
}

int lc_zip_unpack(const char *zip, const char *top, const char *const allowed[], int present[], const char *dir,
                  char *err, int errsz)
{
    unsigned char *z;
    unsigned long n, eocd, cd, cd_size, pos, i, count;
    int k, rc = -1;
    char shown[200];

    for (k = 0; allowed[k]; k++)
        present[k] = 0;
    z = slurp(zip, &n);
    if (!z)
        return bad(err, errsz, "couldn't read %s", zip);
    /* The end of central directory record: the last one, comment and all. */
    if (n < 22) {
        bad(err, errsz, "the update isn't a zip");
        goto out;
    }
    for (eocd = n - 22;; eocd--) {
        if (rd32(z + eocd) == 0x06054b50UL && eocd + 22 + rd16(z + eocd + 20) == n)
            break;
        if (eocd == 0 || n - eocd > 22 + 65535) {
            bad(err, errsz, "the update isn't a zip");
            goto out;
        }
    }
    count = rd16(z + eocd + 10);
    cd_size = rd32(z + eocd + 12);
    cd = rd32(z + eocd + 16);
    if (rd16(z + eocd + 4) || rd16(z + eocd + 6) || rd16(z + eocd + 8) != count || cd > eocd ||
        cd_size > eocd - cd || count == 0xFFFF) {
        bad(err, errsz, "the update's zip is split, zip64 or damaged");
        goto out;
    }
    for (pos = cd, i = 0; i < count; i++) {
        unsigned long crc, csize, usize, lho, data, nl, xl, cl, mode;
        unsigned flags, method;
        const char *name;
        int which;

        if (pos + 46 > cd + cd_size || rd32(z + pos) != 0x02014b50UL) {
            bad(err, errsz, "the update's zip is damaged (central directory)");
            goto out;
        }
        flags = rd16(z + pos + 8);
        method = rd16(z + pos + 10);
        crc = rd32(z + pos + 16);
        csize = rd32(z + pos + 20);
        usize = rd32(z + pos + 24);
        nl = rd16(z + pos + 28);
        xl = rd16(z + pos + 30);
        cl = rd16(z + pos + 32);
        mode = rd32(z + pos + 38) >> 16;
        lho = rd32(z + pos + 42);
        name = (const char *)z + pos + 46;
        if (pos + 46 + nl + xl + cl > cd + cd_size) {
            bad(err, errsz, "the update's zip is damaged (central directory)");
            goto out;
        }
        snprintf(shown, sizeof shown, "%.*s", (int)(nl < 150 ? nl : 150), name);
        which = classify(name, nl, top, allowed);
        if (which == -1) {
            bad(err, errsz, "the update holds \"%s\", which isn't a file the launcher installs", shown);
            goto out;
        }
        if (flags & 1) {
            bad(err, errsz, "the update's \"%s\" is encrypted", shown);
            goto out;
        }
        if (method != 0 || csize != usize) {
            bad(err, errsz, "the update's \"%s\" is compressed; the release's zip stores its files", shown);
            goto out;
        }
        if ((mode & 0170000) == 0120000) {
            bad(err, errsz, "the update's \"%s\" is a link", shown);
            goto out;
        }
        if (lho + 30 > cd || rd32(z + lho) != 0x04034b50UL || rd16(z + lho + 26) != nl ||
            memcmp(z + lho + 30, name, nl) != 0) {
            bad(err, errsz, "the update's \"%s\" doesn't match its local header", shown);
            goto out;
        }
        data = lho + 30 + rd16(z + lho + 26) + rd16(z + lho + 28);
        if (data > cd || usize > cd - data) {
            bad(err, errsz, "the update's \"%s\" runs past the end of the zip", shown);
            goto out;
        }
        if (crc32_of(z + data, usize) != crc) {
            bad(err, errsz, "the update's \"%s\" fails its CRC", shown);
            goto out;
        }
        if (which == -2) {
            if (usize) {
                bad(err, errsz, "the update's folder entry \"%s\" has data", shown);
                goto out;
            }
        } else {
            char path[1400];
            FILE *f;

            if (present[which]) {
                bad(err, errsz, "the update holds \"%s\" twice", shown);
                goto out;
            }
            snprintf(path, sizeof path, "%s" PATH_SEP "%s", dir, allowed[which]);
            f = fopen(path, "wb");
            if (f) {
                int ok = fwrite(z + data, 1, usize, f) == usize;
                if (fclose(f) != 0)
                    ok = 0;
                if (!ok)
                    f = NULL;
            }
            if (!f) {
                bad(err, errsz, "couldn't write %s", path);
                goto out;
            }
            present[which] = 1;
        }
        pos += 46 + nl + xl + cl;
    }
    rc = 0;
out:
    free(z);
    return rc;
}
