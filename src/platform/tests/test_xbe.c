/* The default.xbe reader (gdl_xbe.h) on files that aren't as they should
 * be: every place, size and count in the headers past the file, the image or
 * 32 bits. argv[1] is a folder for the made-up file. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Bytes after each block that no name or table may take. */
static void *test_malloc(size_t n)
{
    unsigned char *p = (unsigned char *)(malloc)(n + 64);
    if (p)
        memset(p + n, 'Z', 64);
    return p;
}
#define malloc(n) test_malloc(n)
#include "../xbe.c"
#undef malloc

#define BASE 0x10000u
#define IMAGE 0x4000u
#define FILE_N 0x1000u

static unsigned char file[FILE_N];
static char path[1200];
static int failures;

FILE *gdl_fopen(const char *p, const char *mode) /* no disc here */
{
    (void)p;
    (void)mode;
    return NULL;
}

static void check(int ok, const char *what)
{
    printf("%s: %s\n", ok ? "ok" : "FAIL", what);
    if (!ok)
        failures++;
}

static void put32(unsigned at, uint32_t v)
{
    file[at] = (unsigned char)v;
    file[at + 1] = (unsigned char)(v >> 8);
    file[at + 2] = (unsigned char)(v >> 16);
    file[at + 3] = (unsigned char)(v >> 24);
}

#define SEC 0x200u /* the sections' table; .text, then .data */

/* Two sections, the second with a zero tail, as the game's has. */
static void build(void)
{
    unsigned i;

    memset(file, 0, sizeof file);
    memcpy(file, "XBEH", 4);
    put32(0x104, BASE);
    put32(0x108, 0x400);
    put32(0x10C, IMAGE);
    put32(0x114, 0x3C000000);
    put32(0x11C, 2);
    put32(0x120, BASE + SEC);
    put32(SEC + 4, 0x11000);
    put32(SEC + 8, 0x800);
    put32(SEC + 12, 0x400);
    put32(SEC + 16, 0x800);
    put32(SEC + 20, BASE + 0x300);
    put32(SEC + 56 + 4, 0x12000);
    put32(SEC + 56 + 8, 0x2000);
    put32(SEC + 56 + 12, 0xC00);
    put32(SEC + 56 + 16, 0x400);
    put32(SEC + 56 + 20, BASE + 0x308);
    memcpy(file + 0x300, ".text\0\0\0.data", 14);
    for (i = 0x400; i < FILE_N; i++)
        file[i] = (unsigned char)(i >> 4);
}

static int open_n(GdlXbe *x, size_t n)
{
    FILE *f = fopen(path, "wb");

    if (!f || fwrite(file, 1, n, f) != n)
        check(0, path);
    if (f)
        fclose(f);
    return gdl_xbe_open(x, path);
}

/* The file with one word changed: refused. */
static void refused(unsigned at, uint32_t v, const char *what)
{
    GdlXbe x;
    int r;

    build();
    put32(at, v);
    r = open_n(&x, FILE_N);
    check(r == -2 && !x.file, what);
    if (r == 0)
        gdl_xbe_close(&x);
}

int main(int argc, char **argv)
{
    unsigned char *mem;
    GdlXbe x;
    size_t i, end = BASE + IMAGE;

    if (argc < 2) {
        fprintf(stderr, "usage: platform_xbe <folder>\n");
        return 2;
    }
    snprintf(path, sizeof path, "%s/made-up.tmp", argv[1]);

    build();
    check(open_n(&x, FILE_N) == 0 && x.nsec == 2 && !strcmp(x.sec[0].name, ".text") && !strcmp(x.sec[1].name, ".data"),
          "a whole file opens, with its sections' names");
    check(gdl_xbe_is(&x, 0x3C000000, IMAGE) && !gdl_xbe_is(&x, 0x3C000001, IMAGE), "its time and image size");
    check(gdl_xbe_at(&x, 0x12000, 0x400) == x.file + 0xC00 && !gdl_xbe_at(&x, 0x12000, 0x401) &&
              !gdl_xbe_at(&x, 0x12400, 1) && !gdl_xbe_at(&x, BASE - 1, 1) && !gdl_xbe_at(&x, 0xFFFFFFFFu, 0xFFFFFFFFu),
          "addresses in the file, and none past a section's bytes");
    mem = (unsigned char *)malloc(end + 64);
    if (mem) {
        memset(mem, 'Z', end + 64);
        gdl_xbe_load_into(&x, mem);
        for (i = 0; i < 64 && mem[end + i] == 'Z'; i++)
            ;
        check(i == 64 && !memcmp(mem + BASE, file, 0x400) && !memcmp(mem + 0x12000, file + 0xC00, 0x400),
              "loaded at its addresses, nothing past the image");
        free(mem);
    }
    gdl_xbe_close(&x);

    /* A name with no end in the file. */
    build();
    put32(SEC + 20, BASE + FILE_N - 1);
    file[FILE_N - 1] = 'Q';
    check(open_n(&x, FILE_N) == 0 && !strcmp(x.sec[0].name, "Q"), "a name at the file's last byte stops there");
    gdl_xbe_close(&x);
    build();
    put32(SEC + 20, 0x5000);
    check(open_n(&x, FILE_N) == 0 && !x.sec[0].name[0], "a name outside the file is empty");
    gdl_xbe_close(&x);

    refused(0x108, IMAGE + 1, "headers past the image's end");
    build();
    put32(0x10C, 0x300);
    put32(0x11C, 0);
    check(open_n(&x, FILE_N) == -2, "headers longer than a small image, no sections");
    refused(0x108, FILE_N + 1, "headers past the file's end");
    refused(0x10C, 0x80000000u, "an image of 2 GB");
    refused(0x10C, 0xFFFFFFFFu, "an image that ends past 4 GB");
    refused(0x11C, GDL_XBE_MAX_SECTIONS + 1, "too many sections");
    refused(0x11C, 0xFFFFFFFFu, "4 billion sections");
    refused(0x120, 0, "a table of sections before the file");
    refused(0x120, BASE + FILE_N - 111, "a table of sections past the file's end");
    refused(SEC + 12, 0x801, "a section past the file's end");
    refused(SEC + 12, 0xFFFFFFFFu, "a section that starts at 4 GB");
    refused(SEC + 16, 0xFFFFFFFFu, "a section of 4 GB");
    refused(SEC + 4, BASE + IMAGE - 0x7FF, "a section past the image's end");
    refused(SEC + 4, 0xFFFFF900u, "a section whose end is past 32 bits");
    refused(SEC + 8, 0xFFFFFFFFu, "a section that spans 4 GB");
    refused(SEC + 4, BASE - 0x800, "a section below the image");
    refused(0, 0, "a file that is no XBE");
    build();
    check(open_n(&x, 0x177) == -2 && open_n(&x, 0) == -2, "a file cut short in its header");
    check(open_n(&x, FILE_N - 1) == -2, "a file cut short in its last section");
    gdl_xbe_close(&x);

#ifndef _WIN32 /* not sparse there */
    {
        FILE *f = fopen(path, "wb");
        int made = f && fwrite(file, 1, FILE_N, f) == FILE_N && fseek(f, 200L << 20, SEEK_SET) == 0 && fputc(0, f) != EOF;
        if (f)
            fclose(f);
        if (made)
            check(gdl_xbe_open(&x, path) == -2, "a file of 200 MB isn't read into memory");
        gdl_xbe_close(&x);
    }
#endif
    remove(path);
    check(gdl_xbe_open(&x, path) == -1, "no file");
    printf("%s\n", failures ? "FAIL" : "PASS");
    return failures != 0;
}
