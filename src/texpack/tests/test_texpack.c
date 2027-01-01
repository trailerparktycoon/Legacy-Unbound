/* An HD texture pack as the game reads it (docs/hd-textures.md). A
 * texture's key and the file's layout must stay as they are: a change
 * would leave every pack players have built finding nothing, and nothing
 * would say so. A damaged pack is refused, or its bad texture skipped, and
 * the game draws its own. gdl.ini's hd_textures says which pack is opened.
 *
 * Covers src/texpack/texpack.c, bc7_unpack.cpp, and the HD part of
 * gl_d3d.c, which is built into this test so its state can be looked at,
 * over a stand-in for OpenGL that writes down the uploads. */
#include "../../platform/gl/gl_d3d.c"

#include "../../platform/xdk/xapi/tests/check.h"
#include "../../platform/xdk/xapi/tests/testfs.h"

/* ---- packs made byte by byte ---- */

typedef struct {
    unsigned char b[16384];
    size_t n;
} Bytes;

static void put_le(Bytes *o, uint64_t v, int bytes)
{
    while (bytes-- > 0) {
        o->b[o->n++] = (unsigned char)v;
        v >>= 8;
    }
}

static void put_fill(Bytes *o, int value, size_t n)
{
    memset(o->b + o->n, value, n);
    o->n += n;
}

static void put_header(Bytes *o, uint32_t version, uint32_t count, uint32_t scale, uint64_t index)
{
    memcpy(o->b + o->n, "GDLHDTX1", 8);
    o->n += 8;
    put_le(o, version, 4);
    put_le(o, count, 4);
    put_le(o, scale, 4);
    put_le(o, 0, 4);
    put_le(o, index, 8);
}

static void put_entry(Bytes *o, uint64_t key, int w, int h, int levels, int format, uint64_t offset, uint32_t size)
{
    put_le(o, key, 8);
    put_le(o, (uint64_t)w, 2);
    put_le(o, (uint64_t)h, 2);
    put_le(o, (uint64_t)levels, 1);
    put_le(o, (uint64_t)format, 1);
    put_le(o, 1, 1);
    put_le(o, 0, 1);
    put_le(o, offset, 8);
    put_le(o, size, 4);
    put_le(o, 0, 4);
}

static char pack_path[GDL_PATH_MAX + 32]; /* a pack of the test's own, not next to gdl.ini */
static char user_pack[GDL_PATH_MAX + 32]; /* the one next to gdl.ini */
static char ini_path[GDL_PATH_MAX + 32];

static GdlTexPack *open_bytes(const void *data, size_t n)
{
    test_write(pack_path, data, n);
    return gdl_texpack_open(pack_path);
}

/* 1 if a file of these bytes opens as a pack. */
static int opens(const void *data, size_t n)
{
    GdlTexPack *p = open_bytes(data, n);
    int ok = p != NULL;

    gdl_texpack_close(p);
    return ok;
}

/* ---- the key and the file ---- */

/* The numbers here were worked out with a separate FNV-1a, not with the
 * code under test. If this fails, the key changed: every pack already
 * built stops matching, so the pack's version must go up with it. */
static void test_key(void)
{
    static unsigned char wide[300 * 2 * 4];
    unsigned char px[32];
    size_t i;

    CHECK(gdl_texpack_fnv(GDL_TEXPACK_FNV_INIT, "", 0) == 0xCBF29CE484222325ull);
    CHECK(gdl_texpack_fnv(GDL_TEXPACK_FNV_INIT, "foobar", 6) == 0x85944171F73967E8ull);
    for (i = 0; i < sizeof px; i++)
        px[i] = (unsigned char)(i * 7 + 3);
    CHECK(gdl_texpack_key(px, 4, 2) == 0xABFBE899810BF603ull);
    /* The same bytes in another shape are another texture. */
    CHECK(gdl_texpack_key(px, 2, 4) == 0xA44EDB1EF27D74E3ull);
    CHECK(gdl_texpack_key(px, 8, 1) == 0x2E481D7762E6F7BCull);
    /* A side over 255: the size's second byte counts too. */
    for (i = 0; i < sizeof wide; i++)
        wide[i] = (unsigned char)(i * 31 + (i >> 8) * 17);
    CHECK(gdl_texpack_key(wide, 300, 2) == 0x5C2640933A85F96Cull);
}

/* A whole pack, byte by byte: a 2x1 RGBA8 texture of two levels and a 4x4
 * BC7 one of three. */
static const unsigned char small_pack[] = {
    /* 0x00 the header */
    'G', 'D', 'L', 'H', 'D', 'T', 'X', '1', /* magic */
    1, 0, 0, 0,                             /* version */
    2, 0, 0, 0,                             /* count */
    4, 0, 0, 0,                             /* scale */
    1, 0, 0, 0,                             /* flags: the launcher's style */
    0x5C, 0, 0, 0, 0, 0, 0, 0,              /* where the index is */
    /* 0x20 the first texture: 2x1, then 1x1 */
    1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12,
    /* 0x2C the second: 4x4, 2x2 and 1x1, a block each */
    20, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 21, 22, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 23,
    24, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 25,
    /* 0x5C the index: key, width, height, levels, format, opaque, 0, offset, size, 0 */
    0x88, 0x77, 0x66, 0x55, 0x44, 0x33, 0x22, 0x11, 2, 0, 1, 0, 2, 0, 0, 0,
    0x20, 0, 0, 0, 0, 0, 0, 0, 12, 0, 0, 0, 0, 0, 0, 0,
    0x89, 0x77, 0x66, 0x55, 0x44, 0x33, 0x22, 0x11, 4, 0, 4, 0, 3, 1, 1, 0,
    0x2C, 0, 0, 0, 0, 0, 0, 0, 48, 0, 0, 0, 0, 0, 0, 0,
};

static void test_layout(void)
{
    GdlTexPack *p = open_bytes(small_pack, sizeof small_pack);
    const GdlTexPackEntry *e;
    unsigned char buf[64];

    CHECK(sizeof(GdlTexPackHeader) == 32 && sizeof(GdlTexPackEntry) == 32);
    CHECK(p != NULL);
    if (!p)
        return;
    CHECK(gdl_texpack_header(p)->count == 2 && gdl_texpack_header(p)->scale == 4);
    CHECK(gdl_texpack_header(p)->flags == 1 && gdl_texpack_header(p)->index_offset == 0x5C);
    e = gdl_texpack_find(p, 0x1122334455667788ull);
    CHECK(e != NULL);
    if (e) {
        CHECK(e->width == 2 && e->height == 1 && e->levels == 2 && e->format == GDL_TEXPACK_RGBA8 && !e->opaque);
        CHECK(e->offset == 0x20 && e->size == 12);
        CHECK(gdl_texpack_read(p, e, buf) == 0 && buf[0] == 1 && buf[11] == 12);
    }
    e = gdl_texpack_find(p, 0x1122334455667789ull);
    CHECK(e != NULL);
    if (e) {
        CHECK(e->width == 4 && e->height == 4 && e->levels == 3 && e->format == GDL_TEXPACK_BC7 && e->opaque);
        CHECK(e->offset == 0x2C && e->size == 48);
        CHECK(gdl_texpack_read(p, e, buf) == 0 && buf[0] == 20 && buf[16] == 22 && buf[47] == 25);
    }
    gdl_texpack_close(p);
}

/* What a stopped copy, a full SD card or the wrong file leaves: no pack,
 * never a crash. */
static void test_refused(void)
{
    unsigned char b[sizeof small_pack];
    char gone[GDL_PATH_MAX + 32];
    size_t n;
    Bytes o;

    CHECK(opens(small_pack, sizeof small_pack));
    snprintf(gone, sizeof gone, "%s/no-such-pack.gtp", test_root);
    CHECK(gdl_texpack_open(gone) == NULL);
    /* Cut short anywhere: the index is at the end, so it is never whole. */
    for (n = 0; n < sizeof small_pack; n++)
        if (opens(small_pack, n)) {
            CHECK(!"a pack cut short was opened");
            break;
        }
    memcpy(b, small_pack, sizeof b);
    b[7] = '2'; /* another magic */
    CHECK(!opens(b, sizeof b));
    memcpy(b, small_pack, sizeof b);
    b[8] = 2; /* a later version */
    CHECK(!opens(b, sizeof b));
    b[8] = 0;
    CHECK(!opens(b, sizeof b));
    memcpy(b, small_pack, sizeof b);
    b[12] = 0; /* no textures: what a build that never finished leaves */
    CHECK(!opens(b, sizeof b));
    b[12] = 3; /* one more than the file holds */
    CHECK(!opens(b, sizeof b));
    memset(b + 12, 0xFF, 4);
    CHECK(!opens(b, sizeof b));
    memcpy(b, small_pack, sizeof b);
    b[24]++; /* the index a byte further on: its last byte is past the end */
    CHECK(!opens(b, sizeof b));
    b[28] = 1; /* and 4 GB further */
    CHECK(!opens(b, sizeof b));
    memset(b + 24, 0xFF, 8);
    CHECK(!opens(b, sizeof b));
    /* Zeros, as a file whose space was set aside and never written. */
    o.n = 0;
    put_fill(&o, 0, 4096);
    CHECK(!opens(o.b, o.n));
}

/* A texture whose levels are not all in the file is as if the pack didn't
 * have it, and the good one still reads. */
static void test_read_past_the_end(void)
{
    GdlTexPack *p;
    unsigned char buf[4096];
    Bytes o;

    o.n = 0;
    put_header(&o, 1, 4, 4, 32 + 16);
    put_fill(&o, 0x5A, 16);
    put_entry(&o, 1, 4, 4, 1, GDL_TEXPACK_BC7, 32, 16);
    put_entry(&o, 2, 4, 4, 1, GDL_TEXPACK_BC7, 32 + 16 + 4 * 32 - 8, 16); /* half of it */
    put_entry(&o, 3, 4, 4, 1, GDL_TEXPACK_BC7, 1ull << 33, 16);
    put_entry(&o, 4, 4, 4, 1, GDL_TEXPACK_BC7, ~0ull, 16);
    p = open_bytes(o.b, o.n);
    CHECK(p != NULL);
    if (!p)
        return;
    CHECK(!gdl_texpack_find(p, 2) && !gdl_texpack_find(p, 3) && !gdl_texpack_find(p, 4));
    CHECK(gdl_texpack_header(p)->count == 1 && gdl_texpack_left_out(p) == 3);
    memset(buf, 0, sizeof buf);
    CHECK(gdl_texpack_read(p, gdl_texpack_find(p, 1), buf) == 0 && buf[0] == 0x5A && buf[15] == 0x5A);
    gdl_texpack_close(p);
}

/* ---- finding ---- */

static GdlTexPack *open_keys(const uint64_t *keys, uint32_t n)
{
    Bytes o;
    uint32_t i;

    o.n = 0;
    put_header(&o, 1, n, 4, 32 + 16 * n);
    put_fill(&o, 0, 16 * n);
    for (i = 0; i < n; i++)
        put_entry(&o, keys[i], 4, 4, 1, GDL_TEXPACK_BC7, 32 + 16 * i, 16); /* offset: which one it is */
    return open_bytes(o.b, o.n);
}

static void test_find(void)
{
    static const uint64_t keys[] = {2,
                                    0x7FFFFFFFFFFFFFFFull,
                                    0x8000000000000000ull,
                                    0x8000000000000001ull,
                                    0x9000000000000000ull,
                                    0x9000000000000000ull, /* twice */
                                    0x9000000100000000ull,
                                    0xFFFFFFFFFFFFFFFEull};
    const uint32_t n = (uint32_t)(sizeof keys / sizeof keys[0]);
    const GdlTexPackEntry *e;
    GdlTexPack *p;
    uint32_t count, i;

    /* Every count from one up, so the halving meets each odd and even split. */
    for (count = 1; count <= n; count++) {
        p = open_keys(keys, count);
        CHECK(p != NULL);
        if (!p)
            continue;
        for (i = 0; i < count; i++) {
            e = gdl_texpack_find(p, keys[i]);
            CHECK(e != NULL && e->key == keys[i]);
            /* Of a key held twice either would do; it is always the first. */
            CHECK(e != NULL && e->offset == 32 + 16 * (i == 5 ? 4 : i));
        }
        for (i = count; i < n; i++) /* past the last */
            CHECK(keys[i] == keys[count - 1] || gdl_texpack_find(p, keys[i]) == NULL);
        CHECK(gdl_texpack_find(p, 0) == NULL && gdl_texpack_find(p, 1) == NULL);
        CHECK(gdl_texpack_find(p, 3) == NULL && gdl_texpack_find(p, 0x8FFFFFFFFFFFFFFFull) == NULL);
        CHECK(gdl_texpack_find(p, 0x9000000000000001ull) == NULL);
        CHECK(gdl_texpack_find(p, 0xFFFFFFFFFFFFFFFFull) == NULL);
        CHECK(gdl_texpack_entry_at(p, count - 1) != NULL && gdl_texpack_entry_at(p, count) == NULL);
        gdl_texpack_close(p);
    }
}

/* ---- levels ---- */

static uint32_t all_levels(int format, int w, int h)
{
    uint32_t n = 0;
    int l, levels = gdl_texpack_level_count(w, h);

    for (l = 0; l < levels; l++) {
        n += gdl_texpack_level_size(format, w, h);
        w = w > 1 ? w / 2 : 1;
        h = h > 1 ? h / 2 : 1;
    }
    CHECK(w == 1 && h == 1);
    return n;
}

static void test_levels(void)
{
    static const struct {
        int w, h, levels;
        uint32_t bc7, rgba; /* every level */
    } t[] = {
        {1, 1, 1, 16, 4},
        {4, 1, 3, 48, 4 * (4 + 2 + 1)},
        {1, 8, 4, 16 * (2 + 1 + 1 + 1), 4 * (8 + 4 + 2 + 1)},
        {5, 3, 3, 16 * (2 + 1 + 1), 4 * (15 + 2 + 1)},
        {6, 6, 3, 16 * (4 + 1 + 1), 4 * (36 + 9 + 1)},
        {64, 32, 7, 16 * (128 + 32 + 8 + 2 + 1 + 1 + 1), 4 * (2048 + 512 + 128 + 32 + 8 + 2 + 1)},
        {100, 60, 7, 16 * (25 * 15 + 13 * 8 + 7 * 4 + 3 * 2 + 2 + 1 + 1), 4 * (6000 + 1500 + 375 + 84 + 18 + 3 + 1)},
        {2048, 2048, 12, 5592432, 22369620},
    };
    size_t i;

    CHECK(gdl_texpack_level_size(GDL_TEXPACK_BC7, 5, 3) == 32);
    CHECK(gdl_texpack_level_size(GDL_TEXPACK_BC7, 4, 4) == 16);
    CHECK(gdl_texpack_level_size(GDL_TEXPACK_BC7, 4, 5) == 32);
    CHECK(gdl_texpack_level_size(GDL_TEXPACK_RGBA8, 5, 3) == 60);
    for (i = 0; i < sizeof t / sizeof t[0]; i++) {
        CHECK_EQ(gdl_texpack_level_count(t[i].w, t[i].h), t[i].levels);
        CHECK_EQ(all_levels(GDL_TEXPACK_BC7, t[i].w, t[i].h), t[i].bc7);
        CHECK_EQ(all_levels(GDL_TEXPACK_RGBA8, t[i].w, t[i].h), t[i].rgba);
    }
}

/* ---- BC7 on a GPU without it ---- */

static void put_bits(unsigned char *blk, int *at, unsigned v, int bits)
{
    for (; bits > 0; bits--, v >>= 1, (*at)++)
        if (v & 1)
            blk[*at / 8] |= (unsigned char)(1 << (*at % 8));
}

/* A BC7 block of two colours, exactly (mode 6): even is where bit i of
 * odd_at is clear, odd where it is set. A mode 6 colour's four channels
 * share their lowest bit, 0 in even and 1 in odd, and texel 0 is even. */
static void bc7_two_colours(unsigned char *blk, const unsigned char *even, const unsigned char *odd, unsigned odd_at)
{
    int at = 0, i;

    memset(blk, 0, 16);
    put_bits(blk, &at, 0x40, 7);
    for (i = 0; i < 4; i++) {
        put_bits(blk, &at, even[i] >> 1, 7);
        put_bits(blk, &at, odd[i] >> 1, 7);
    }
    put_bits(blk, &at, 0, 1);
    put_bits(blk, &at, 1, 1);
    for (i = 0; i < 16; i++)
        put_bits(blk, &at, (odd_at >> i) & 1 ? 15 : 0, i ? 4 : 3);
}

static const unsigned char even_px[4] = {200, 40, 10, 128}, odd_px[4] = {31, 201, 255, 255};

/* The Mac's OpenGL and older GPUs draw a pack this way: every texel in its
 * place, and what a block holds past the texture's edge left out. */
static void test_bc7_to_rgba(void)
{
    static const unsigned char zero[4] = {0, 0, 0, 0};
    unsigned char blk[4 * 16], out[8 * 8 * 4 + 4];
    int x, y;

    bc7_two_colours(blk, even_px, odd_px, 0xFA5A); /* rows: .X.X  X.X.  .X.X  XXXX */
    bc7_two_colours(blk + 16, odd_px, odd_px, 0);
    /* 5x3: two blocks, the second one texel wide here. */
    memset(out, 0xEE, sizeof out);
    bc7_two_colours(blk + 16, even_px, odd_px, 0xFFFE & ~0x0100u); /* its first column: . X . X */
    gdl_texpack_bc7_to_rgba(blk, 5, 3, out);
    for (y = 0; y < 3; y++)
        for (x = 0; x < 5; x++) {
            static const char *const want[3] = {".X.X.", "X.X.X", ".X.X."};
            CHECK(memcmp(out + (y * 5 + x) * 4, want[y][x] == 'X' ? odd_px : even_px, 4) == 0);
        }
    CHECK(out[5 * 3 * 4] == 0xEE); /* nothing written past the texture */
    /* 8x8: the blocks go left to right, then down. */
    for (x = 0; x < 4; x++) {
        unsigned char c[4];
        memcpy(c, even_px, 4);
        c[0] = (unsigned char)(x * 50);
        bc7_two_colours(blk + x * 16, c, odd_px, 0);
    }
    gdl_texpack_bc7_to_rgba(blk, 8, 8, out);
    CHECK(out[0] == 0 && out[7 * 4] == 50 && out[7 * 8 * 4] == 100 && out[(7 * 8 + 7) * 4] == 150);
    /* A block that isn't BC7 (a damaged pack) is see-through, not junk. */
    memset(blk, 0, 16);
    gdl_texpack_bc7_to_rgba(blk, 1, 1, out);
    CHECK(memcmp(out, zero, 4) == 0);
}

/* ---- which pack the game opens ---- */

/* As a new run of the game: nothing looked for yet. */
static void hd_forget(void)
{
    gdl_texpack_close(HD.pack);
    free(HD.buf);
    free(HD.rgba);
    free(HD.dumped);
    memset(&HD, 0, sizeof HD);
    SDL_AtomicSet(&PFQ.pack, 0);
}

/* gdl.ini with this hd_textures (NULL: a file without the line). */
static void settings(const char *hd_textures)
{
    char text[GDL_PATH_MAX + 128];

    snprintf(text, sizeof text, "[settings]\nversion = 8\n[video]\n%s%s\n", hd_textures ? "hd_textures = " : "",
             hd_textures ? hd_textures : "");
    test_write(ini_path, text, strlen(text));
    gdl_config_load();
    hd_forget();
}

/* The scale of the pack the game opened (each here has its own), or 0. */
static int opened(void)
{
    hd_open();
    CHECK(HD.tried);
    CHECK(SDL_AtomicGet(&PFQ.pack) == (HD.pack != NULL));
    return HD.pack ? (int)gdl_texpack_header(HD.pack)->scale : 0;
}

static int gl_max_size = 16384;

static void GDL_GLAPI fake_get_integer(GLenum name, GLint *v)
{
    CHECK(name == GL_MAX_TEXTURE_SIZE);
    *v = gl_max_size;
}

static void write_pack_scale(const char *path, uint32_t scale)
{
    Bytes o;

    o.n = 0;
    put_header(&o, 1, 1, scale, 32 + 16);
    put_fill(&o, 0, 16);
    put_entry(&o, 7, 4, 4, 1, GDL_TEXPACK_BC7, 32, 16);
    test_write(path, o.b, o.n);
}

static void test_which_pack(void)
{
    char other[GDL_PATH_MAX + 32], path[GDL_PATH_MAX + 32];

    snprintf(other, sizeof other, "%s/my packs/mine.gtp", test_root);
    write_pack_scale(user_pack, 4);
    write_pack_scale(other, 2);
    /* auto, and a file without the setting: the one next to gdl.ini. */
    settings("auto");
    CHECK(!gdl_hd_textures_off());
    CHECK(hd_pack_there());
    CHECK(opened() == 4);
    CHECK(hd_pack_there());
    settings("AUTO");
    CHECK(opened() == 4);
    settings(NULL);
    CHECK(opened() == 4);
    settings("");
    CHECK(opened() == 4);
    /* off: none, but Options > Graphics still offers to turn it on. */
    settings("off");
    CHECK(gdl_hd_textures_off());
    CHECK(opened() == 0);
    CHECK(gdl_hd_textures_off() && hd_pack_there());
    settings("Off");
    CHECK(opened() == 0 && HD.off);
    /* A path: that pack, not the one next to gdl.ini. */
    settings(other);
    CHECK(!gdl_hd_textures_off() && hd_pack_there());
    CHECK(opened() == 2);
    /* A path with no pack at it: the game's own textures, and not the
     * other pack in its place; the setting names one. */
    snprintf(other, sizeof other, "%s/my packs/gone.gtp", test_root);
    settings(other);
    CHECK(!hd_pack_there());
    CHECK(opened() == 0);
    CHECK(!hd_pack_there() && !gdl_hd_textures_off());
    settings(ini_path);
    CHECK(opened() == 0); /* a file that isn't a pack */
    /* The environment wins over gdl.ini. */
    test_setenv("GDL_HD_TEXTURES", "off");
    settings("auto");
    CHECK(opened() == 0 && HD.off);
    test_setenv("GDL_HD_TEXTURES", "");
    /* A pack that broke, then none at all: the game goes on without. */
    test_write(user_pack, "GDLHDTX1", 8);
    settings("auto");
    CHECK(opened() == 0);
    CHECK(!hd_pack_there());
    remove(user_pack);
    settings("auto");
    CHECK(!hd_pack_there());
    CHECK(opened() == 0);
    CHECK(!hd_pack_there());
    /* A headless run with no gdl.ini finds one only by its path. */
    test_setenv("GDL_CONFIG", "");
    gdl_config_load();
    hd_forget();
    CHECK(gdl_config_path()[0] == 0 && opened() == 0 && !hd_pack_there());
    write_pack_scale(pack_path, 2);
    test_setenv("GDL_HD_TEXTURES", pack_path);
    hd_forget();
    CHECK(opened() == 2);
    test_setenv("GDL_HD_TEXTURES", "");
    /* A folder too long for the name is no pack, not another file's name;
     * and gdl.ini's path with Windows' own separators. */
    test_setenv("GDL_CONFIG", ini_path);
    gdl_config_load();
    CHECK(!hd_user_pack(path, strlen(user_pack)));
    CHECK(hd_user_pack(path, sizeof path) && strcmp(path, user_pack) == 0);
    snprintf(path, sizeof path, "%s/user\\gdl.ini", test_root);
    snprintf(other, sizeof other, "%s/user\\hd-textures.gtp", test_root);
    test_setenv("GDL_CONFIG", path);
    gdl_config_load();
    CHECK(hd_user_pack(path, sizeof path) && strcmp(path, other) == 0);
    test_setenv("GDL_CONFIG", ini_path);
    hd_forget();
}

/* ---- drawing from the pack ---- */

typedef struct {
    char fn; /* c compressed, t plain, s storage, u its levels, m the last level, g made, d deleted */
    int level, w, h, size;
    unsigned char first, last; /* of the data */
} GlCall;

static GlCall gl[64];
static int ngl, gl_has_bc7 = 1;
static GLenum gl_error;
static GLuint gl_names;

static void gl_note(char fn, int level, int w, int h, int size, const void *data)
{
    const unsigned char *d = (const unsigned char *)data;
    GlCall *c = &gl[ngl < 63 ? ngl++ : 63];

    c->fn = fn;
    c->level = level;
    c->w = w;
    c->h = h;
    c->size = size;
    c->first = d && size ? d[0] : 0;
    c->last = d && size ? d[size - 1] : 0;
}

static GLenum GDL_GLAPI fake_get_error(void)
{
    GLenum e = gl_error;
    gl_error = GL_NO_ERROR;
    return e;
}

static void GDL_GLAPI fake_compressed(GLenum target, GLint level, GLenum fmt, GLsizei w, GLsizei h, GLint b,
                                      GLsizei size, const void *p)
{
    CHECK(target == GL_TEXTURE_2D && fmt == GL_COMPRESSED_RGBA_BPTC_UNORM && b == 0);
    gl_note('c', level, w, h, size, p);
    if (!gl_has_bc7)
        gl_error = 0x0500; /* GL_INVALID_ENUM */
}

static void GDL_GLAPI fake_plain(GLenum target, GLint level, GLint ifmt, GLsizei w, GLsizei h, GLint b, GLenum fmt,
                                 GLenum type, const void *p)
{
    CHECK(target == GL_TEXTURE_2D && ifmt == GL_RGBA8 && b == 0 && fmt == GL_RGBA && type == GL_UNSIGNED_BYTE);
    gl_note('t', level, w, h, w * h * 4, p);
}

static void GDL_GLAPI fake_storage(GLenum target, GLsizei levels, GLenum fmt, GLsizei w, GLsizei h)
{
    CHECK(target == GL_TEXTURE_2D && fmt == GL_COMPRESSED_RGBA_BPTC_UNORM);
    gl_note('s', levels, w, h, 0, NULL);
}

static void GDL_GLAPI fake_sub(GLenum target, GLint level, GLint x, GLint y, GLsizei w, GLsizei h, GLenum fmt,
                               GLsizei size, const void *p)
{
    CHECK(target == GL_TEXTURE_2D && x == 0 && y == 0 && fmt == GL_COMPRESSED_RGBA_BPTC_UNORM);
    gl_note('u', level, w, h, size, p);
}

static void GDL_GLAPI fake_parameter(GLenum target, GLenum name, GLint v)
{
    (void)target;
    if (name == GL_TEXTURE_MAX_LEVEL)
        gl_note('m', v, 0, 0, 0, NULL);
}

static void GDL_GLAPI fake_bind(GLenum target, GLuint t)
{
    (void)target;
    (void)t;
}

static void GDL_GLAPI fake_gen(GLsizei n, GLuint *t)
{
    (void)n;
    *t = ++gl_names;
    gl_note('g', 0, 0, 0, 0, NULL);
}

static void GDL_GLAPI fake_delete(GLsizei n, const GLuint *t)
{
    (void)n;
    (void)t;
    gl_note('d', 0, 0, 0, 0, NULL);
}

/* The calls made since the last look, as their letters. */
static const char *gl_calls(void)
{
    static char s[65];
    int i;

    for (i = 0; i < ngl; i++)
        s[i] = gl[i].fn;
    s[ngl] = 0;
    ngl = 0;
    return s;
}

/* One of the game's textures, w x h, each seed a different picture. */
static GdlTexture *game_texture(int w, int h, int seed, uint64_t *key)
{
    GdlTexture *t = gdl_texture_create((UINT)w, (UINT)h, 1, 0, D3DFMT_LIN_A8R8G8B8);
    unsigned char *px = (unsigned char *)malloc((size_t)w * h * 4);
    int i;

    if (!t || !px) {
        fprintf(stderr, "no texture\n");
        exit(1);
    }
    for (i = 0; i < w * h; i++) {
        unsigned char *d = t->mem + (i / w) * t->level_pitch[0] + (i % w) * 4;
        px[i * 4] = d[2] = (unsigned char)(i + seed);
        px[i * 4 + 1] = d[1] = (unsigned char)(i * 3);
        px[i * 4 + 2] = d[0] = (unsigned char)(i >> 4);
        px[i * 4 + 3] = d[3] = 255;
    }
    *key = gdl_texpack_key(px, w, h);
    free(px);
    return t;
}

/* The levels of a w x h BC7 texture, each filled with its number + 1. */
static uint32_t put_levels(Bytes *o, int w, int h)
{
    size_t at = o->n;
    int l, levels = gdl_texpack_level_count(w, h);

    for (l = 0; l < levels; l++) {
        put_fill(o, l + 1, gdl_texpack_level_size(GDL_TEXPACK_BC7, w, h));
        w = w > 1 ? w / 2 : 1;
        h = h > 1 ? h / 2 : 1;
    }
    return (uint32_t)(o->n - at);
}

/* The game's own texture as it goes up without a pack: one level, its own
 * size. */
static void check_own(GdlTexture *t)
{
    int first;

    ngl = 0;
    upload_texture_body(t, NULL);
    for (first = 0; first < ngl && gl[first].fn != 't'; first++) {
    }
    CHECK(first < ngl && gl[first].level == 0 && gl[first].w == t->width && gl[first].h == t->height);
    CHECK(gl[first].first == t->mem[2]); /* red, from A8R8G8B8 */
    CHECK(ngl > 0 && gl[ngl - 1].fn == 'm' && gl[ngl - 1].level == 0);
    CHECK(!t->hd && t->hd_bytes == 0 && !t->dirty);
    CHECK(strchr(gl_calls(), 'c') == NULL);
}

static void test_drawing(void)
{
    uint64_t key[8], keys[7];
    GdlTexture *t[8];
    Bytes o;
    uint32_t size, i, j;
    uint64_t at, plain;

    gdl_glf.GetError = fake_get_error;
    gdl_glf.CompressedTexImage2D = fake_compressed;
    gdl_glf.TexImage2D = fake_plain;
    gdl_glf.TexParameteri = fake_parameter;
    gdl_glf.BindTexture = fake_bind;
    gdl_glf.GenTextures = fake_gen;
    gdl_glf.DeleteTextures = fake_delete;

    for (i = 0; i < 8; i++)
        t[i] = game_texture(16, 8, (int)i * 5 + 1, &key[i]);
    /* A pack that has textures 0 to 6, one good and the others each broken
     * in its own way, in key order as the launcher sorts them. */
    memcpy(keys, key, sizeof keys);
    for (i = 0; i < 7; i++)
        for (j = i + 1; j < 7; j++)
            if (keys[j] < keys[i]) {
                uint64_t k = keys[i];
                keys[i] = keys[j];
                keys[j] = k;
            }
    o.n = 0;
    put_header(&o, 1, 7, 4, 0);
    at = o.n;
    size = put_levels(&o, 64, 32);
    CHECK_EQ(size, 2768);
    plain = o.n; /* a 16x32 one: 16x32 and 8x16 are its first two levels */
    put_fill(&o, 1, 16 * 32 * 4);
    put_fill(&o, 2, 8 * 16 * 4);
    put_fill(&o, 3, 4 * 8 * 4 + 2 * 4 * 4 + 1 * 2 * 4 + 1 * 1 * 4);
    for (i = 0; i < 8; i++) /* where the index is, now that it is known */
        o.b[24 + i] = (unsigned char)((uint64_t)o.n >> (8 * i));
    for (i = 0; i < 7; i++) {
        for (j = 0; keys[i] != key[j]; j++) {
        }
        switch (j) {
        case 0: put_entry(&o, key[j], 64, 32, 7, GDL_TEXPACK_BC7, at, size); break;
        case 1: put_entry(&o, key[j], 64, 32, 7, GDL_TEXPACK_BC7, 1 << 20, size); break; /* past the end */
        case 2: put_entry(&o, key[j], 64, 32, 0, GDL_TEXPACK_BC7, at, size); break;      /* no levels */
        case 3: put_entry(&o, key[j], 64, 32, 200, GDL_TEXPACK_BC7, at, size); break;
        case 4: put_entry(&o, key[j], 64, 32, 7, GDL_TEXPACK_BC7, at, 2047); break; /* not even its first level */
        case 5: put_entry(&o, key[j], 64, 32, 7, GDL_TEXPACK_BC7, at, 2048 + 512 + 100); break; /* two of seven */
        default: put_entry(&o, key[j], 16, 32, 6, GDL_TEXPACK_RGBA8, plain, 2732); break;
        }
    }
    test_write(user_pack, o.b, o.n);
    settings("auto");

    /* In the pack: its levels, largest first, each its own bytes; an old
     * GL error is not taken for a GPU without BC7. */
    ngl = 0;
    gl_error = 0x0502;
    upload_texture_body(t[0], NULL);
    CHECK_EQ(ngl, 9);
    CHECK(gl[0].fn == 'g');
    for (i = 0; i < 7; i++) {
        const GlCall *c = &gl[1 + i];
        int w = 64 >> i, h = 32 >> i;
        w = w ? w : 1;
        h = h ? h : 1;
        CHECK(c->fn == 'c' && c->level == (int)i && c->w == w && c->h == h);
        CHECK(c->size == (int)gdl_texpack_level_size(GDL_TEXPACK_BC7, w, h));
        CHECK(c->first == i + 1 && c->last == i + 1);
    }
    CHECK(gl[8].fn == 'm' && gl[8].level == 6);
    CHECK(HD.bc7 == 1 && t[0]->hd && !t[0]->dirty && HD.gpu_bytes == size);
    gl_calls();

    /* Not in it, or in it but broken: the game's own. */
    check_own(t[7]);
    for (i = 1; i <= 5; i++)
        check_own(t[i]);
    CHECK(HD.gpu_bytes == size && HD.used == 1);
    /* An RGBA8 pack goes up as it is. */
    upload_texture_body(t[6], NULL);
    CHECK(gl[1].fn == 't' && gl[1].w == 16 && gl[1].h == 32 && gl[1].first == 1 && gl[1].last == 1);
    CHECK(gl[2].w == 8 && gl[2].h == 16 && gl[2].first == 2);
    gl_calls();
    /* Uploaded again (a palette animation), it is counted once. */
    upload_texture_body(t[0], NULL);
    CHECK(strcmp(gl_calls(), "cccccccm") == 0);
    CHECK(HD.gpu_bytes == size + t[6]->hd_bytes);

    /* With immutable storage a texture can't be given its levels a second
     * time: uploaded again it is made anew, and from then on level by
     * level, not made anew each time. */
    hd_forget();
    for (i = 0; i < 8; i++)
        t[i]->hd_bytes = 0;
    hd_open();
    HD.storage = 1;
    HD.tex_storage = fake_storage;
    HD.ctex_sub = fake_sub;
    HD.bc7 = 1;
    upload_texture_body(t[0], NULL);
    CHECK(gl[0].fn == 's' && gl[0].level == 7 && gl[0].w == 64 && gl[0].h == 32);
    CHECK(gl[7].fn == 'u' && gl[7].level == 6 && gl[7].w == 1 && gl[7].size == 16 && gl[7].first == 7);
    CHECK(strcmp(gl_calls(), "suuuuuuum") == 0);
    upload_texture_body(t[0], NULL);
    CHECK(strcmp(gl_calls(), "dgcccccccm") == 0);
    upload_texture_body(t[0], NULL);
    CHECK(strcmp(gl_calls(), "cccccccm") == 0);
    CHECK(HD.gpu_bytes == size);

    /* A GPU without BC7: found out at the first, and every level decoded. */
    hd_forget();
    t[0]->hd_bytes = 0;
    gl_has_bc7 = 0;
    upload_texture_body(t[0], NULL);
    CHECK(HD.bc7 == -1);
    CHECK(gl[0].fn == 'c' && gl[1].fn == 't' && gl[1].w == 64 && gl[1].h == 32 && gl[1].level == 0);
    CHECK(strcmp(gl_calls(), "ctttttttm") == 0);
    upload_texture_body(t[0], NULL);
    CHECK(strcmp(gl_calls(), "tttttttm") == 0);
    gl_has_bc7 = 1;

    /* One that is larger than the GPU takes. */
    hd_forget();
    t[0]->hd_bytes = 0;
    gl_max_size = 32;
    check_own(t[0]);
    gl_max_size = 16384;

    /* Off, with the pack there: all the game's own. */
    settings("off");
    t[0]->hd_bytes = 0;
    check_own(t[0]);
    for (i = 0; i < 8; i++) {
        t[i]->hd_bytes = 0;
        gdl_texture_destroy(t[i]);
    }
    hd_forget();
}

/* ---- the pack read ahead of the uploads ---- */

/* An upload on its way to the render thread, as the game's thread posts it
 * (maybe_post_upload): with a copy of the texture's bits behind it. */
static RtUpload *post(GdlTexture *t, const GdlPalette *pal)
{
    RtUpload *c = (RtUpload *)calloc(1, sizeof(RtUpload) + t->level_size[0]);

    if (!c)
        exit(1);
    c->t = t;
    c->have_pal = pal != NULL;
    if (pal)
        c->pal = *pal;
    c->bytes = t->level_size[0];
    memcpy(c + 1, t->mem, t->level_size[0]);
    pf_post(c);
    return c;
}

/* Waits until the helper has been through these, which is soon. */
static void all_read(RtUpload *const *c, int n)
{
    int i, tries = 0;

    for (i = 0; i < n; i++)
        while (c[i]->pf && SDL_AtomicGet(&PF[c[i]->pf - 1].state) != PF_READY && tries++ < 20000)
            SDL_Delay(1);
    CHECK(tries < 20000);
}

/* The render thread's turn at it: the byte the pack's picture is made of,
 * or 0 for the game's own. */
static int goes_up(RtUpload *c)
{
    int i, got = -1;

    ngl = 0;
    rt_upload(c);
    for (i = 0; i < ngl; i++)
        if (gl[i].level == 0 && (gl[i].fn == 'c' || gl[i].fn == 't'))
            got = gl[i].fn == 'c' ? gl[i].first : 0;
    free(c);
    return got;
}

/* While a level loads, a helper reads each texture's picture before the
 * render thread needs it. Whichever of them gets to a texture first, the
 * one drawn is that texture's own, and the memory read ahead is given back:
 * the helper waits for that at 48 MB, and the render thread for the helper. */
static void test_read_ahead(void)
{
    enum { N = 300 }; /* more than there are slots for (PF_SLOTS) */
    static const int want[5] = {0x11, 0x22, 0x33, 0, 0};
    uint64_t key[5], keys[4], at;
    uint32_t px[16 * 8], size = 0;
    GdlTexture *t[5];
    GdlPalette pal;
    RtUpload *c[N];
    PfSlot *sl;
    Bytes o;
    int i, j, bad = 0;

    for (i = 0; i < 5; i++)
        t[i] = i == 2 ? gdl_texture_create(16, 8, 1, 0, D3DFMT_P8) : game_texture(16, 8, i * 5 + 1, &key[i]);
    memset(&pal, 0, sizeof pal);
    pal.count = 256;
    for (i = 0; i < 256; i++)
        pal.colors[i] = 0xFF000000u | (uint32_t)i * 0x010203u;
    for (i = 0; i < 16 * 8; i++)
        t[2]->mem[i] = (unsigned char)(i * 2 + 1);
    CHECK(gdl_texfmt_decode(t[2]->fmt, t[2]->mem, 16, 8, t[2]->level_pitch[0], pal.colors, px) == 0);
    key[2] = gdl_texpack_key(px, 16, 8);
    /* A pack with the first four; the fourth is said to be past the end. */
    memcpy(keys, key, sizeof keys);
    for (i = 0; i < 4; i++)
        for (j = i + 1; j < 4; j++)
            if (keys[j] < keys[i]) {
                uint64_t k = keys[i];
                keys[i] = keys[j];
                keys[j] = k;
            }
    size = 64 * 32;
    o.n = 0;
    put_header(&o, 1, 4, 4, 32 + 3 * (uint64_t)size);
    at = o.n;
    for (i = 0; i < 3; i++)
        put_fill(&o, want[i], size);
    for (i = 0; i < 4; i++) {
        for (j = 0; keys[i] != key[j]; j++) {
        }
        put_entry(&o, key[j], 64, 32, 1, GDL_TEXPACK_BC7, j < 3 ? at + (uint64_t)j * size : 1 << 20, size);
    }
    test_write(user_pack, o.b, o.n);
    settings("auto");
    hd_open();
    CHECK(HD.pack != NULL);

    /* The render thread there first, before the helper has seen any. */
    PFQ.state = 1;
    PFQ.go = SDL_CreateSemaphore(0);
    for (i = 0; i < 5; i++)
        c[i] = post(t[i], i == 2 ? &pal : NULL);
    for (i = 0; i < 5; i++)
        CHECK_EQ(goes_up(c[i]), want[i]);
    CHECK(HD.prefetched == 0 && HD.rbytes == 3 * size);
    SDL_DestroySemaphore(PFQ.go);
    PFQ.state = 0;

    /* The helper first, past those five. The game writes the same textures
     * again meanwhile; what was posted counts. */
    CHECK(pf_on());
    for (i = 0; i < N; i++)
        c[i] = post(t[i % 5], i % 5 == 2 ? &pal : NULL);
    for (i = 0; i < 5; i++)
        t[i]->mem[0] ^= 0x55;
    all_read(c, N);
    CHECK(c[PF_SLOTS - 1]->pf && !c[PF_SLOTS]->pf);
    for (i = 0; i < PF_SLOTS; i++)
        bad += goes_up(c[i]) != want[i % 5];
    CHECK_EQ(bad, 0);
    CHECK(HD.prefetched == PF_SLOTS / 5 * 3 + 1 && HD.rbytes == 3 * size); /* nothing read twice */
    CHECK_EQ(SDL_AtomicGet(&PFQ.bytes), 0);
    for (; i < N; i++) /* those there was no slot for */
        bad += goes_up(c[i]) != want[i % 5];
    CHECK_EQ(bad, 0);
    for (i = 0; i < 5; i++)
        t[i]->mem[0] ^= 0x55;

    /* Past those as well, and an answer for another picture isn't used. */
    c[0] = post(t[0], NULL);
    all_read(c, 1);
    CHECK(c[0]->pf != 0);
    if (c[0]->pf) {
        sl = &PF[c[0]->pf - 1];
        CHECK(sl->buf && sl->key == key[0]);
        sl->key = key[1];
        if (sl->buf)
            memset(sl->buf, want[1], size);
    }
    CHECK_EQ(goes_up(c[0]), want[0]);
    CHECK_EQ(SDL_AtomicGet(&PFQ.bytes), 0);

    /* The end of the game; and no helper where there is no pack to read. */
    gdl_glb_stop();
    CHECK(!PFQ.th && !pf_on());
    SDL_DestroySemaphore(PFQ.go);
    SDL_DestroyMutex(PFQ.rd);
    memset(&PFQ, 0, sizeof PFQ);
    settings("off");
    CHECK(!pf_on() && !PFQ.th);
    memset(&PFQ, 0, sizeof PFQ);
    for (i = 0; i < 5; i++) {
        t[i]->hd_bytes = 0;
        gdl_texture_destroy(t[i]);
    }
    hd_forget();
}

/* GDL_TEX_DUMP names each texture by its key, the name a modder's choices
 * file takes, and writes it once, pack or no pack. */
static void test_dump(void)
{
    char dir[GDL_PATH_MAX + 32], path[GDL_PATH_MAX + 96];
    unsigned char b[18 + 16 * 8 * 4 + 1];
    GdlTexture *t;
    uint64_t key;
    FILE *f;

    remove(user_pack);
    snprintf(dir, sizeof dir, "%s/dump", test_root);
    gdl_host_mkdirs(dir);
    test_setenv("GDL_TEX_DUMP", dir);
    settings("auto");
    t = game_texture(16, 8, 77, &key);
    check_own(t);
    snprintf(path, sizeof path, "%s/%016llx_16x8_LIN_A8R8G8B8.tga", dir, (unsigned long long)key);
    f = fopen(path, "rb");
    CHECK(f != NULL);
    if (f) {
        CHECK(fread(b, 1, sizeof b, f) == 18 + 16 * 8 * 4);
        CHECK(b[2] == 2 && b[12] == 16 && b[14] == 8 && b[16] == 32);
        CHECK(b[18] == 0 && b[19] == 0 && b[20] == 77 && b[21] == 255); /* blue first */
        fclose(f);
        remove(path);
    }
    check_own(t);
    CHECK((f = fopen(path, "rb")) == NULL);
    if (f)
        fclose(f);
    gdl_texture_destroy(t);
    test_setenv("GDL_TEX_DUMP", "");
    hd_forget();
}

int main(void)
{
    char dir[GDL_PATH_MAX + 32];

    test_make_root("texpack");
    snprintf(dir, sizeof dir, "%s/user", test_root);
    gdl_host_mkdirs(dir);
    snprintf(dir, sizeof dir, "%s/my packs", test_root);
    gdl_host_mkdirs(dir);
    snprintf(pack_path, sizeof pack_path, "%s/a.gtp", test_root);
    snprintf(user_pack, sizeof user_pack, "%s/user/hd-textures.gtp", test_root);
    snprintf(ini_path, sizeof ini_path, "%s/user/gdl.ini", test_root);
    test_setenv("GDL_HEADLESS", "1");
    test_setenv("GDL_CONFIG", ini_path);
    test_setenv("GDL_HD_TEXTURES", "");
    test_setenv("GDL_HD_STORAGE", "");
    test_setenv("GDL_HD_PREFETCH", "");
    test_setenv("GDL_TEX_DUMP", "");

    gdl_glf.GetIntegerv = fake_get_integer;

    test_key();
    test_layout();
    test_refused();
    test_read_past_the_end();
    test_find();
    test_levels();
    test_bc7_to_rgba();
    test_which_pack();
    test_drawing();
    test_read_ahead();
    test_dump();

    gdl_host_remove_tree(test_root);
    return check_result("texpack");
}
