/* The HD textures' walk of the player's disc (texpack_disc.h), from an image
 * and from a folder made up here: a model's textures are found, and a disc
 * that is damaged ends the walk instead of keeping it. argv[1] is a folder
 * for the files. */
#include "gdl_texpack.h"
#include "texpack_disc.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <direct.h>
#define make_dir(p) _mkdir(p)
#else
#include <sys/stat.h>
#include <unistd.h>
#define make_dir(p) mkdir(p, 0777)
#endif

#define SECTOR 2048u
#define SECTORS 42u

static unsigned char d[SECTORS * SECTOR];
static unsigned char *root = d + 33 * SECTOR, *levels = d + 34 * SECTOR, *a1 = d + 35 * SECTOR,
                     *objs = d + 36 * SECTOR, *tex = d + 37 * SECTOR;
static int failures, calls;

/* xiso.c's one call into the game's host layer. */
int gdl_host_seek(FILE *f, int64_t pos)
{
#ifdef _MSC_VER
    return _fseeki64(f, pos, SEEK_SET);
#else
    return fseek(f, (long)pos, SEEK_SET);
#endif
}

static void check(int ok, const char *what)
{
    printf("%s: %s\n", ok ? "ok" : "FAIL", what);
    fflush(stdout);
    if (!ok)
        failures++;
}

static void put32(unsigned char *p, uint32_t v)
{
    p[0] = (unsigned char)v;
    p[1] = (unsigned char)(v >> 8);
    p[2] = (unsigned char)(v >> 16);
    p[3] = (unsigned char)(v >> 24);
}

/* A folder's entry at off; the next one, on its right, at next (0 none). */
static void entry(unsigned char *t, unsigned off, unsigned next, uint32_t sector, uint32_t size, int dir, const char *name)
{
    unsigned char *e = t + off;

    e[0] = e[1] = 0;
    e[2] = (unsigned char)(next / 4);
    e[3] = (unsigned char)(next / 4 >> 8);
    put32(e + 4, sector);
    put32(e + 8, size);
    e[12] = dir ? 0x10 : 0;
    e[13] = (unsigned char)strlen(name);
    memcpy(e + 14, name, strlen(name));
}

/* LEVELS/A1 with a model of two textures: 16 x 16 with 8-bit indices and a
 * 16-bit palette, and 8 x 8 of 32 bits after it. */
static void build(void)
{
    unsigned i;

    memset(d, 0, sizeof d);
    memcpy(d + 32 * SECTOR, "MICROSOFT*XBOX*MEDIA", 20);
    memcpy(d + 32 * SECTOR + 0x7EC, "MICROSOFT*XBOX*MEDIA", 20);
    put32(d + 32 * SECTOR + 20, 33);
    put32(d + 32 * SECTOR + 24, SECTOR);
    memset(root, 0xFF, 3 * SECTOR);
    entry(root, 0, 0, 34, SECTOR, 1, "LEVELS");
    entry(levels, 0, 0, 35, SECTOR, 1, "A1");
    entry(a1, 0, 28, 36, SECTOR, 0, "Objects.ps2");
    entry(a1, 28, 0, 37, 2 * SECTOR, 0, "TEXTURES.PS2");
    put32(objs + 0x48, 2);
    put32(objs + 0x58, 0xA0);
    objs[0xA0] = 0x30;
    objs[0xA0 + 0x16] = objs[0xA0 + 0x18] = 16;
    objs[0xE0] = 2;
    put32(objs + 0xE0 + 0x0C, 1024);
    objs[0xE0 + 0x16] = objs[0xE0 + 0x18] = 8;
    for (i = 0; i < 2 * SECTOR; i++)
        tex[i] = (unsigned char)(i * 7 + (i >> 8));
}

static void save(const char *path, const void *data, size_t n)
{
    FILE *f = fopen(path, "wb");

    if (!f || fwrite(data, 1, n, f) != n)
        check(0, path);
    if (f)
        fclose(f);
}

static int count(void *u, uint64_t key, int w, int h, const unsigned char *rgba, const char *dir)
{
    (void)u;
    (void)key;
    (void)rgba;
    (void)dir;
    calls++;
    return w < 1 || h < 1;
}

static int walk(const char *path)
{
    calls = 0;
    return tp_disc_walk(path, count, NULL);
}

static int model(void)
{
    calls = 0;
    return tp_disc_model(objs, SECTOR, tex, 2 * SECTOR, count, NULL, "");
}

int main(int argc, char **argv)
{
    char image[1200], dir[1200], p[1300], name[32];
    unsigned i, off;

    if (argc < 2) {
        fprintf(stderr, "usage: texpack_disc <folder>\n");
        return 2;
    }
    snprintf(image, sizeof image, "%s/made-up.tmp", argv[1]);
    snprintf(dir, sizeof dir, "%s/disc", argv[1]);

    build();
    save(image, d, sizeof d);
    check(walk(image) == 2 && calls == 2, "an image's model: both its textures");
    make_dir(dir);
    snprintf(p, sizeof p, "%s/LEVELS", dir);
    make_dir(p);
    snprintf(p, sizeof p, "%s/LEVELS/A1", dir);
    make_dir(p);
    snprintf(p, sizeof p, "%s/LEVELS/A1/Objects.ps2", dir);
    save(p, objs, SECTOR);
    snprintf(p, sizeof p, "%s/LEVELS/A1/TEXTURES.PS2", dir);
    save(p, tex, 2 * SECTOR);
    check(walk(dir) == 2 && calls == 2, "a folder's model: the same");
    check(tp_disc_folder(dir, "LEVELS/A1", count, NULL) == 2 && tp_disc_folder(image, "LEVELS/A1", count, NULL) == 2 &&
              tp_disc_folder(image, "LEVELS", count, NULL) == -1,
          "one folder of each");

    /* Fields past the files: that texture is left out, or the whole model. */
    put32(objs + 0xE0 + 0x0C, 2 * SECTOR - 255);
    check(model() == 1, "a texture one byte past the file");
    put32(objs + 0xE0 + 0x0C, 0xFFFFFF00u);
    check(model() == 1, "a texture that starts at the end of 4 GB");
    put32(objs + 0xA0 + 0x0C, 0xFFFFFE00u);
    check(model() == 0, "a palette there");
    put32(objs + 0x48, (SECTOR - 0xA0) / 0x40 + 1);
    check(model() == -1, "more textures than the file has");
    put32(objs + 0x48, 0xFFFFFFFFu);
    check(model() == -1, "4 billion textures");
    put32(objs + 0x48, 1);
    put32(objs + 0x58, 0xFFFFFFC0u);
    check(model() == -1, "their list past the file");

    /* LEVELS holds itself under 60 names, and A1 last. Each folder once:
     * eight folders deep, 60 to the power of 8 would never end. */
    build();
    for (i = 0, off = 0; i < 60; i++, off += 24) {
        snprintf(name, sizeof name, "again%02u", i);
        entry(levels, off, off + 24, 34, SECTOR, 1, name);
    }
    entry(levels, off, 0, 35, SECTOR, 1, "Z1");
    save(image, d, sizeof d);
    check(walk(image) == 2 && calls == 2, "an image's folder that holds itself");
#ifndef _WIN32
    for (i = 0; i < 60; i++) {
        snprintf(p, sizeof p, "%s/LEVELS/again%02u", dir, i);
        if (symlink("..", p) != 0 && access(p, F_OK) != 0)
            check(0, p);
    }
    check(walk(dir) == 2 && calls == 2, "a folder with links to the one above it");
    for (i = 0; i < 60; i++) {
        snprintf(p, sizeof p, "%s/LEVELS/again%02u", dir, i);
        unlink(p);
    }

    /* A model's file of 200 MB (sparse here). */
    build();
    entry(a1, 28, 0, 37, 200u << 20, 0, "TEXTURES.PS2");
    save(image, d, sizeof d);
    if (truncate(image, (off_t)(37 * SECTOR) + (200 << 20)) == 0)
        check(walk(image) == -1, "a file too big for any console isn't read");
#endif
    remove(image);
    printf("%s\n", failures ? "FAIL" : "PASS");
    return failures != 0;
}
