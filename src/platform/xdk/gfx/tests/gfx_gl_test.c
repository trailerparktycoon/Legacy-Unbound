/* Draws through the D3D layer into its back-buffer FBO and reads pixels
 * back. Prints a skip and passes when no GL 3.3 core context can be made
 * (headless CI). The window stays hidden. */
#include "d3d_internal.h"
#include "gdl_gl.h"
#include "gdl_platform.h"

#include <SDL.h>
#include <stdio.h>
#include <string.h>

int gdl_d3d_present(int width, int height); /* gl_d3d.c */

#define W 64
#define H 64

static int failures;
#define CHECK(c)                                                                  \
    do {                                                                          \
        if (!(c)) {                                                               \
            fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #c); \
            failures++;                                                           \
        }                                                                         \
    } while (0)

static uint8_t px[W * H * 4];

/* Pixel at D3D coordinates (top-left origin), as 0xRRGGBB. */
static uint32_t pixel(int x, int y)
{
    const uint8_t *p = px + ((H - 1 - y) * W + x) * 4;
    return ((uint32_t)p[0] << 16) | ((uint32_t)p[1] << 8) | p[2];
}

static int skip(const char *why)
{
    printf("gfx_gl_test: skipped (%s)\n", why);
    return 0;
}

typedef struct {
    float x, y, z, rhw;
    DWORD color;
} TLVertex;

typedef struct {
    float x, y, z, rhw;
    DWORD color;
    float u, v;
} TLTexVertex;

typedef struct {
    float x, y, z;
    DWORD color;
} Vertex;

int main(void)
{
    SDL_Window *win;
    SDL_GLContext ctx;
    D3DPRESENT_PARAMETERS pp;
    D3DDevice *dev;
    D3DTexture *tex;
    D3DLOCKED_RECT lr;
    int i;

    SDL_SetMainReady();
    if (SDL_Init(SDL_INIT_VIDEO) != 0)
        return skip("no video");
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
#ifdef __APPLE__
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS, SDL_GL_CONTEXT_FORWARD_COMPATIBLE_FLAG);
#endif
    win = SDL_CreateWindow("gfx_gl_test", 0, 0, W, H, SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
    if (!win) {
        SDL_Quit();
        return skip("no window");
    }
    ctx = SDL_GL_CreateContext(win);
    if (!ctx) {
        SDL_DestroyWindow(win);
        SDL_Quit();
        return skip("no GL 3.3 core context");
    }
    if (gdl_gl_init() != 0) {
        SDL_GL_DeleteContext(ctx);
        SDL_DestroyWindow(win);
        SDL_Quit();
        return skip("GL functions missing");
    }

    gdl_d3d_swap_hook = NULL;
    memset(&pp, 0, sizeof(pp));
    pp.BackBufferWidth = W;
    pp.BackBufferHeight = H;
    pp.BackBufferFormat = D3DFMT_A8R8G8B8;
    pp.EnableAutoDepthStencil = 1;
    pp.AutoDepthStencilFormat = D3DFMT_D24S8;
    CHECK(Direct3D_CreateDevice(0, D3DDEVTYPE_HAL, NULL, 0x40, &pp, &dev) == S_OK);
    CHECK(gdl_glb_available());
    D3D__RenderState[D3DRS_LIGHTING] = 0;
    D3DDevice_SetRenderState_ZEnable(D3DZB_FALSE);
    D3DDevice_SetRenderState_CullMode(D3DCULL_NONE);

    /* 1. Clear to blue, then a pretransformed red triangle over the middle. */
    D3DDevice_Clear(0, NULL, 0xF3, 0xFF0000FF, 1.0f, 0);
    {
        TLVertex tri[3] = {{8, 8, 0, 1, 0xFFFF0000}, {56, 8, 0, 1, 0xFFFF0000}, {32, 56, 0, 1, 0xFFFF0000}};
        D3DDevice_SetVertexShader(D3DFVF_XYZRHW | D3DFVF_DIFFUSE);
        D3DDevice_SetTextureState_TexCoordIndex(0, 0);
        D3D__TextureState[0][D3DTSS_COLOROP] = D3DTOP_SELECTARG2; /* diffuse only */
        D3D__TextureState[0][D3DTSS_COLORARG2] = D3DTA_DIFFUSE;
        D3D__TextureState[0][D3DTSS_ALPHAOP] = D3DTOP_SELECTARG2;
        D3D__TextureState[0][D3DTSS_ALPHAARG2] = D3DTA_DIFFUSE;
        D3DDevice_DrawVerticesUP(D3DPT_TRIANGLELIST, 3, tri, sizeof(TLVertex));
    }
    gdl_glb_read_back(0, 0, W, H, px);
    CHECK(pixel(32, 20) == 0xFF0000);
    CHECK(pixel(2, 2) == 0x0000FF);
    CHECK(pixel(2, 60) == 0x0000FF);

    /* 2. A textured quad list (green texture, white vertices) on the left half. */
    CHECK(D3DXCreateTexture(dev, 4, 4, 1, 0, D3DFMT_A8R8G8B8, 0, &tex) == S_OK);
    CHECK(D3DTexture_LockRect(tex, 0, &lr, NULL, 0) == S_OK);
    for (i = 0; i < 16; i++)
        ((uint32_t *)lr.pBits)[i] = 0xFF00FF00;
    D3DDevice_SetTexture(0, tex);
    D3D__TextureState[0][D3DTSS_COLOROP] = D3DTOP_MODULATE;
    D3D__TextureState[0][D3DTSS_COLORARG1] = D3DTA_TEXTURE;
    D3D__TextureState[0][D3DTSS_COLORARG2] = D3DTA_DIFFUSE;
    {
        TLTexVertex q[4] = {{0, 0, 0, 1, 0xFFFFFFFF, 0, 0},
                            {32, 0, 0, 1, 0xFFFFFFFF, 1, 0},
                            {32, 64, 0, 1, 0xFFFFFFFF, 1, 1},
                            {0, 64, 0, 1, 0xFFFFFFFF, 0, 1}};
        D3DDevice_SetVertexShader(D3DFVF_XYZRHW | D3DFVF_DIFFUSE | D3DFVF_TEX1);
        D3DDevice_DrawVerticesUP(D3DPT_QUADLIST, 4, q, sizeof(TLTexVertex));
    }
    gdl_glb_read_back(0, 0, W, H, px);
    CHECK(pixel(8, 32) == 0x00FF00);
    CHECK(pixel(16, 60) == 0x00FF00);
    CHECK(pixel(60, 2) == 0x0000FF);

    /* 3. Transformed vertices through identity matrices, from a vertex
     * buffer, yellow, bottom-right quadrant, with a viewport. */
    D3DDevice_SetTexture(0, NULL);
    D3D__TextureState[0][D3DTSS_COLOROP] = D3DTOP_SELECTARG2;
    {
        static const Vertex v[3] = {{0, 0, 0.5f, 0xFFFFFF00}, {1, 0, 0.5f, 0xFFFFFF00}, {0, -1, 0.5f, 0xFFFFFF00}};
        D3DVertexBuffer *vb;
        BYTE *p;
        CHECK(D3DDevice_CreateVertexBuffer(sizeof(v), 0, D3DFVF_XYZ | D3DFVF_DIFFUSE, 0, &vb) == S_OK);
        CHECK(D3DVertexBuffer_Lock(vb, 0, 0, &p, 0) == S_OK);
        memcpy(p, v, sizeof(v));
        D3DDevice_SetStreamSource(0, vb, sizeof(Vertex));
        D3DDevice_SetVertexShader(D3DFVF_XYZ | D3DFVF_DIFFUSE);
        D3DDevice_DrawVertices(D3DPT_TRIANGLELIST, 0, 3);
        D3DResource_Release(vb);
    }
    gdl_glb_read_back(0, 0, W, H, px);
    CHECK(pixel(36, 34) == 0xFFFF00); /* just right of and below the centre */
    CHECK(pixel(60, 60) == 0x0000FF); /* outside the triangle */
    CHECK(pixel(8, 32) == 0x00FF00);

    /* 4. Alpha test drops texels below the reference. */
    D3DDevice_Clear(0, NULL, 0xF3, 0xFF000000, 1.0f, 0);
    D3D__RenderState[D3DRS_ALPHATESTENABLE] = 1;
    D3D__RenderState[D3DRS_ALPHAFUNC] = D3DCMP_GREATEREQUAL;
    D3D__RenderState[D3DRS_ALPHAREF] = 0x80;
    {
        TLVertex tri[3] = {{0, 0, 0, 1, 0x40FFFFFF}, {64, 0, 0, 1, 0x40FFFFFF}, {0, 64, 0, 1, 0x40FFFFFF}};
        D3DDevice_SetVertexShader(D3DFVF_XYZRHW | D3DFVF_DIFFUSE);
        D3DDevice_DrawVerticesUP(D3DPT_TRIANGLELIST, 3, tri, sizeof(TLVertex));
    }
    gdl_glb_read_back(0, 0, W, H, px);
    CHECK(pixel(8, 8) == 0x000000);
    D3D__RenderState[D3DRS_ALPHATESTENABLE] = 0;

    /* 5. The overlay (the movie player's picture) is shown in the window in
     * place of the back buffer, top row at the top, then gone again. */
    {
        D3DTexture *ov;
        D3DSurface *s;
        RECT src = {0, 0, 2, 2}, dst = {0, 0, W, H};
        uint8_t win_px[4];
        int ww, wh;

        CHECK(D3DDevice_CreateTexture(2, 2, 1, 0, D3DFMT_LIN_X8R8G8B8, 0, &ov) == S_OK);
        CHECK(D3DTexture_LockRect(ov, 0, &lr, NULL, 0) == S_OK);
        ((uint32_t *)lr.pBits)[0] = 0xFFFF0000; /* top left red */
        ((uint32_t *)lr.pBits)[1] = 0xFF00FF00;
        ((uint32_t *)((uint8_t *)lr.pBits + lr.Pitch))[0] = 0xFF0000FF;
        ((uint32_t *)((uint8_t *)lr.pBits + lr.Pitch))[1] = 0xFFFFFFFF;
        CHECK(D3DTexture_GetSurfaceLevel(ov, 0, &s) == S_OK);
        D3DDevice_EnableOverlay(TRUE);
        D3DDevice_UpdateOverlay(s, &src, &dst, FALSE, 0);
        SDL_GL_GetDrawableSize(win, &ww, &wh);
        gdl_d3d_present(ww, wh);
        GLF(BindFramebuffer)(GL_READ_FRAMEBUFFER, 0);
        GLF(ReadPixels)(ww / 8, wh - 1 - wh / 8, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, win_px);
        CHECK(win_px[0] > 200 && win_px[1] < 50 && win_px[2] < 50); /* red, top left */
        GLF(ReadPixels)(ww / 8, wh / 8, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, win_px);
        CHECK(win_px[0] < 50 && win_px[1] < 50 && win_px[2] > 200); /* blue, bottom left */
        D3DDevice_EnableOverlay(FALSE);
        gdl_d3d_present(ww, wh);
        GLF(BindFramebuffer)(GL_READ_FRAMEBUFFER, 0);
        GLF(ReadPixels)(ww / 8, wh - 1 - wh / 8, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, win_px);
        CHECK(win_px[0] < 50 && win_px[1] < 50 && win_px[2] < 50); /* the back buffer's black */
        D3DResource_Release(&s->c.r);
        D3DResource_Release(&ov->r);
    }

    CHECK(gdl_glb_program_count >= 3);
    D3DResource_Release(&tex->r);
    gdl_d3d_shutdown();
    SDL_GL_DeleteContext(ctx);
    SDL_DestroyWindow(win);
    SDL_Quit();
    if (failures) {
        fprintf(stderr, "gfx_gl_test: %d failures\n", failures);
        return 1;
    }
    printf("gfx_gl_test: ok (%d programs)\n", gdl_glb_program_count);
    return 0;
}
