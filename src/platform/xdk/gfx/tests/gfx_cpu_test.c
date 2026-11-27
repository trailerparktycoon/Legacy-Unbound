/* CPU-only tests for the gfx module: FVF math, primitive expansion, the
 * render-state shadow, the shader key and program cache, GLSL generation,
 * reference counts and draws without a GL context. */
#include "d3d_internal.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;
#define CHECK(c)                                                         \
    do {                                                                 \
        if (!(c)) {                                                      \
            fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #c); \
            failures++;                                                  \
        }                                                                \
    } while (0)

static void test_fvf(void)
{
    GdlFvfLayout l;

    /* The HAL's format (observed): 32 bytes, diffuse at 12, UVs at 16 and 24. */
    CHECK(gdl_fvf_layout(D3DFVF_XYZ | D3DFVF_DIFFUSE | D3DFVF_TEX2, &l) == 32);
    CHECK(l.pos_comps == 3 && l.diffuse_off == 12 && l.tex_off[0] == 16 && l.tex_off[1] == 24);
    CHECK(l.normal_off == -1 && l.specular_off == -1 && l.ntex == 2 && l.tex_comps[1] == 2);
    CHECK(gdl_fvf_stride(D3DFVF_XYZRHW | D3DFVF_DIFFUSE | D3DFVF_SPECULAR | D3DFVF_TEX1) == 32);
    CHECK(gdl_fvf_layout(D3DFVF_XYZRHW | D3DFVF_DIFFUSE, &l) == 20 && l.rhw && l.pos_comps == 4);
    CHECK(gdl_fvf_layout(D3DFVF_XYZ | D3DFVF_NORMAL | D3DFVF_TEX1, &l) == 32 && l.normal_off == 12 &&
          l.tex_off[0] == 24);
    CHECK(gdl_fvf_stride(D3DFVF_XYZ | D3DFVF_TEX1 | D3DFVF_TEXCOORDSIZE(0, D3DFVF_TEXTUREFORMAT3)) == 24);
    CHECK(gdl_fvf_stride(D3DFVF_XYZB2 | D3DFVF_NORMAL) == 12 + 8 + 12);
    CHECK(gdl_fvf_stride(D3DFVF_XYZ | D3DFVF_PSIZE | D3DFVF_DIFFUSE) == 20);
}

static void test_prims(void)
{
    static const uint32_t quads[] = {0, 1, 2, 0, 2, 3, 4, 5, 6, 4, 6, 7};
    static const uint32_t strip[] = {0, 1, 3, 0, 3, 2, 2, 3, 5, 2, 5, 4};
    uint32_t out[64], in[8];
    unsigned mode;
    int ex, i;

    CHECK(gdl_prim_gl_mode(D3DPT_TRIANGLELIST, &mode, &ex) == 0 && mode == 4 && !ex);
    CHECK(gdl_prim_gl_mode(D3DPT_TRIANGLEFAN, &mode, &ex) == 0 && mode == 6 && !ex);
    CHECK(gdl_prim_gl_mode(D3DPT_POINTLIST, &mode, &ex) == 0 && mode == 0);
    CHECK(gdl_prim_gl_mode(D3DPT_QUADLIST, &mode, &ex) == 0 && mode == 4 && ex);
    CHECK(gdl_prim_gl_mode(D3DPT_QUADSTRIP, &mode, &ex) == 0 && ex);
    CHECK(gdl_prim_gl_mode(0, &mode, &ex) == -1 && gdl_prim_gl_mode(11, &mode, &ex) == -1);

    CHECK(gdl_prim_expanded_count(D3DPT_QUADLIST, 8) == 12);
    CHECK(gdl_prim_expanded_count(D3DPT_QUADLIST, 7) == 6); /* a partial quad is dropped */
    CHECK(gdl_prim_expand(D3DPT_QUADLIST, 8, NULL, out) == 12 && memcmp(out, quads, sizeof(quads)) == 0);
    CHECK(gdl_prim_expanded_count(D3DPT_QUADSTRIP, 6) == 12);
    CHECK(gdl_prim_expand(D3DPT_QUADSTRIP, 6, NULL, out) == 12 && memcmp(out, strip, sizeof(strip)) == 0);
    CHECK(gdl_prim_expanded_count(D3DPT_QUADSTRIP, 3) == 0);
    for (i = 0; i < 8; i++)
        in[i] = 100 + (uint32_t)i;
    CHECK(gdl_prim_expand(D3DPT_QUADLIST, 8, in, out) == 12);
    for (i = 0; i < 12; i++)
        CHECK(out[i] == 100 + quads[i]);
    CHECK(gdl_prim_expand(D3DPT_TRIANGLELIST, 3, NULL, out) == 0);
}

static void test_simple_states(void)
{
    gdl_state_reset_defaults();
    /* Observed call-site pairs: header (1 << 18) | method. */
    CHECK(gdl_simple_method_state(0x40304) == D3DRS_ALPHABLENDENABLE);
    CHECK(gdl_simple_method_state(0x40300) == D3DRS_ALPHATESTENABLE);
    CHECK(gdl_simple_method_state(0x4033C) == D3DRS_ALPHAFUNC);
    CHECK(gdl_simple_method_state(0x40340) == D3DRS_ALPHAREF);
    CHECK(gdl_simple_method_state(0x40344) == D3DRS_SRCBLEND);
    CHECK(gdl_simple_method_state(0x40348) == D3DRS_DESTBLEND);
    CHECK(gdl_simple_method_state(0x40354) == D3DRS_ZFUNC);
    CHECK(gdl_simple_method_state(0x4035C) == D3DRS_ZWRITEENABLE);
    CHECK(gdl_simple_method_state(0x40ABC) == -1);
    D3DDevice_SetRenderState_Simple(0x40344, D3DBLEND_SRCALPHA);
    CHECK(D3D__RenderState[D3DRS_SRCBLEND] == D3DBLEND_SRCALPHA);
    D3DDevice_SetRenderState_Simple(0x40ABC, 5); /* warns once, changes nothing */
    D3DDevice_SetRenderState_CullMode(D3DCULL_CW);
    CHECK(D3D__RenderState[D3DRS_CULLMODE] == D3DCULL_CW);
    D3DDevice_SetRenderState_TextureFactor(0x80FF0000);
    CHECK(D3D__RenderState[D3DRS_TEXTUREFACTOR] == 0x80FF0000);
    D3DDevice_SetTextureState_TexCoordIndex(1, 0);
    CHECK(D3D__TextureState[1][D3DTSS_TEXCOORDINDEX] == 0);
    CHECK(D3D__RenderState[D3DRS_ZFUNC] == D3DCMP_LESSEQUAL && D3D__RenderState[D3DRS_LIGHTING] == 1);
}

static void key_for(DWORD fvf, int tex0, GdlShaderKey *k)
{
    GdlKeyInput in;

    memset(&in, 0, sizeof(in));
    in.fvf = fvf;
    in.rs = D3D__RenderState;
    in.ts = (const DWORD(*)[D3DTSS_MAX])D3D__TextureState;
    in.has_texture[0] = tex0;
    gdl_build_shader_key(&in, k);
}

static int made, destroyed;
static void *fake_make(const GdlShaderKey *key, void *user)
{
    (void)key;
    (void)user;
    made++;
    return (void *)(intptr_t)made;
}
static void fake_destroy(void *p, void *user)
{
    (void)p;
    (void)user;
    destroyed++;
}

static void test_key_and_cache(void)
{
    const DWORD fvf = D3DFVF_XYZ | D3DFVF_DIFFUSE | D3DFVF_TEX2;
    GdlShaderKey a, b;
    GdlProgCache c;
    static char vs[16384], fs[16384];
    int i;

    gdl_state_reset_defaults();
    D3D__RenderState[D3DRS_LIGHTING] = 0;
    key_for(fvf, 1, &a);
    CHECK(a.stage[0].colorop == D3DTOP_MODULATE && a.stage[0].has_tex == 1 && a.stage[1].colorop == 0);
    /* State a disabled stage holds doesn't change the key. */
    D3D__TextureState[1][D3DTSS_COLORARG1] = D3DTA_TFACTOR;
    D3D__TextureState[2][D3DTSS_ALPHAOP] = D3DTOP_ADD;
    key_for(fvf, 1, &b);
    CHECK(memcmp(&a, &b, sizeof(a)) == 0 && gdl_shader_key_hash(&a) == gdl_shader_key_hash(&b));
    /* Blend and depth are GL state, not program state. */
    D3D__RenderState[D3DRS_ALPHABLENDENABLE] = 1;
    D3D__RenderState[D3DRS_ZFUNC] = D3DCMP_ALWAYS;
    key_for(fvf, 1, &b);
    CHECK(memcmp(&a, &b, sizeof(a)) == 0);
    /* Alpha test, texture presence, FVF and lighting do. */
    D3D__RenderState[D3DRS_ALPHATESTENABLE] = 1;
    D3D__RenderState[D3DRS_ALPHAFUNC] = D3DCMP_GREATEREQUAL;
    key_for(fvf, 1, &b);
    CHECK(b.alpha_func == 7 && memcmp(&a, &b, sizeof(a)) != 0);
    D3D__RenderState[D3DRS_ALPHATESTENABLE] = 0;
    key_for(fvf, 0, &b);
    CHECK(b.stage[0].has_tex == 0);
    key_for(D3DFVF_XYZRHW | D3DFVF_DIFFUSE | D3DFVF_TEX1, 1, &b);
    CHECK(memcmp(&a, &b, sizeof(a)) != 0);

    memset(&c, 0, sizeof(c));
    made = destroyed = 0;
    CHECK(gdl_prog_cache_get(&c, &a, fake_make, NULL) == (void *)1);
    CHECK(gdl_prog_cache_get(&c, &a, fake_make, NULL) == (void *)1 && made == 1 && c.hits == 1);
    CHECK(gdl_prog_cache_get(&c, &b, fake_make, NULL) == (void *)2 && made == 2);
    /* Growth keeps every entry findable. */
    for (i = 0; i < 300; i++) {
        GdlShaderKey k = a;
        k.fvf = (DWORD)i << 16;
        gdl_prog_cache_get(&c, &k, fake_make, NULL);
    }
    CHECK(made == 302 && c.count == 302);
    CHECK(gdl_prog_cache_get(&c, &a, fake_make, NULL) == (void *)1);
    CHECK(gdl_prog_cache_get(&c, &b, fake_make, NULL) == (void *)2 && made == 302);
    gdl_prog_cache_clear(&c, fake_destroy, NULL);
    CHECK(destroyed == 302 && c.count == 0);

    /* Generated GLSL for a few keys. */
    CHECK(gdl_gen_glsl(&a, vs, sizeof(vs), fs, sizeof(fs)) == 0);
    CHECK(strstr(vs, "#version 330 core") && strstr(fs, "texture(u_tex0, v_t0.xy)") && !strstr(fs, "discard"));
    D3D__RenderState[D3DRS_ALPHATESTENABLE] = 1;
    D3D__RenderState[D3DRS_LIGHTING] = 1;
    {
        GdlKeyInput in;
        memset(&in, 0, sizeof(in));
        in.fvf = D3DFVF_XYZ | D3DFVF_NORMAL | D3DFVF_DIFFUSE | D3DFVF_TEX1;
        in.rs = D3D__RenderState;
        in.ts = (const DWORD(*)[D3DTSS_MAX])D3D__TextureState;
        in.light_enabled[0] = in.light_enabled[3] = 1;
        in.light_type[0] = D3DLIGHT_DIRECTIONAL;
        in.light_type[3] = D3DLIGHT_SPOT;
        gdl_build_shader_key(&in, &b);
    }
    CHECK(b.lighting && b.nlights == 2 && b.light_type[1] == D3DLIGHT_SPOT);
    CHECK(gdl_gen_glsl(&b, vs, sizeof(vs), fs, sizeof(fs)) == 0 && strstr(fs, "discard") && strstr(vs, "rho"));
    CHECK(gdl_gen_glsl(&b, vs, 64, fs, sizeof(fs)) == -1);
    gdl_state_reset_defaults();
}

static void test_resources(void)
{
    D3DPRESENT_PARAMETERS pp;
    D3DDevice *dev = NULL;
    D3DTexture *tex = NULL;
    D3DSurface *surf = NULL, *surf2 = NULL, *bb = NULL;
    D3DPalette *pal = NULL;
    D3DVertexBuffer *vb = NULL;
    D3DLOCKED_RECT lr;
    D3DCOLOR *colors;
    BYTE *p;
    int live = gdl_d3d_live_resources;

    gdl_d3d_swap_hook = NULL;
    memset(&pp, 0, sizeof(pp));
    pp.BackBufferWidth = 640;
    pp.BackBufferHeight = 480;
    pp.BackBufferFormat = (D3DFORMAT)0x06;
    pp.EnableAutoDepthStencil = 1;
    pp.AutoDepthStencilFormat = (D3DFORMAT)0x2A;
    CHECK(Direct3DCreate8(0) != NULL);
    CHECK(D3DBaseTexture_GetLevelCount(NULL) == 1); /* folded with Direct3DCreate8 */
    CHECK(Direct3D_CreateDevice(0, D3DDEVTYPE_HAL, NULL, D3DCREATE_HARDWARE_VERTEXPROCESSING, &pp, &dev) == S_OK);
    CHECK(dev != NULL);
    live = gdl_d3d_live_resources;

    CHECK(D3DDevice_GetBackBuffer(0, D3DBACKBUFFER_TYPE_MONO, &bb) == S_OK && bb);
    CHECK((bb->c.r.Common & D3DCOMMON_REFCOUNT_MASK) == 2 && GDL_RES_TYPE(bb) == D3DCOMMON_TYPE_SURFACE);
    CHECK(D3DResource_Release(&bb->c.r) == 1);

    CHECK(D3DXCreateTexture(dev, 64, 32, 1, 0, (D3DFORMAT)0x06, 0, &tex) == S_OK && tex);
    CHECK(GDL_RES_TYPE(tex) == D3DCOMMON_TYPE_TEXTURE && ((tex->Format >> 8) & 0xFF) == 0x06);
    CHECK(D3DBaseTexture_GetLevelCount(tex) == 1);
    CHECK(D3DTexture_LockRect(tex, 0, &lr, NULL, 0) == S_OK && lr.Pitch == 256 && lr.pBits);
    CHECK(D3DTexture_LockRect(tex, 1, &lr, NULL, 0) == D3DERR_INVALIDCALL);
    CHECK(D3DTexture_GetSurfaceLevel(tex, 0, &surf) == S_OK && surf && surf->Parent == tex);
    CHECK((tex->r.Common & D3DCOMMON_REFCOUNT_MASK) == 2);
    CHECK(D3DTexture_GetSurfaceLevel(tex, 0, &surf2) == S_OK && surf2 == surf);
    CHECK((surf->c.r.Common & D3DCOMMON_REFCOUNT_MASK) == 2);
    CHECK(D3DResource_Release(&surf2->c.r) == 1);
    CHECK(D3DResource_Release(&surf->c.r) == 0); /* frees the surface, releases the parent */
    CHECK((tex->r.Common & D3DCOMMON_REFCOUNT_MASK) == 1);
    CHECK(D3DDevice_SetTexture(0, tex) == S_OK && gdl_d3d_device()->texture[0] == (GdlTexture *)tex);
    CHECK(D3DResource_Release(&tex->r) == 0);
    CHECK(gdl_d3d_device()->texture[0] == NULL); /* unbound when freed */

    CHECK(D3DXCreateTexture(dev, 16, 16, 0, 0, (D3DFORMAT)0x06, 0, &tex) == S_OK);
    CHECK(D3DBaseTexture_GetLevelCount(tex) == 5);
    CHECK(D3DTexture_LockRect(tex, 4, &lr, NULL, 0) == S_OK && lr.Pitch == 4);
    D3DResource_Release(&tex->r);

    CHECK(D3DDevice_CreatePalette(D3DPALETTE_32, &pal) == S_OK && ((GdlPalette *)pal)->count == 32);
    CHECK(D3DPalette_Lock(pal, &colors, 0) == S_OK && colors && ((GdlPalette *)pal)->version == 1);
    CHECK(D3DDevice_CreatePalette(7, &pal) == D3DERR_INVALIDCALL || pal);
    CHECK(D3DResource_Release(pal) == 0);

    CHECK(D3DDevice_CreateVertexBuffer(4096, 8, 0x242, 1, &vb) == S_OK && vb);
    CHECK(D3DVertexBuffer_Lock(vb, 64, 128, &p, 0x20) == S_OK && p == ((GdlBuffer *)vb)->mem + 64);
    CHECK(D3DVertexBuffer_Lock(vb, 8192, 0, &p, 0) == D3DERR_INVALIDCALL);
    CHECK(D3DResource_AddRef(vb) == 2 && D3DResource_Release(vb) == 1);
    CHECK(gdl_d3d_live_resources == live + 1);

    /* Draws without a GL context are accepted and counted. */
    CHECK(D3DDevice_SetStreamSource(0, vb, 32) == S_OK);
    CHECK(D3DDevice_SetVertexShader(0x242) == S_OK);
    D3DDevice_DrawVertices(D3DPT_QUADLIST, 0, 8);
    D3DDevice_DrawVertices(D3DPT_TRIANGLELIST, 0, 4096); /* past the end: ignored */
    {
        static const WORD idx[6] = {0, 1, 2, 2, 1, 3};
        D3DDevice_DrawIndexedVertices(D3DPT_TRIANGLELIST, 6, idx);
    }
    CHECK(gdl_d3d_device()->draws == 2);
    D3DDevice_Swap(0);
    CHECK(gdl_d3d_device()->swaps == 1);
    CHECK(D3DResource_Release(vb) == 0 && gdl_d3d_device()->stream == NULL);
    CHECK(gdl_d3d_live_resources == live);

    {
        D3DVIEWPORT8 vp = {10, 20, 300, 200, 0.0f, 1.0f}, got;
        CHECK(D3DDevice_SetViewport(&vp) == S_OK);
        D3DDevice_GetViewport(&got);
        CHECK(memcmp(&vp, &got, sizeof(vp)) == 0);
    }
    CHECK(WmvCreateDecoder("d:\\x.wmv", dev, 0, NULL, (void **)&p) == E_FAIL && p == NULL);
    gdl_d3d_shutdown();
}

static uint32_t px_rgba(int r, int g, int b, int a)
{
    uint8_t c[4] = {(uint8_t)r, (uint8_t)g, (uint8_t)b, (uint8_t)a};
    uint32_t v;
    memcpy(&v, c, 4);
    return v;
}

static int alpha_at(const uint32_t *p, int i)
{
    uint8_t c[4];
    memcpy(c, &p[i], 4);
    return c[3];
}

/* The Switch face buttons drawn in place of the game's A/B/X/Y pictures. */
static void test_glyphs(void)
{
    static const int colours[4][3] = {{70, 136, 22}, {128, 32, 24}, {30, 60, 200}, {220, 200, 30}};
    static uint32_t pic[32 * 32], lvl[16 * 16];
    GdlTexture t;
    const char *sheet = getenv("GDL_GLYPH_SHEET");
    int f, i, j, k;

    /* Each Xbox button by the colour of its picture; transparent texels don't count. */
    for (f = 0; f < 4; f++) {
        for (i = 0; i < 32 * 32; i++)
            pic[i] = i % 3 ? px_rgba(colours[f][0], colours[f][1], colours[f][2], 255) : px_rgba(0, 0, 255, 0);
        CHECK(gdl_button_glyph_face_by_colour(pic) == f);
    }
    for (i = 0; i < 32 * 32; i++)
        pic[i] = px_rgba(128, 128, 128, 255);
    CHECK(gdl_button_glyph_face_by_colour(pic) == -1);

    /* Only the game's own pictures are swapped: not every 32 x 32 P8. */
    memset(&t, 0, sizeof(t));
    t.fmt = D3DFMT_P8;
    t.width = t.height = 32;
    t.level_size[0] = 32 * 32;
    t.mem = (uint8_t *)calloc(1, 32 * 32);
    CHECK(gdl_button_glyph_face(&t, pic) == -1);
    free(t.mem);

    /* An oval with clear corners and an opaque middle, different for each
     * letter, and its mip levels the average of the level above. */
    for (f = 0; f < 4; f++) {
        const uint32_t *g = gdl_button_glyph_pixels(f);
        CHECK(alpha_at(g, 0) == 0 && alpha_at(g, 31) == 0 && alpha_at(g, 31 * 32) == 0);
        CHECK(alpha_at(g, 16 * 32 + 16) == 255);
        for (k = 0; k < f; k++)
            CHECK(memcmp(g, gdl_button_glyph_pixels(k), 32 * 32 * 4) != 0);
        gdl_button_glyph_level(f, 1, 16, 16, lvl);
        CHECK(alpha_at(lvl, 0) == 0 && alpha_at(lvl, 8 * 16 + 8) == 255);
    }
    CHECK(gdl_button_glyph_pixels(4) == NULL);

    /* GDL_GLYPH_SHEET=<file.ppm>: the four, 8x, on the game's parchment colour. */
    if (sheet && *sheet) {
        FILE *fp = fopen(sheet, "wb");
        if (fp) {
            static const int bg[3] = {200, 170, 110};
            fprintf(fp, "P6 %d %d 255\n", 4 * 32 * 8, 32 * 8);
            for (j = 0; j < 32 * 8; j++) {
                for (f = 0; f < 4 * 32 * 8; f++) {
                    const uint32_t *g = gdl_button_glyph_pixels(f / 256);
                    uint8_t c[4], o[3];
                    memcpy(c, &g[(j / 8) * 32 + (f % 256) / 8], 4);
                    for (k = 0; k < 3; k++)
                        o[k] = (uint8_t)((c[k] * c[3] + bg[k] * (255 - c[3])) / 255);
                    fwrite(o, 1, 3, fp);
                }
            }
            fclose(fp);
        }
    }
}

/* The Options controller picture, as a Pro Controller. */
static void test_controller_picture(void)
{
    static uint32_t piece[256 * 128], lvl[128 * 64];
    GdlTexture t;
    int i;

    /* Only the game's three pieces, by hash: not any 256 x 128 P8. */
    memset(&t, 0, sizeof(t));
    t.fmt = D3DFMT_P8;
    t.width = 256;
    t.height = 128;
    t.level_size[0] = 256 * 128;
    t.mem = (uint8_t *)calloc(1, 256 * 128);
    CHECK(gdl_controller_piece(&t) == -1);
    free(t.mem);

    /* Over a picture of nothing but line colour: the badges and the
     * controller cover their spots, the line colour stays outside them, and
     * a lone line-coloured texel (the Xbox controller's edge) goes. */
    for (i = 0; i < 256 * 128; i++)
        piece[i] = px_rgba(150, 40, 10, 255);
    piece[127 * 256 + 4] = px_rgba(0, 0, 0, 0);
    gdl_controller_piece_level(0, 0, 256, 128, piece);
    {
        uint8_t c[4];
        memcpy(c, &piece[10 * 256 + 67], 4); /* inside the ZL badge */
        CHECK(c[0] == c[1] && c[1] <= c[2] + 1);
        memcpy(c, &piece[40 * 256 + 2], 4);  /* left of everything: a line texel */
        CHECK(c[0] == 150 && c[1] == 40 && c[3] == 255);
    }
    for (i = 0; i < 256 * 128; i++)
        piece[i] = 0;
    piece[60 * 256 + 20] = px_rgba(150, 40, 10, 255);
    gdl_controller_piece_level(0, 0, 256, 128, piece);
    CHECK(alpha_at(piece, 60 * 256 + 20) == 0);   /* alone: dropped, nothing there */
    CHECK(alpha_at(piece, 40 * 256 + 160) == 255); /* the controller's middle */
    CHECK(alpha_at(piece, 0) == 0);
    gdl_controller_piece_level(0, 1, 128, 64, lvl);
    CHECK(alpha_at(lvl, 20 * 128 + 80) == 255 && alpha_at(lvl, 0) == 0);

    /* The letters the badges use. */
    CHECK(gdl_button_letter_hit('Z', 16.0f, 8.5f, 1.0f));
    CHECK(gdl_button_letter_hit('+', 16.0f, 16.0f, 1.0f) && !gdl_button_letter_hit('-', 16.0f, 10.0f, 1.0f));
    CHECK(!gdl_button_letter_hit('?', 16.0f, 16.0f, 1.0f));
}

int main(void)
{
    test_fvf();
    test_prims();
    test_simple_states();
    test_key_and_cache();
    test_resources();
    test_glyphs();
    test_controller_picture();
    if (failures) {
        fprintf(stderr, "gfx_cpu_test: %d failures\n", failures);
        return 1;
    }
    printf("gfx_cpu_test: ok\n");
    return 0;
}
