/* A small Xbox disc image for the targets that read the player's disc
 * (fuzz_xiso.c, fuzz_disccheck.c, fuzz_texdisc.c), all of it made up here.
 *
 * An input isn't the whole image: its first byte says where the partition
 * starts (and, for some targets, more), and the rest is the partition from
 * sector 32 on, so a few kilobytes hold a volume descriptor, folders and
 * files, and the fuzzer's changes land on them. */
#ifndef FILEFUZZ_DISCIMG_H
#define FILEFUZZ_DISCIMG_H

#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

#define DI_SECTOR 2048u
#define DI_FIRST 32u /* the input's first sector */

static const uint64_t di_bases[4] = {0, 0x18300000u, 0x0FD90000u, 0x02080000u};

static void di_w32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}

/* A folder's entry at off; left and right are offsets too (0 none). */
static void di_entry(uint8_t *t, unsigned off, unsigned left, unsigned right, uint32_t sector, uint32_t size, int dir,
                     const char *name)
{
    uint8_t *e = t + off;
    size_t n = strlen(name);
    e[0] = (uint8_t)(left / 4);
    e[1] = (uint8_t)(left / 4 >> 8);
    e[2] = (uint8_t)(right / 4);
    e[3] = (uint8_t)(right / 4 >> 8);
    di_w32(e + 4, sector);
    di_w32(e + 8, size);
    e[12] = dir ? 0x10 : 0x20;
    e[13] = (uint8_t)n;
    memcpy(e + 14, name, n);
}

/* An XBE's header: enough for the picker's check. */
static void di_xbe(uint8_t *h, uint32_t title, uint32_t region)
{
    memcpy(h, "XBEH", 4);
    di_w32(h + 0x104, 0x10000);
    di_w32(h + 0x118, 0x10178);
    di_w32(h + 0x178 + 8, title);
    di_w32(h + 0x178 + 0xA0, region);
}

/* Sectors 32 to 40: the volume descriptor, the root (default.xbe, an empty
 * file and LEVELS), LEVELS (A1), A1 (a model's two files), default.xbe,
 * the model's list of two textures, and their bits (2 sectors). */
static size_t di_image(uint8_t *d, size_t max)
{
    size_t n = 9 * DI_SECTOR;
    uint8_t *vd = d, *root = d + DI_SECTOR, *levels = d + 2 * DI_SECTOR, *a1 = d + 3 * DI_SECTOR,
            *xbe = d + 4 * DI_SECTOR, *objs = d + 5 * DI_SECTOR, *tex = d + 6 * DI_SECTOR;

    if (max < n)
        return 0;
    memset(d, 0, n);
    memcpy(vd, "MICROSOFT*XBOX*MEDIA", 20);
    di_w32(vd + 20, 33);
    di_w32(vd + 24, DI_SECTOR);
    memcpy(vd + 0x7EC, "MICROSOFT*XBOX*MEDIA", 20);
    memset(root, 0xFF, 3 * DI_SECTOR);
    di_entry(root, 0, 0, 28, 36, DI_SECTOR, 0, "default.xbe");
    di_entry(root, 28, 0, 48, 34, DI_SECTOR, 1, "LEVELS");
    di_entry(root, 48, 0, 0, 0, 0, 0, "none.txt");
    di_entry(levels, 0, 0, 0, 35, DI_SECTOR, 1, "A1");
    di_entry(a1, 0, 0, 28, 37, DI_SECTOR, 0, "OBJECTS.PS2");
    di_entry(a1, 28, 0, 0, 38, 2 * DI_SECTOR, 0, "TEXTURES.PS2");
    di_xbe(xbe, 0x4D57000Eu, 1);
    di_w32(objs + 0x48, 2);
    di_w32(objs + 0x58, 0xA0);
    objs[0xA0] = 0x30;                          /* 8-bit, 16-bit palette */
    objs[0xA0 + 0x16] = objs[0xA0 + 0x18] = 16; /* 16 x 16 */
    objs[0xE0] = 2;                             /* 32-bit */
    di_w32(objs + 0xE0 + 0x0C, 1024);
    objs[0xE0 + 0x16] = objs[0xE0 + 0x18] = 8;
    for (unsigned i = 0; i < 2 * DI_SECTOR; i++)
        tex[i] = (uint8_t)(i * 7);
    return n;
}

/* The image an input stands for, as a file: its path, through one memory
 * file for the whole run (sparse, so a partition 387 MB in costs nothing). */
static const char *di_file(unsigned where, const uint8_t *data, size_t size)
{
    static char path[64];
    static int fd = -1;
    uint64_t at = di_bases[where & 3] + (uint64_t)DI_FIRST * DI_SECTOR;

    if (fd < 0) {
        fd = memfd_create("discimg", 0);
        if (fd < 0)
            abort();
        snprintf(path, sizeof path, "/proc/self/fd/%d", fd);
    }
    if (ftruncate(fd, 0) != 0 || pwrite(fd, data, size, (off_t)at) != (ssize_t)size)
        abort();
    return path;
}

/* The input's bytes as they are, as a file. */
static const char *di_raw(const uint8_t *data, size_t size)
{
    static char path[64];
    static int fd = -1;

    if (fd < 0) {
        fd = memfd_create("discraw", 0);
        if (fd < 0)
            abort();
        snprintf(path, sizeof path, "/proc/self/fd/%d", fd);
    }
    if (ftruncate(fd, 0) != 0 || pwrite(fd, data, size, 0) != (ssize_t)size)
        abort();
    return path;
}
#endif
