/* Model files made up for the texture tests: OBJECTS.PS2, whose header
 * points at a table of textures, and TEXTURES.PS2 with their bits, laid out
 * as src/texpack/texpack_disc.c reads them. Nothing of the game's.
 *
 * In the first file 0x48 holds how many textures there are and 0x58 where
 * their table is. A texture has 0x40 bytes there: its format at 0, its
 * flags at 8, where its bits start in the second file at 0xC, and its width
 * and height at 0x16 and 0x18. */
#ifndef GDL_MADE_UP_MODEL_H
#define GDL_MADE_UP_MODEL_H

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MODEL_TABLE 0xB0 /* where the made-up ones have their table */
#define MODEL_TEX 0x40

typedef struct {
    unsigned char *objs, *tex;
    size_t objs_n, tex_n;
} Model;

static void put16(unsigned char *p, unsigned v)
{
    p[0] = (unsigned char)v;
    p[1] = (unsigned char)(v >> 8);
}

static void put32(unsigned char *p, uint32_t v)
{
    put16(p, v & 0xFFFF);
    put16(p + 2, v >> 16);
}

/* p with room for n bytes, the new ones (from was on) zero. */
static unsigned char *model_grow(unsigned char *p, size_t was, size_t n)
{
    p = (unsigned char *)realloc(p, n);
    if (!p) {
        fprintf(stderr, "out of memory\n");
        exit(1);
    }
    memset(p + was, 0, n - was);
    return p;
}

static void model_new(Model *m)
{
    m->objs = model_grow(NULL, 0, MODEL_TABLE);
    m->objs_n = MODEL_TABLE;
    m->tex = model_grow(NULL, 0, 16);
    m->tex_n = 0;
    put32(m->objs + 0x58, MODEL_TABLE);
}

static void model_free(Model *m)
{
    free(m->objs);
    free(m->tex);
    memset(m, 0, sizeof *m);
}

static unsigned char *model_entry(const Model *m, int i)
{
    return m->objs + MODEL_TABLE + (size_t)i * MODEL_TEX;
}

/* Adds a texture whose bits (its palette first) are data. Its number. */
static int model_add(Model *m, unsigned format, int w, int h, const void *data, size_t n)
{
    int i = (int)((m->objs_n - MODEL_TABLE) / MODEL_TEX);
    size_t base = (m->tex_n + 15) & ~(size_t)15;
    unsigned char *rt;

    m->objs = model_grow(m->objs, m->objs_n, m->objs_n + MODEL_TEX);
    m->objs_n += MODEL_TEX;
    m->tex = model_grow(m->tex, m->tex_n, base + n + 16);
    memcpy(m->tex + base, data, n);
    m->tex_n = base + n;
    rt = model_entry(m, i);
    rt[0] = (unsigned char)format;
    put32(rt + 0x0C, (uint32_t)base);
    put16(rt + 0x16, (unsigned)w);
    put16(rt + 0x18, (unsigned)h);
    put32(m->objs + 0x48, (uint32_t)i + 1);
    return i;
}

#endif
