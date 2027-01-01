/* The game's textures as the launcher reads them from the player's disc
 * (src/texpack/texpack_disc.c, docs/hd-textures.md). The pack finds a
 * texture by a hash of its pixels, so each must come out here exactly as
 * the renderer decodes the texture the game makes of it: one colour a step
 * off, and the pack holds a picture the game never asks for.
 *
 * The models, the disc folder and its image are made up here, a few pixels
 * a texture; nothing of the game's. */
#include "../texpack_disc.h"

#include "gdl_texpack.h"
#include "xdk/d3d8_formats.h"

#include "../../platform/xdk/xapi/tests/check.h"
#include "../../platform/xdk/xapi/tests/testfs.h"
#include "made_up_model.h"

/* ---- what the reader handed over ---- */

typedef struct {
    uint64_t key;
    int w, h;
    char dir[64];
    unsigned char px[32 * 32 * 4];
} Got;
static Got got[32];
static int ngot, stop_at;

static int collect(void *u, uint64_t key, int w, int h, const unsigned char *rgba, const char *dir)
{
    Got *g = &got[ngot < 31 ? ngot : 31];

    CHECK(u == (void *)got);
    g->key = key;
    g->w = w;
    g->h = h;
    snprintf(g->dir, sizeof g->dir, "%s", dir);
    memset(g->px, 0, sizeof g->px);
    if ((size_t)w * h * 4 <= sizeof g->px)
        memcpy(g->px, rgba, (size_t)w * h * 4);
    CHECK(key == gdl_texpack_key(rgba, w, h));
    ngot++;
    return ngot == stop_at;
}

/* tp_disc_model on copies that end where the files end, so a read past
 * them is one the sanitizers and valgrind see. */
static int read_model_n(const Model *m, size_t objs_n, size_t tex_n)
{
    unsigned char *objs = (unsigned char *)malloc(objs_n ? objs_n : 1);
    unsigned char *tex = (unsigned char *)malloc(tex_n ? tex_n : 1);
    int r;

    if (!objs || !tex)
        exit(1);
    memcpy(objs, m->objs, objs_n);
    memcpy(tex, m->tex, tex_n);
    ngot = 0;
    r = tp_disc_model(objs, objs_n, tex, tex_n, collect, got, "A/B");
    free(objs);
    free(tex);
    return r;
}

static int read_model(const Model *m)
{
    return read_model_n(m, m->objs_n, m->tex_n);
}

static int is_px(const unsigned char *px, int r, int g, int b, int a)
{
    if (px[0] == r && px[1] == g && px[2] == b && px[3] == a)
        return 1;
    fprintf(stderr, "a pixel is %d,%d,%d,%d, not %d,%d,%d,%d\n", px[0], px[1], px[2], px[3], r, g, b, a);
    return 0;
}

/* ---- the colours ---- */

/* The PS2's formats: the low 3 bits say how a pixel is stored (2 and 4: 32
 * bits, 0 and 1: 16, 3: 24), and the high 4 the palette (1 and 2: 16
 * colours of 16 and 32 bits, 3 and 4: 256 of them, 8 and 9: the game's own
 * white ramps, 0 none). */
static void test_colours(void)
{
    static const unsigned char px32[] = {1, 2, 3, 0x80, 4, 5, 6, 0x40, 7, 8, 9, 0, 250, 251, 252, 0x7F};
    unsigned char b[1024 + 64];
    Model m;
    int i;

    /* 32 bits: red first; alpha 0x80 is opaque, and half that half. */
    model_new(&m);
    model_add(&m, 0x02, 4, 1, px32, sizeof px32);
    model_add(&m, 0x04, 2, 2, px32, sizeof px32);
    CHECK_EQ(read_model(&m), 2);
    CHECK(got[0].w == 4 && got[0].h == 1 && got[1].w == 2 && got[1].h == 2 && !strcmp(got[0].dir, "A/B"));
    for (i = 0; i < 2; i++) {
        CHECK(is_px(got[i].px, 1, 2, 3, 255));
        CHECK(is_px(got[i].px + 4, 4, 5, 6, 127));
        CHECK(is_px(got[i].px + 8, 7, 8, 9, 0));
        CHECK(is_px(got[i].px + 12, 250, 251, 252, 253));
    }
    model_free(&m);

    /* 16 bits: red in the low five, the top bit is alpha. */
    model_new(&m);
    put16(b, 0x8000 | 31);
    put16(b + 2, 0x8000 | 16 << 5);
    put16(b + 4, 1 << 10);
    model_add(&m, 0x00, 3, 1, b, 6);
    model_add(&m, 0x01, 1, 3, b, 6);
    CHECK_EQ(read_model(&m), 2);
    for (i = 0; i < 2; i++) {
        CHECK(is_px(got[i].px, 255, 0, 0, 255));
        CHECK(is_px(got[i].px + 4, 0, 132, 0, 255)); /* as the 5 bits of an Xbox texture are drawn */
        CHECK(is_px(got[i].px + 8, 0, 0, 8, 0));
    }
    model_free(&m);

    /* 16 colours: in order, and the low half of a byte is the pixel on the
     * left. */
    model_new(&m);
    memset(b, 0, sizeof b);
    for (i = 0; i < 16; i++)
        put16(b + 2 * i, 0x8000u | (unsigned)(i * 2));
    b[32] = 0x81;
    b[33] = 0x0F;
    model_add(&m, 0x10, 3, 1, b, 34);
    for (i = 0; i < 16; i++) {
        b[4 * i] = (unsigned char)(i * 10);
        b[4 * i + 1] = b[4 * i + 2] = 0;
        b[4 * i + 3] = 0x80;
    }
    b[64] = 0x81;
    b[65] = 0x0F;
    model_add(&m, 0x20, 3, 1, b, 66);
    CHECK_EQ(read_model(&m), 2);
    CHECK(is_px(got[0].px, 2 * 255 / 31, 0, 0, 255));
    CHECK(is_px(got[0].px + 4, 131, 0, 0, 255)); /* a palette keeps all 8 bits: 131, not 132 */
    CHECK(is_px(got[0].px + 8, 30 * 255 / 31, 0, 0, 255));
    CHECK(is_px(got[1].px, 10, 0, 0, 255) && is_px(got[1].px + 4, 80, 0, 0, 255));
    CHECK(is_px(got[1].px + 8, 150, 0, 0, 255));
    model_free(&m);

    /* 256 colours are stored with every second and third eight swapped. */
    model_new(&m);
    memset(b, 0, sizeof b);
    for (i = 0; i < 256; i++) {
        b[4 * i] = (unsigned char)i; /* red: where the colour is in the file */
        b[4 * i + 3] = 0x80;
    }
    for (i = 0; i < 8; i++) {
        static const unsigned char index[8] = {0, 7, 8, 15, 16, 24, 0xE8, 0xF7};
        b[1024 + i] = index[i];
    }
    model_add(&m, 0x40, 8, 1, b, 1024 + 8);
    for (i = 0; i < 256; i++)
        put16(b + 2 * i, 0x8000u | ((unsigned)i & 31));
    memmove(b + 512, b + 1024, 8);
    model_add(&m, 0x30, 8, 1, b, 512 + 8);
    CHECK_EQ(read_model(&m), 2);
    for (i = 0; i < 8; i++) {
        static const int at[8] = {0, 7, 16, 23, 8, 24, 0xF0, 0xEF};
        CHECK(is_px(got[0].px + 4 * i, at[i], 0, 0, 255));
        CHECK(is_px(got[1].px + 4 * i, (at[i] & 31) * 255 / 31, 0, 0, 255));
    }
    model_free(&m);

    /* The game's own ramps: white, and the index is the alpha. */
    model_new(&m);
    b[0] = 0;
    b[1] = 0x40;
    b[2] = 0x80;
    model_add(&m, 0x80, 3, 1, b, 3);
    b[0] = 0x80;
    b[1] = 0x0F;
    model_add(&m, 0x90, 3, 1, b, 2);
    CHECK_EQ(read_model(&m), 2);
    CHECK(is_px(got[0].px, 255, 255, 255, 0) && is_px(got[0].px + 4, 255, 255, 255, 127));
    CHECK(is_px(got[0].px + 8, 255, 255, 255, 255));
    CHECK(is_px(got[1].px, 255, 255, 255, 0) && is_px(got[1].px + 4, 255, 255, 255, 127));
    CHECK(is_px(got[1].px + 8, 255, 255, 255, 239));
    model_free(&m);
}

/* ---- the same key in the game ---- */

static uint32_t c5(uint32_t v)
{
    return (v & 31) * 255 / 31;
}

/* A 16-bit and a 32-bit PS2 colour as the game packs them, A8R8G8B8. */
static uint32_t argb16(uint32_t s)
{
    return (s & 0x8000 ? 0xFF000000u : 0) | c5(s) << 16 | c5(s >> 5) << 8 | c5(s >> 10);
}

static uint32_t argb32(uint32_t s)
{
    return ((s >> 24) * 255 >> 7) << 24 | (s & 0xFF) << 16 | (s & 0xFF00) | ((s >> 16) & 0xFF);
}

static uint32_t get16(const unsigned char *p)
{
    return p[0] | (uint32_t)p[1] << 8;
}

static uint32_t get32(const unsigned char *p)
{
    return get16(p) | get16(p + 2) << 16;
}

/* The key the renderer looks up: the Xbox texture the game makes of the
 * same bits as it loads a model (pbLoadTex, sXlatPalette and sXlatTexture;
 * docs/texture-formats.md), through the renderer's own decoder. The game
 * keeps a palette for textures of 8x8 and up; a smaller one it writes out
 * in 32 bits. */
static uint64_t game_key(unsigned format, int w, int h, const unsigned char *bits)
{
    uint32_t pal[256], wide[32 * 32], rgba[32 * 32];
    unsigned char narrow[32 * 32 * 2], tex[32 * 32 * 4];
    unsigned psm = format & 7, clut = format >> 4;
    int n = w * h, i, colours = 0, r;

    memset(pal, 0, sizeof pal);
    if (clut == 8 || clut == 9) {
        colours = clut == 8 ? 256 : 16;
        for (i = 0; i < colours; i++)
            pal[i] = argb32((uint32_t)i * (clut == 8 ? 0x1000000u : 0x8000000u) | 0xFFFFFFu);
    } else if (clut) {
        colours = clut < 3 ? 16 : 256;
        for (i = 0; i < colours; i++) {
            int j = colours == 16 ? i : (i & 0xE7) | (i & 8 ? 16 : 0) | (i & 16 ? 8 : 0);
            pal[i] = clut & 1 ? argb16(get16(bits + 2 * j)) : argb32(get32(bits + 4 * j));
        }
        bits += colours * (clut & 1 ? 2 : 4);
    }
    if (colours) {
        for (i = 0; i < n; i++) {
            narrow[i] = colours == 256 ? bits[i] : (unsigned char)(bits[i / 2] >> (i & 1 ? 4 : 0) & 15);
            wide[i] = pal[narrow[i]];
        }
        if (w >= 8 && h >= 8) {
            XGSwizzleRect(narrow, 0, NULL, tex, (uint32_t)w, (uint32_t)h, NULL, 1);
            r = gdl_texfmt_decode(D3DFMT_P8, tex, w, h, w, pal, rgba);
        } else {
            XGSwizzleRect(wide, 0, NULL, tex, (uint32_t)w, (uint32_t)h, NULL, 4);
            r = gdl_texfmt_decode(D3DFMT_A8R8G8B8, tex, w, h, w * 4, NULL, rgba);
        }
    } else if (psm < 2) {
        for (i = 0; i < n; i++) {
            uint32_t c = argb16(get16(bits + 2 * i));
            uint32_t r5 = c >> 19 & 31, g5 = c >> 11 & 31, b5 = c >> 3 & 31;
            put16(narrow + 2 * i, (unsigned)((c >> 31) << 15 | r5 << 10 | g5 << 5 | b5));
        }
        XGSwizzleRect(narrow, 0, NULL, tex, (uint32_t)w, (uint32_t)h, NULL, 2);
        r = gdl_texfmt_decode(D3DFMT_A1R5G5B5, tex, w, h, w * 2, NULL, rgba);
    } else {
        for (i = 0; i < n; i++)
            wide[i] = argb32(get32(bits + 4 * i));
        XGSwizzleRect(wide, 0, NULL, tex, (uint32_t)w, (uint32_t)h, NULL, 4);
        r = gdl_texfmt_decode(D3DFMT_A8R8G8B8, tex, w, h, w * 4, NULL, rgba);
    }
    CHECK(r == 0);
    return gdl_texpack_key(rgba, w, h);
}

static void test_same_key_as_the_game(void)
{
    static const unsigned formats[] = {0x00, 0x01, 0x02, 0x04, 0x10, 0x20, 0x30, 0x40, 0x80, 0x90};
    static const int size[][2] = {{8, 8}, {16, 32}, {32, 8}, {4, 4}, {16, 4}, {1, 1}};
    unsigned char bits[1024 + 32 * 32 * 4];
    uint32_t x = 12345;
    Model m;
    size_t f, s, i;

    for (i = 0; i < sizeof bits; i++) { /* every bit pattern: all colours, alphas and indexes */
        x = x * 1103515245u + 12345u;
        bits[i] = (unsigned char)(x >> 16);
    }
    for (f = 0; f < sizeof formats / sizeof formats[0]; f++)
        for (s = 0; s < sizeof size / sizeof size[0]; s++) {
            int w = size[s][0], h = size[s][1];
            model_new(&m);
            model_add(&m, formats[f], w, h, bits, 1024 + (size_t)w * h * 4);
            CHECK_EQ(read_model(&m), 1);
            if (got[0].key != game_key(formats[f], w, h, bits)) {
                fprintf(stderr, "format 0x%02x, %dx%d: not the game's key\n", formats[f], w, h);
                CHECK(!"the launcher and the game disagree on a texture's key");
            }
            model_free(&m);
        }
}

/* ---- textures left out, and damaged files ---- */

static void test_left_out(void)
{
    static const struct {
        unsigned format;
        size_t palette, pixels; /* bytes, for 3x3 */
    } t[] = {{0x02, 0, 36}, {0x00, 0, 18},   {0x10, 32, 5},  {0x20, 64, 5},
             {0x30, 512, 9}, {0x40, 1024, 9}, {0x80, 0, 9}, {0x90, 0, 5}};
    static unsigned char bits[2048];
    Model m;
    size_t i;
    int k;

    /* Each is found with its last byte there, and not without it. */
    for (i = 0; i < sizeof t / sizeof t[0]; i++) {
        model_new(&m);
        model_add(&m, t[i].format, 3, 3, bits, t[i].palette + t[i].pixels);
        CHECK_EQ(read_model(&m), 1);
        CHECK_EQ(read_model_n(&m, m.objs_n, m.tex_n - 1), 0);
        if (t[i].palette)
            CHECK_EQ(read_model_n(&m, m.objs_n, t[i].palette - 1), 0);
        CHECK_EQ(read_model_n(&m, m.objs_n, 0), 0);
        put32(model_entry(&m, 0) + 0x0C, 1); /* a byte further on */
        CHECK_EQ(read_model(&m), 0);
        put32(model_entry(&m, 0) + 0x0C, 0x7FFFFFF0u);
        CHECK_EQ(read_model(&m), 0);
        model_free(&m);
    }

    /* The ones the game makes no texture of, between two good ones: those
     * two still come, and nothing for the rest. */
    model_new(&m);
    model_add(&m, 0x02, 2, 2, bits, 16);
    k = model_add(&m, 0x02, 2, 2, bits, 16);
    put16(model_entry(&m, k) + 8, 0x100); /* the flag for "no texture" */
    k = model_add(&m, 0x02, 2, 2, bits, 16);
    put16(model_entry(&m, k) + 8, 0x9301); /* among others */
    model_add(&m, 0x02, 0, 2, bits, 16);
    model_add(&m, 0x02, 2, 0, bits, 16);
    model_add(&m, 0x02, 4097, 1, bits, 16);
    model_add(&m, 0x02, 1, 65535, bits, 16);
    model_add(&m, 0x03, 2, 2, bits, 16); /* 24-bit */
    model_add(&m, 0x05, 2, 2, bits, 16); /* formats there are none of */
    model_add(&m, 0x07, 2, 2, bits, 16);
    model_add(&m, 0x50, 2, 2, bits, 1100);
    model_add(&m, 0x70, 2, 2, bits, 1100);
    k = model_add(&m, 0x02, 1, 4, bits, 16);
    put16(model_entry(&m, k) + 8, 0xFEFF); /* every flag but that one */
    CHECK_EQ(read_model(&m), 2);
    CHECK(ngot == 2 && got[0].w == 2 && got[0].h == 2 && got[1].w == 1 && got[1].h == 4);
    model_free(&m);

    /* A file that isn't a model, or whose table isn't all there. */
    model_new(&m);
    model_add(&m, 0x02, 2, 2, bits, 16);
    model_add(&m, 0x02, 2, 2, bits, 16);
    CHECK_EQ(read_model(&m), 2);
    CHECK_EQ(read_model_n(&m, m.objs_n - 1, m.tex_n), -1);
    CHECK_EQ(read_model_n(&m, 0x9F, m.tex_n), -1);
    CHECK_EQ(read_model_n(&m, 0, 0), -1);
    put32(m.objs + 0x48, 3);
    CHECK_EQ(read_model(&m), -1);
    put32(m.objs + 0x48, 0xFFFFFFFFu);
    CHECK_EQ(read_model(&m), -1);
    put32(m.objs + 0x48, 0x04000001u); /* times 0x40 this is 0x40 in 32 bits */
    CHECK_EQ(read_model(&m), -1);
    put32(m.objs + 0x48, 2);
    put32(m.objs + 0x58, (uint32_t)m.objs_n + 1);
    CHECK_EQ(read_model(&m), -1);
    put32(m.objs + 0x58, 0xFFFFFFC0u);
    CHECK_EQ(read_model(&m), -1);
    /* No textures at all is still a model. */
    put32(m.objs + 0x48, 0);
    put32(m.objs + 0x58, MODEL_TABLE);
    CHECK_EQ(read_model(&m), 0);
    model_free(&m);

    /* The callback says stop: Stop on the launcher's page. */
    model_new(&m);
    for (k = 0; k < 5; k++)
        model_add(&m, 0x02, 2, 2, bits, 16);
    stop_at = 3;
    CHECK_EQ(read_model(&m), 3);
    CHECK_EQ(ngot, 3);
    stop_at = 0;
    CHECK_EQ(read_model(&m), 5);
    model_free(&m);
}

/* ---- a disc of folders, and the same disc as an image ---- */

typedef struct {
    char dir[64], name[32];
    unsigned char data[MODEL_TABLE + 4 * MODEL_TEX + 256];
    size_t n;
} File;
static File files[24];
static int nfiles;
static char disc[GDL_PATH_MAX + 16];

static void add_file(const char *dir, const char *name, const void *data, size_t n)
{
    File *f = &files[nfiles++];
    char path[GDL_PATH_MAX + 128];

    snprintf(f->dir, sizeof f->dir, "%s", dir);
    snprintf(f->name, sizeof f->name, "%s", name);
    memcpy(f->data, data, n);
    f->n = n;
    snprintf(path, sizeof path, "%s/%s", disc, dir);
    gdl_host_mkdirs(path);
    snprintf(path, sizeof path, "%s/%s/%s", disc, dir, name);
    test_write(path, data, n);
}

/* A model folder: a 2x2 texture for each letter, all of one colour. */
static void add_model(const char *dir, const char *letters, const char *objs, const char *tex)
{
    unsigned char bits[16];
    Model m;
    int i;

    model_new(&m);
    for (; *letters; letters++) {
        for (i = 0; i < 4; i++)
            put32(bits + 4 * i, 0x80000000u | (uint32_t)(unsigned char)*letters);
        model_add(&m, 0x02, 2, 2, bits, sizeof bits);
    }
    add_file(dir, objs, m.objs, m.objs_n);
    add_file(dir, tex, m.tex, m.tex_n);
    model_free(&m);
}

/* What the walk found, as "letter@folder letter@folder ...". */
static const char *found_as_text(void)
{
    static char s[1024];
    size_t n = 0;
    int i;

    s[0] = 0;
    for (i = 0; i < ngot; i++)
        n += (size_t)snprintf(s + n, sizeof s - n, "%s%c@%s", i ? " " : "", got[i].px[0], got[i].dir);
    return s;
}

static int walk(const char *path)
{
    ngot = 0;
    return tp_disc_walk(path, collect, got);
}

/* ---- an Xbox disc image (XDVDFS) of files[] ---- */

static unsigned char *img;
static uint32_t img_sectors;
#define IMG_MAX 96

static uint32_t img_put(const void *data, size_t n)
{
    uint32_t at = img_sectors;

    img_sectors += (uint32_t)((n + GDL_XISO_SECTOR - 1) / GDL_XISO_SECTOR);
    if (img_sectors > IMG_MAX) {
        fprintf(stderr, "the image is too big\n");
        exit(1);
    }
    memcpy(img + (size_t)at * GDL_XISO_SECTOR, data, n);
    return at;
}

typedef struct {
    char name[64];
    uint32_t sector, size;
    int is_dir;
} Child;

static int cmp_child(const void *a, const void *b)
{
    return -strcmp(((const Child *)a)->name, ((const Child *)b)->name);
}

/* Writes dir's table (and all below it) and gives its sector and size.
 * Last name first, each pointing left to the one before it: a right tree,
 * and the reverse of the order a folder is walked in. */
static uint32_t img_dir(const char *dir, uint32_t *size)
{
    unsigned char table[GDL_XISO_SECTOR];
    Child c[16];
    size_t len = strlen(dir), at = 0;
    int i, k, n = 0;

    memset(table, 0xFF, sizeof table);
    for (i = 0; i < nfiles; i++) {
        const char *rest = files[i].dir;
        Child e;
        memset(&e, 0, sizeof e);
        if (!strcmp(files[i].dir, dir)) {
            snprintf(e.name, sizeof e.name, "%s", files[i].name);
            e.sector = img_put(files[i].data, files[i].n);
            e.size = (uint32_t)files[i].n;
        } else if (!strncmp(rest, dir, len) && (!len || rest[len] == '/')) {
            char sub[128];
            rest += len ? len + 1 : 0;
            snprintf(e.name, sizeof e.name, "%.*s", (int)strcspn(rest, "/"), rest);
            for (k = 0; k < n && strcmp(c[k].name, e.name); k++) {
            }
            if (k < n)
                continue; /* the folder is there already */
            snprintf(sub, sizeof sub, "%s%s%s", dir, len ? "/" : "", e.name);
            e.sector = img_dir(sub, &e.size);
            e.is_dir = 1;
        } else {
            continue;
        }
        c[n++] = e;
    }
    qsort(c, (size_t)n, sizeof c[0], cmp_child);
    for (i = 0; i < n; i++) {
        size_t nl = strlen(c[i].name), next = (at + 14 + nl + 3) & ~(size_t)3;
        put16(table + at, i + 1 < n ? (unsigned)(next / 4) : 0);
        put16(table + at + 2, 0);
        put32(table + at + 4, c[i].sector);
        put32(table + at + 8, c[i].size);
        table[at + 12] = c[i].is_dir ? 0x10 : 0;
        table[at + 13] = (unsigned char)nl;
        memcpy(table + at + 14, c[i].name, nl);
        at = next;
    }
    *size = (uint32_t)at;
    return img_put(table, sizeof table);
}

static void write_image(const char *path)
{
    unsigned char *vd;
    uint32_t root, size;

    img = (unsigned char *)calloc(IMG_MAX, GDL_XISO_SECTOR);
    if (!img)
        exit(1);
    img_sectors = 33;
    root = img_dir("", &size);
    vd = img + 32 * GDL_XISO_SECTOR;
    memcpy(vd, "MICROSOFT*XBOX*MEDIA", 20);
    put32(vd + 20, root);
    put32(vd + 24, size);
    memcpy(vd + 0x7EC, "MICROSOFT*XBOX*MEDIA", 20);
    test_write(path, img, (size_t)img_sectors * GDL_XISO_SECTOR);
    free(img);
}

static void test_disc(void)
{
    static const char all[] = "A@LEVELS/levelA1 B@LEVELS/levelA1 C@LEVELS/levelA2 E@MAPS/deep/er F@PLAYERS "
                              "D@PLAYERS/WAR G@levels2";
    char image[GDL_PATH_MAX + 32], path[GDL_PATH_MAX + 32];
    Model m;

    snprintf(disc, sizeof disc, "%s/disc", test_root);
    snprintf(image, sizeof image, "%s/disc.iso", test_root);
    /* Made out of order; read in order, so two builds of one disc agree. */
    add_model("PLAYERS/WAR", "AD", "OBJECTS.PS2", "TEXTURES.PS2");
    add_model("LEVELS/levelA2", "BCC", "OBJECTS.PS2", "TEXTURES.PS2");
    add_model("levels2", "G", "OBJECTS.PS2", "TEXTURES.PS2");
    add_model("LEVELS/levelA1", "ABA", "OBJECTS.PS2", "TEXTURES.PS2");
    add_model("PLAYERS", "FB", "OBJECTS.PS2", "TEXTURES.PS2"); /* a model with folders of its own */
    add_model("MAPS/deep/er", "E", "objects.ps2", "Textures.PS2"); /* names in any case */
    model_new(&m);
    add_file("AUDIO", "OBJECTS.PS2", m.objs, m.objs_n); /* half a model is none */
    add_file("MUSIC", "TEXTURES.PS2", m.objs, 16);
    add_file("SHOP", "OBJECTS.PS2", "not a model", 11); /* nor is a damaged one: the rest still come */
    add_file("SHOP", "TEXTURES.PS2", m.objs, 16);
    model_free(&m);
    write_image(image);

    CHECK_EQ(walk(disc), 7);
    CHECK(strcmp(found_as_text(), all) == 0);
    CHECK_EQ(walk(image), 7);
    CHECK(strcmp(found_as_text(), all) == 0); /* the image gives the same pack */
    /* Stop, in the middle of a folder. */
    stop_at = 2;
    CHECK_EQ(walk(disc), 2);
    CHECK_EQ(walk(image), 2);
    CHECK(strcmp(found_as_text(), "A@LEVELS/levelA1 B@LEVELS/levelA1") == 0);
    stop_at = 0;

    /* One folder, for the review: all it holds, though others have them. */
    ngot = 0;
    CHECK_EQ(tp_disc_folder(disc, "LEVELS/levelA2", collect, got), 3);
    CHECK(strcmp(found_as_text(), "B@LEVELS/levelA2 C@LEVELS/levelA2 C@LEVELS/levelA2") == 0);
    ngot = 0;
    CHECK_EQ(tp_disc_folder(image, "LEVELS/levelA2", collect, got), 3);
    CHECK_EQ(ngot, 3);
    CHECK_EQ(tp_disc_folder(disc, "LEVELS", collect, got), -1);
    CHECK_EQ(tp_disc_folder(image, "LEVELS/none", collect, got), -1);
    CHECK_EQ(tp_disc_folder(disc, "AUDIO", collect, got), -1);

    /* Not a disc: the launcher says so, rather than build an empty pack. */
    snprintf(path, sizeof path, "%s/disc/SHOP", test_root);
    CHECK_EQ(walk(path), -1);
    snprintf(path, sizeof path, "%s/disc/SHOP/OBJECTS.PS2", test_root);
    CHECK_EQ(walk(path), -1);
    snprintf(path, sizeof path, "%s/nowhere", test_root);
    CHECK_EQ(walk(path), -1);
    CHECK_EQ(ngot, 0);
}

int main(void)
{
    test_make_root("texpack-disc");
    test_setenv("GDL_USER_DIR", test_root); /* never the real one */
    test_colours();
    test_same_key_as_the_game();
    test_left_out();
    test_disc();
    gdl_host_remove_tree(test_root);
    return check_result("texpack_disc");
}
