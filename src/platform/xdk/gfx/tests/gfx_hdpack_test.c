/* HD texture packs that are damaged, cut short or made by something else
 * (docs/hd-textures.md): the game must draw its own texture for each one it
 * can't use, never a black one, and never read past the pack's bytes.
 *
 *     gfx_hdpack_test FILE
 *
 * FILE is where the made-up packs are written. First the reader alone, then
 * textures drawn through the D3D layer with a pack that has good and bad
 * entries (skipped when no GL 3.3 core context can be made). */
#include "d3d_internal.h"
#include "gdl_gl.h"
#include "gdl_platform.h"
#include "gdl_texpack.h"

#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define W 64
#define H 64

static int failures;
#define CHECK(c, what)                                                                     \
    do {                                                                                   \
        if (!(c)) {                                                                        \
            fprintf(stderr, "%s:%d: CHECK failed: %s (%s)\n", __FILE__, __LINE__, #c, what); \
            failures++;                                                                    \
        }                                                                                  \
    } while (0)

/* The pack's textures are magenta; the game's are shades of green. */
#define PACK_RGB 0xFF00FF

typedef struct {
    const char *what;
    int good;
    int w, h, levels, format;
    long long offset; /* -1: where its bytes are */
    long long size;   /* -1: its levels' */
} Case;

static const Case cases[] = {
    {"16x16, every level", 1, 16, 16, 5, GDL_TEXPACK_RGBA8, -1, -1},
    {"16x16, its first three levels", 1, 16, 16, 3, GDL_TEXPACK_RGBA8, -1, -1},
    {"16x16 BC7", 1, 16, 16, 5, GDL_TEXPACK_BC7, -1, -1},
    {"16x4", 1, 16, 4, 5, GDL_TEXPACK_RGBA8, -1, -1},
    {"no levels", 0, 16, 16, 0, GDL_TEXPACK_RGBA8, -1, 1024},
    {"more levels than there are", 0, 16, 16, 6, GDL_TEXPACK_RGBA8, -1, -1},
    {"sixteen levels of BC7", 0, 16, 16, 16, GDL_TEXPACK_BC7, -1, -1},
    {"255 levels", 0, 16, 16, 255, GDL_TEXPACK_RGBA8, -1, -1},
    {"no width", 0, 0, 16, 5, GDL_TEXPACK_RGBA8, -1, 1024},
    {"no height", 0, 16, 0, 5, GDL_TEXPACK_BC7, -1, 1024},
    {"a format this version doesn't know", 0, 16, 16, 5, 7, -1, 1364},
    {"fewer bytes than its levels", 0, 16, 16, 5, GDL_TEXPACK_RGBA8, -1, 1000},
    {"the first level's bytes only", 0, 16, 16, 5, GDL_TEXPACK_RGBA8, -1, 1024},
    {"no bytes", 0, 16, 16, 5, GDL_TEXPACK_BC7, -1, 0},
    {"more bytes than its levels", 0, 16, 16, 5, GDL_TEXPACK_RGBA8, -1, 0xFFFFFFFFLL},
    {"32768x32768, which is 0 in 32 bits", 0, 32768, 32768, 1, GDL_TEXPACK_RGBA8, -1, 0},
    {"65535x65535 BC7, which is 0 in 32 bits", 0, 65535, 65535, 1, GDL_TEXPACK_BC7, -1, 0},
    {"16384x16384 with a few bytes", 0, 16384, 16384, 15, GDL_TEXPACK_BC7, -1, 4096},
    {"bytes past the end of the file", 0, 16, 16, 5, GDL_TEXPACK_RGBA8, 1LL << 30, -1},
    {"bytes at an offset past 2^63", 0, 16, 16, 5, GDL_TEXPACK_RGBA8, -1000, -1},
    {"bytes in the header", 0, 16, 16, 5, GDL_TEXPACK_RGBA8, 0, -1},
};
#define NCASES ((int)(sizeof cases / sizeof cases[0]))

/* The game's 4x4 texture for case i, one colour. */
static uint32_t game_rgb(int i)
{
    return (uint32_t)(0x40 + i * 6) << 8 | (uint32_t)i;
}

static uint64_t game_key(int i)
{
    uint8_t rgba[4 * 4 * 4];
    int k;

    for (k = 0; k < 16; k++) {
        rgba[k * 4] = (uint8_t)(game_rgb(i) >> 16);
        rgba[k * 4 + 1] = (uint8_t)(game_rgb(i) >> 8);
        rgba[k * 4 + 2] = (uint8_t)game_rgb(i);
        rgba[k * 4 + 3] = 0xFF;
    }
    return gdl_texpack_key(rgba, 4, 4);
}

static int by_key(const void *a, const void *b)
{
    uint64_t x = ((const GdlTexPackEntry *)a)->key, y = ((const GdlTexPackEntry *)b)->key;
    return x < y ? -1 : x > y;
}

/* One BC7 block, all magenta, alpha 255: mode 5 (bit 5 set), no rotation,
 * both colour endpoints (127, 0, 127) in 7 bits, both alphas 255, every
 * index 0. */
static void bc7_magenta(uint8_t *b)
{
    static const struct {
        unsigned v;
        int bits;
    } f[] = {{0x20, 6}, {0, 2}, {127, 7}, {127, 7}, {0, 7}, {0, 7}, {127, 7}, {127, 7}, {255, 8}, {255, 8}};
    int i, k, at = 0;

    memset(b, 0, 16);
    for (i = 0; i < (int)(sizeof f / sizeof f[0]); i++)
        for (k = 0; k < f[i].bits; k++, at++)
            if (f[i].v >> k & 1)
                b[at / 8] |= (uint8_t)(1 << (at % 8));
}

#define SLOT 2048 /* each case's bytes in the file */

/* The pack with every case (or only the good ones), into buf; its size. */
static size_t make_pack(uint8_t *buf, int only_good)
{
    GdlTexPackHeader h;
    GdlTexPackEntry e[NCASES];
    size_t at = sizeof h;
    int i, k, n = 0;

    memset(&h, 0, sizeof h);
    memcpy(h.magic, GDL_TEXPACK_MAGIC, 8);
    h.version = GDL_TEXPACK_VERSION;
    h.scale = 4;
    for (i = 0; i < NCASES; i++) {
        const Case *c = &cases[i];
        long long size = 0;
        int w = c->w, hh = c->h;

        if (only_good && !c->good)
            continue;
        for (k = 0; k < SLOT; k += 16) {
            if (c->format == GDL_TEXPACK_BC7) {
                bc7_magenta(buf + at + k);
            } else {
                int q;
                for (q = 0; q < 16; q++)
                    buf[at + k + q] = q % 4 == 1 ? 0 : 0xFF;
            }
        }
        for (k = 0; k < c->levels && k < 16; k++) {
            size += gdl_texpack_level_size(c->format, w, hh);
            w = w > 1 ? w / 2 : 1;
            hh = hh > 1 ? hh / 2 : 1;
        }
        memset(&e[n], 0, sizeof e[n]);
        e[n].key = game_key(i);
        e[n].width = (uint16_t)c->w;
        e[n].height = (uint16_t)c->h;
        e[n].levels = (uint8_t)c->levels;
        e[n].format = (uint8_t)c->format;
        e[n].opaque = 1;
        e[n].offset = c->offset == -1 ? (uint64_t)at : (uint64_t)c->offset;
        e[n].size = (uint32_t)(c->size == -1 ? size : c->size);
        n++;
        at += SLOT;
    }
    qsort(e, (size_t)n, sizeof e[0], by_key);
    h.count = (uint32_t)n;
    h.index_offset = at;
    memcpy(buf, &h, sizeof h);
    memcpy(buf + at, e, (size_t)n * sizeof e[0]);
    return at + (size_t)n * sizeof e[0];
}

static int put(const char *path, const void *data, size_t n)
{
    FILE *f = fopen(path, "wb");

    if (!f || fwrite(data, 1, n, f) != n) {
        fprintf(stderr, "can't write %s\n", path);
        exit(1);
    }
    return fclose(f);
}

/* Whether a pack of these bytes opens; if so, whether everything it says it
 * holds can be read into a buffer of that size. */
static int opens(const char *path, const void *data, size_t n)
{
    GdlTexPack *p;
    uint32_t i;

    put(path, data, n);
    p = gdl_texpack_open(path);
    if (!p)
        return 0;
    for (i = 0; i < gdl_texpack_header(p)->count; i++) {
        const GdlTexPackEntry *e = gdl_texpack_entry_at(p, i);
        uint8_t *b;

        if (!e || e->size > n) {
            CHECK(!e, "an entry bigger than the file");
            continue;
        }
        b = (uint8_t *)malloc(e->size);
        CHECK(b && gdl_texpack_read(p, e, b) == 0, "an entry that can't be read");
        free(b);
    }
    gdl_texpack_close(p);
    return 1;
}

static void test_reader(const char *path)
{
    static uint8_t buf[NCASES * (SLOT + 64) + 64], t[sizeof buf];
    size_t n = make_pack(buf, 0), k;
    GdlTexPackHeader h;
    GdlTexPack *p;
    int i;

    remove(path);
    CHECK(gdl_texpack_open(path) == NULL, "no file");
    put(path, buf, n);
    p = gdl_texpack_open(path);
    CHECK(p != NULL, "the pack with good and bad entries");
    if (p) {
        for (i = 0; i < NCASES; i++) {
            const GdlTexPackEntry *e = gdl_texpack_find(p, game_key(i));
            CHECK((e != NULL) == cases[i].good, cases[i].what);
            if (e && cases[i].good) {
                memset(t, 0, sizeof t);
                CHECK(gdl_texpack_read(p, e, t) == 0, cases[i].what);
                CHECK(cases[i].format != GDL_TEXPACK_RGBA8 || (t[0] == 0xFF && t[1] == 0 && t[e->size - 1] == 0xFF),
                      cases[i].what);
            }
        }
        CHECK(gdl_texpack_find(p, 12345) == NULL, "a key that isn't there");
        gdl_texpack_close(p);
    }

    /* Cut short anywhere (a copy that ran out of space, a card pulled out):
     * the index is at the end, so it can't be whole. */
    n = make_pack(buf, 1);
    CHECK(opens(path, buf, n), "the good pack");
    for (k = 0; k < n; k += k < 64 || n - k < 256 ? 1 : 97)
        CHECK(!opens(path, buf, k), "a pack cut short");

    /* The header's own fields. */
#define WITH(field, value, what)                  \
    do {                                          \
        memcpy(t, buf, n);                        \
        memcpy(&h, t, sizeof h);                  \
        h.field = (value);                        \
        memcpy(t, &h, sizeof h);                  \
        CHECK(!opens(path, t, n), what);          \
    } while (0)
    WITH(magic[0], 'X', "another kind of file");
    WITH(version, GDL_TEXPACK_VERSION + 1, "a newer version");
    WITH(version, 0, "version 0");
    WITH(count, 0, "no textures");
    WITH(count, h.count + 1, "one entry more than there are");
    WITH(count, 1u << 24, "sixteen million entries in a small file");
    WITH(count, 0xFFFFFFFFu, "four billion entries");
    WITH(index_offset, 0, "an index over the header");
    WITH(index_offset, (uint64_t)n, "an index at the end of the file");
    WITH(index_offset, 1ull << 40, "an index past the end of the file");
    WITH(index_offset, ~(uint64_t)0, "an index offset of all ones");
    memset(t, 0, n);
    CHECK(!opens(path, t, n), "a file of zeros (space kept, never written)");
}

static uint8_t px[W * H * 4];

static uint32_t pixel(int x, int y)
{
    const uint8_t *p = px + ((H - 1 - y) * W + x) * 4;
    return ((uint32_t)p[0] << 16) | ((uint32_t)p[1] << 8) | p[2];
}

static int skip(const char *why)
{
    printf("gfx_hdpack_test: drawing skipped (%s)\n", why);
    return 0;
}

typedef struct {
    float x, y, z, rhw;
    DWORD color;
    float u, v;
} TLTexVertex;

static int test_draw(const char *path)
{
    static uint8_t buf[NCASES * (SLOT + 64) + 64];
    static char env[1200];
    SDL_Window *win;
    SDL_GLContext ctx;
    D3DPRESENT_PARAMETERS pp;
    D3DDevice *dev;
    D3DLOCKED_RECT lr;
    int i, k;

    put(path, buf, make_pack(buf, 0));
#ifdef _WIN32
    snprintf(env, sizeof env, "GDL_HD_TEXTURES=%s", path);
    _putenv(env);
#else
    snprintf(env, sizeof env, "%s", path);
    setenv("GDL_HD_TEXTURES", env, 1);
#endif
    SDL_SetMainReady();
    if (SDL_Init(SDL_INIT_VIDEO) != 0)
        return skip("no video");
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
#ifdef __APPLE__
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS, SDL_GL_CONTEXT_FORWARD_COMPATIBLE_FLAG);
#endif
    win = SDL_CreateWindow("gfx_hdpack_test", 0, 0, W, H, SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
    if (!win)
        return skip("no window");
    ctx = SDL_GL_CreateContext(win);
    if (!ctx)
        return skip("no GL 3.3 core context");
    if (gdl_gl_init() != 0)
        return skip("GL functions missing");
    gdl_d3d_swap_hook = NULL;
    memset(&pp, 0, sizeof(pp));
    pp.BackBufferWidth = W;
    pp.BackBufferHeight = H;
    pp.BackBufferFormat = D3DFMT_A8R8G8B8;
    pp.EnableAutoDepthStencil = 1;
    pp.AutoDepthStencilFormat = D3DFMT_D24S8;
    CHECK(Direct3D_CreateDevice(0, D3DDEVTYPE_HAL, NULL, 0x40, &pp, &dev) == S_OK, "device");
    D3D__RenderState[D3DRS_LIGHTING] = 0;
    D3DDevice_SetRenderState_ZEnable(D3DZB_FALSE);
    D3DDevice_SetRenderState_CullMode(D3DCULL_NONE);
    D3DDevice_Clear(0, NULL, 0xF3, 0xFF0000FF, 1.0f, 0);
    for (i = 0; i < NCASES; i++) {
        float x = (float)(i % 8 * 8), y = (float)(i / 8 * 8);
        TLTexVertex q[4] = {{0, 0, 0, 1, 0xFFFFFFFF, 0, 0},
                            {8, 0, 0, 1, 0xFFFFFFFF, 1, 0},
                            {8, 8, 0, 1, 0xFFFFFFFF, 1, 1},
                            {0, 8, 0, 1, 0xFFFFFFFF, 0, 1}};
        D3DTexture *tex;

        for (k = 0; k < 4; k++) {
            q[k].x += x;
            q[k].y += y;
        }
        CHECK(D3DXCreateTexture(dev, 4, 4, 1, 0, D3DFMT_A8R8G8B8, 0, &tex) == S_OK, "texture");
        CHECK(D3DTexture_LockRect(tex, 0, &lr, NULL, 0) == S_OK, "lock");
        for (k = 0; k < 16; k++)
            ((uint32_t *)lr.pBits)[k] = 0xFF000000u | game_rgb(i);
        D3DDevice_SetTexture(0, tex);
        D3DDevice_SetTextureState_TexCoordIndex(0, 0);
        D3D__TextureState[0][D3DTSS_COLOROP] = D3DTOP_MODULATE;
        D3D__TextureState[0][D3DTSS_COLORARG1] = D3DTA_TEXTURE;
        D3D__TextureState[0][D3DTSS_COLORARG2] = D3DTA_DIFFUSE;
        D3D__TextureState[0][D3DTSS_ALPHAOP] = D3DTOP_SELECTARG2;
        D3D__TextureState[0][D3DTSS_ALPHAARG2] = D3DTA_DIFFUSE;
        D3DDevice_SetVertexShader(D3DFVF_XYZRHW | D3DFVF_DIFFUSE | D3DFVF_TEX1);
        D3DDevice_DrawVerticesUP(D3DPT_QUADLIST, 4, q, sizeof(TLTexVertex));
    }
    gdl_glb_read_back(0, 0, W, H, px);
    for (i = 0; i < NCASES; i++) {
        uint32_t got = pixel(i % 8 * 8 + 4, i / 8 * 8 + 4), want = cases[i].good ? PACK_RGB : game_rgb(i);
        if (got != want) {
            fprintf(stderr, "%s: drawn as %06X, not %06X\n", cases[i].what, (unsigned)got, (unsigned)want);
            failures++;
        }
    }
    D3DDevice_SetTexture(0, NULL);
    SDL_GL_DeleteContext(ctx);
    SDL_DestroyWindow(win);
    SDL_Quit();
    return 1;
}

int main(int argc, char **argv)
{
    const char *path = argc > 1 ? argv[1] : "gfx_hdpack_test.gtp";
    int drawn;

    test_reader(path);
    drawn = test_draw(path);
    remove(path);
    if (failures) {
        fprintf(stderr, "gfx_hdpack_test: %d failures\n", failures);
        return 1;
    }
    printf("gfx_hdpack_test: ok (%d kinds of entry%s)\n", NCASES, drawn ? ", drawn" : "");
    return 0;
}
