/* GL 3.3 core backend for the Direct3D layer (src/platform/xdk/gfx): the
 * back buffer as a framebuffer object, cached GL state, generated programs
 * and texture uploads. Every entry point does nothing without a context. */
#include "gdl_gl.h"
#include "gdl_platform.h"
#include "../xdk/gfx/d3d_internal.h"
#include "gdl_texpack.h"

#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define RING_BYTES (16u << 20)

typedef struct Prog {
    GLuint id;
    GLint mvp, mv, rhw, rhwz, fog, fogcolor, tfactor, alpharef;
    GLint mat_d, mat_a, mat_s, mat_e, ambient, power;
    GLint lpos, ldir, ldif, lspc, lamb, latt, lspot;
    int have_u;       /* last is what the program's uniforms hold */
    int last_nlights;
    GdlUniforms last;
} Prog;

/* Cached GL state; -1 means unknown. */
typedef struct GlCache {
    int blend, depth_test, depth_mask, cull, stencil, scissor;
    GLenum blend_s, blend_d, blend_eq, depth_func, front_face;
    GLenum st_func, st_fail, st_zfail, st_pass;
    GLint st_ref;
    GLuint st_mask, st_wmask;
    int color_mask;
    GLuint prog;
    int unit;
    GLuint tex[GDL_MAX_STAGES];
} GlCache;

static struct {
    int ready;
    int w, h;  /* the D3D back buffer's size, in game pixels */
    int vw;    /* its width as drawn: w, or wider for GDL_ASPECT (Hor+) */
    int scale; /* internal resolution: GL pixels per game pixel */
    GLuint fbo, color, depth;
    /* GDL_INTERPOLATE (d3d_interp.c): the in-between frame is drawn into
     * ifbo, and the game's own frame is kept in hfbo until it is shown.
     * target is where draws and clears go: fbo, or ifbo while the
     * in-between frame is drawn. */
    GLuint target;
    GLuint ifbo, icolor, idepth, hfbo, hcolor;
    int extra;  /* ifbo and hfbo exist */
    int held;   /* hfbo holds a frame not yet shown */
    /* GDL_MSAA: fbo and ifbo hold multisample renderbuffers (ms_color,
     * ims_color, and depth and idepth multisampled too), and resolved()
     * averages them into color and icolor, through resolve and iresolve,
     * before they are shown or read. Without MSAA resolve is fbo and
     * iresolve is ifbo. */
    GLuint resolve, ms_color, iresolve, ims_color;
    int samples; /* MSAA samples per pixel; 0 = off */
    int aniso;   /* GDL_ANISOTROPY, clamped to what the GL allows; 1 = off */
    GLuint vao, vbo, ibo;
    /* vbo and ibo are rings the draws stream into, so a draw costs a
     * mapped copy instead of a fresh buffer each (docs/gfx.md). */
    GLintptr voff, ioff;
    int have_layout;  /* the attribute pointers match layout */
    int bound;        /* fbo, vao and vbo are bound */
    GdlFvfLayout layout;
    GdlProgCache cache;
    GlCache gc;
    uint32_t *decode;
    size_t decode_cap;
    /* GL_ARB_buffer_storage: both rings mapped once for good, a fence per
     * quarter so a quarter is only written again once the GPU is done
     * with what was drawn from it. [0] vertices, [1] indices. */
    int persistent;
    struct {
        uint8_t *map;
        GLsync fence[4];
        int quarter;
    } ring[2];
} B;

int gdl_glb_program_count;

#define RING_QUARTER (RING_BYTES / 4u)

/* Sets the rings up persistently mapped where the GL has
 * GL_ARB_buffer_storage and GDL_GFX_STREAM doesn't ask otherwise; 0 if
 * not (the caller then sizes them with BufferData). */
static int ring_persistent(void)
{
    typedef void(GDL_GLAPI * BufferStorageFn)(GLenum, GLsizeiptr, const void *, GLbitfield);
    BufferStorageFn storage;
    const char *e = getenv("GDL_GFX_STREAM");
    GLbitfield f = GL_MAP_WRITE_BIT | GL_MAP_PERSISTENT_BIT | GL_MAP_COHERENT_BIT;
    if ((e && strcmp(e, "persistent") != 0) || !SDL_GL_ExtensionSupported("GL_ARB_buffer_storage"))
        return 0;
    storage = (BufferStorageFn)SDL_GL_GetProcAddress("glBufferStorage");
    if (!storage)
        return 0;
    storage(GL_ARRAY_BUFFER, RING_BYTES, NULL, f);
    storage(GL_ELEMENT_ARRAY_BUFFER, RING_BYTES, NULL, f);
    B.ring[0].map = (uint8_t *)GLF(MapBufferRange)(GL_ARRAY_BUFFER, 0, RING_BYTES, f);
    B.ring[1].map = (uint8_t *)GLF(MapBufferRange)(GL_ELEMENT_ARRAY_BUFFER, 0, RING_BYTES, f);
    if (!B.ring[0].map || !B.ring[1].map) {
        fprintf(stderr, "gdl: persistent buffers didn't map; streaming instead\n");
        return 0;
    }
    B.persistent = 1;
    fprintf(stderr, "gdl: vertex streaming through persistently mapped rings\n");
    return 1;
}

int gdl_glb_available(void)
{
    return B.ready;
}

static void cache_invalidate(void)
{
    memset(&B.gc, 0xFF, sizeof(B.gc));
    B.have_layout = 0;
    B.bound = 0;
}

/* The largest scale the GL can make a framebuffer for, at most 8. */
static int max_scale(void)
{
    GLint rb = 0, tex = 0;
    int n = 8;

    GLF(GetIntegerv)(GL_MAX_RENDERBUFFER_SIZE, &rb);
    GLF(GetIntegerv)(GL_MAX_TEXTURE_SIZE, &tex);
    if (tex > 0 && tex < rb)
        rb = tex;
    while (n > 1 && rb > 0 && (B.vw * n > rb || B.h * n > rb))
        n--;
    return n;
}

/* A game x coordinate (0..w) in GL pixels of the back buffer. */
static GLint gx(LONG x)
{
    return (GLint)((long long)x * B.vw * B.scale / B.w);
}

/* GDL_ASPECT wider than the game's own: the width the back buffer is drawn
 * at, so its pixels stay square at that aspect: a multiple of 4 (whole
 * RGB rows for glReadPixels), never narrower. */
static int wide_width(float aspect, int w, int h)
{
    int vw;

    if (aspect > 32.0f / 9.0f)
        aspect = 32.0f / 9.0f;
    if (aspect <= 0.0f || aspect * h <= (float)w)
        return w;
    vw = (int)(aspect * h + 0.5f) & ~3;
    return vw > w ? vw : w;
}

float gdl_glb_x_squeeze(void)
{
    return B.ready && B.vw ? (float)B.w / (float)B.vw : 1.0f;
}

/* GDL_SCALE=N, or with 0 (auto) the smallest whole scale whose image is at
 * least as tall as the window shows it, so it is only ever scaled down. */
static int want_scale(int shown_h)
{
    int n = gdl_config.scale > 0 ? gdl_config.scale : (shown_h + B.h - 1) / B.h;

    if (n < 1)
        n = 1;
    if (n > max_scale())
        n = max_scale();
    return n;
}

static void alloc_storage(void);

/* A renderbuffer's storage, multisampled with GDL_MSAA. */
static void rb_storage(GLuint rb, GLenum fmt, int w, int h)
{
    GLF(BindRenderbuffer)(GL_RENDERBUFFER, rb);
    if (B.samples)
        GLF(RenderbufferStorageMultisample)(GL_RENDERBUFFER, B.samples, fmt, w, h);
    else
        GLF(RenderbufferStorage)(GL_RENDERBUFFER, fmt, w, h);
}

/* GDL_MSAA: 2, 4, 8 or 16 samples, at most the GL's GL_MAX_SAMPLES; 0 or
 * 1 is off. */
static int want_samples(void)
{
    GLint max = 0;
    int n = gdl_config.msaa;

    if (n <= 1)
        return 0;
    GLF(GetIntegerv)(GL_MAX_SAMPLES, &max);
    if (n > max)
        n = max;
    while (n & (n - 1)) /* a power of two, rounded down */
        n &= n - 1;
    return n > 1 ? n : 0;
}

/* GDL_ANISOTROPY: up to the GL's maximum, where the GL has anisotropic
 * filtering (GL 4.6, or the EXT or ARB extension); 1 is off. */
static int want_aniso(void)
{
    GLint max = 0;
    int n = gdl_config.anisotropy;

    if (n <= 1)
        return 1;
    if (!SDL_GL_ExtensionSupported("GL_EXT_texture_filter_anisotropic") &&
        !SDL_GL_ExtensionSupported("GL_ARB_texture_filter_anisotropic"))
        return 1;
    GLF(GetIntegerv)(GL_MAX_TEXTURE_MAX_ANISOTROPY, &max);
    if (n > max)
        n = max;
    return n > 1 ? n : 1;
}

/* A draw framebuffer: color (multisampled: ms_color, else the texture
 * tex) and depth. With MSAA also the resolve framebuffer on tex. 0 when
 * complete. */
static int make_draw_fbo(GLuint *fbo, GLuint *resolve, GLuint tex, GLuint ms_color, GLuint depth)
{
    GLF(GenFramebuffers)(1, fbo);
    GLF(BindFramebuffer)(GL_FRAMEBUFFER, *fbo);
    if (B.samples)
        GLF(FramebufferRenderbuffer)(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, ms_color);
    else
        GLF(FramebufferTexture2D)(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
    GLF(FramebufferRenderbuffer)(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, depth);
    if (GLF(CheckFramebufferStatus)(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
        return -1;
    *resolve = *fbo;
    if (B.samples) {
        GLF(GenFramebuffers)(1, resolve);
        GLF(BindFramebuffer)(GL_FRAMEBUFFER, *resolve);
        GLF(FramebufferTexture2D)(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
        if (GLF(CheckFramebufferStatus)(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
            return -1;
    }
    return 0;
}

static void free_draw_fbo(GLuint *fbo, GLuint *resolve)
{
    if (*resolve && *resolve != *fbo)
        GLF(DeleteFramebuffers)(1, resolve);
    if (*fbo)
        GLF(DeleteFramebuffers)(1, fbo);
    *fbo = *resolve = 0;
}

/* The single-sample framebuffer holding what draw (fbo or ifbo) has:
 * with MSAA its samples averaged into resolve or iresolve first. */
static GLuint resolved(GLuint draw)
{
    GLuint to = draw == B.ifbo ? B.iresolve : B.resolve;
    int w = B.vw * B.scale, h = B.h * B.scale;

    if (!B.samples || to == draw)
        return draw;
    GLF(BindFramebuffer)(GL_READ_FRAMEBUFFER, draw);
    GLF(BindFramebuffer)(GL_DRAW_FRAMEBUFFER, to);
    if (B.gc.scissor != 0) {
        GLF(Disable)(GL_SCISSOR_TEST);
        B.gc.scissor = 0;
    }
    if (B.gc.color_mask != 15) {
        GLF(ColorMask)(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        B.gc.color_mask = 15;
    }
    GLF(BlitFramebuffer)(0, 0, w, h, 0, 0, w, h, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    B.bound = 0;
    return to;
}

/* The game's back buffer at B.samples; 0 when complete. */
static int make_back_buffer(void)
{
    GLF(GenTextures)(1, &B.color);
    GLF(GenRenderbuffers)(1, &B.depth);
    if (B.samples)
        GLF(GenRenderbuffers)(1, &B.ms_color);
    alloc_storage();
    return make_draw_fbo(&B.fbo, &B.resolve, B.color, B.ms_color, B.depth);
}

static void free_back_buffer(void)
{
    free_draw_fbo(&B.fbo, &B.resolve);
    if (B.ms_color)
        GLF(DeleteRenderbuffers)(1, &B.ms_color);
    if (B.depth)
        GLF(DeleteRenderbuffers)(1, &B.depth);
    if (B.color)
        GLF(DeleteTextures)(1, &B.color);
    B.ms_color = B.depth = B.color = 0;
}

/* The back buffer's colour and depth storage at B.scale. */
static void alloc_storage(void)
{
    int w = B.vw * B.scale, h = B.h * B.scale;

    GLF(BindTexture)(GL_TEXTURE_2D, B.color);
    GLF(TexImage2D)(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    GLF(TexParameteri)(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    GLF(TexParameteri)(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    rb_storage(B.depth, GL_DEPTH24_STENCIL8, w, h);
    if (B.samples)
        rb_storage(B.ms_color, GL_RGBA8, w, h);
    if (B.extra) {
        GLF(BindTexture)(GL_TEXTURE_2D, B.icolor);
        GLF(TexImage2D)(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
        GLF(BindTexture)(GL_TEXTURE_2D, B.hcolor);
        GLF(TexImage2D)(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
        rb_storage(B.idepth, GL_DEPTH24_STENCIL8, w, h);
        if (B.samples)
            rb_storage(B.ims_color, GL_RGBA8, w, h);
        B.held = 0;
        gdl_interp_reset(); /* recorded at the old size */
    }
    /* That moved the active unit's binding behind the cache's back. */
    if (B.gc.unit >= 0 && B.gc.unit < GDL_MAX_STAGES)
        B.gc.tex[B.gc.unit] = (GLuint)-1;
}

int gdl_glb_device_init(int width, int height)
{
    if (!gdl_gl_ready() || !gdl_gl_loaded())
        return 0;
    if (B.ready)
        gdl_glb_device_shutdown();
    B.w = width;
    B.h = height;
    /* GDL_ASPECT=auto starts at 4:3 and takes the window's shape at the
     * first present. */
    B.vw = wide_width(gdl_config.aspect, width, height);
    if (B.vw != width)
        fprintf(stderr, "gdl: widescreen: %dx%d drawn %d wide\n", width, height, B.vw);
    B.scale = want_scale(height);
    B.samples = want_samples();
    B.aniso = want_aniso();
    if (make_back_buffer() != 0) {
        int had = B.samples;
        free_back_buffer();
        B.samples = 0;
        if (had)
            fprintf(stderr, "gdl: no %dx MSAA back buffer; MSAA off\n", had);
        if (!had || make_back_buffer() != 0) {
            fprintf(stderr, "gdl: D3D back buffer FBO incomplete\n");
            return -1;
        }
    }
    GLF(BindFramebuffer)(GL_FRAMEBUFFER, B.fbo);
    if (B.samples)
        fprintf(stderr, "gdl: MSAA %dx\n", B.samples);
    if (B.aniso > 1)
        fprintf(stderr, "gdl: anisotropic filtering %dx\n", B.aniso);
    B.target = B.fbo;
    GLF(GenVertexArrays)(1, &B.vao);
    GLF(BindVertexArray)(B.vao);
    GLF(GenBuffers)(1, &B.vbo);
    GLF(GenBuffers)(1, &B.ibo);
    GLF(BindBuffer)(GL_ARRAY_BUFFER, B.vbo);
    GLF(BindBuffer)(GL_ELEMENT_ARRAY_BUFFER, B.ibo);
    B.voff = B.ioff = 0;
    memset(B.ring, 0, sizeof(B.ring));
    if (!ring_persistent())
        B.persistent = 0;
    if (!B.persistent) {
        GLF(BufferData)(GL_ARRAY_BUFFER, RING_BYTES, NULL, GL_STREAM_DRAW);
        GLF(BufferData)(GL_ELEMENT_ARRAY_BUFFER, RING_BYTES, NULL, GL_STREAM_DRAW);
    }
    GLF(PixelStorei)(GL_UNPACK_ALIGNMENT, 4);
    GLF(PixelStorei)(GL_PACK_ALIGNMENT, 4);
    cache_invalidate();
    B.ready = 1;
    return 0;
}

static void destroy_prog(void *p, void *user)
{
    (void)user;
    GLF(DeleteProgram)(((Prog *)p)->id);
    free(p);
}

static void overlay_free(void);

void gdl_glb_device_shutdown(void)
{
    if (!B.ready)
        return;
    gdl_glb_flush();
    overlay_free();
    gdl_prog_cache_clear(&B.cache, destroy_prog, NULL);
    GLF(DeleteBuffers)(1, &B.vbo);
    GLF(DeleteBuffers)(1, &B.ibo);
    GLF(DeleteVertexArrays)(1, &B.vao);
    if (B.extra) {
        free_draw_fbo(&B.ifbo, &B.iresolve);
        GLF(DeleteFramebuffers)(1, &B.hfbo);
        GLF(DeleteTextures)(1, &B.icolor);
        GLF(DeleteTextures)(1, &B.hcolor);
        GLF(DeleteRenderbuffers)(1, &B.idepth);
        if (B.ims_color)
            GLF(DeleteRenderbuffers)(1, &B.ims_color);
    }
    free_back_buffer();
    GLF(BindFramebuffer)(GL_FRAMEBUFFER, 0);
    free(B.decode);
    memset(&B, 0, sizeof(B));
}

/* GDL_INTERPOLATE's framebuffers, made the first time they are wanted;
 * 0 when they exist. */
static int make_extra(void)
{
    if (B.extra)
        return 0;
    GLF(GenTextures)(1, &B.icolor);
    GLF(GenTextures)(1, &B.hcolor);
    GLF(GenRenderbuffers)(1, &B.idepth);
    if (B.samples)
        GLF(GenRenderbuffers)(1, &B.ims_color);
    GLF(GenFramebuffers)(1, &B.hfbo);
    B.extra = 1;
    alloc_storage();
    B.bound = 0;
    if (make_draw_fbo(&B.ifbo, &B.iresolve, B.icolor, B.ims_color, B.idepth) != 0)
        goto fail;
    GLF(BindFramebuffer)(GL_FRAMEBUFFER, B.hfbo);
    GLF(FramebufferTexture2D)(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, B.hcolor, 0);
    if (GLF(CheckFramebufferStatus)(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
        goto fail;
    GLF(BindFramebuffer)(GL_FRAMEBUFFER, B.fbo);
    fprintf(stderr, "gdl: interpolate: a frame between each two of the game's\n");
    return 0;
fail:
    fprintf(stderr, "gdl: interpolate: framebuffers incomplete; off\n");
    GLF(BindFramebuffer)(GL_FRAMEBUFFER, B.fbo);
    B.extra = -1;
    return -1;
}

int gdl_glb_set_target(int interp)
{
    GLuint t = B.fbo;

    if (!B.ready)
        return -1;
    if (interp) {
        if (B.extra < 0 || make_extra() != 0)
            return -1;
        t = B.ifbo;
    }
    gdl_glb_flush();
    B.target = t;
    B.bound = 0;
    return 0;
}

/* The video overlay (D3DDevice_EnableOverlay and UpdateOverlay), the movie
 * player's way of showing a picture (src/platform/movie/play.c). On the
 * Xbox the overlay is a surface the video output lays over the frame; here
 * the surface's texels are copied into a GL texture of its own when
 * UpdateOverlay names it, and shown in place of the back buffer at each
 * frame end. Its dst rectangle, in the game's 640x480, is the 4:3
 * picture: pillarboxed in a wider window, never widened by GDL_ASPECT.
 * Being its own texture, no movie frame reaches the texture cache, the HD
 * pack or GDL_TEX_DUMP. */
static struct {
    const GdlTexture *tex; /* NULL: no overlay */
    RECT src, dst;
    GLuint gl, fbo;
    int w, h;
} OV;

static void overlay_free(void)
{
    if (OV.fbo)
        GLF(DeleteFramebuffers)(1, &OV.fbo);
    if (OV.gl)
        GLF(DeleteTextures)(1, &OV.gl);
    memset(&OV, 0, sizeof(OV));
}

void gdl_glb_overlay(const GdlTexture *t, const RECT *src, const RECT *dst)
{
    int w, h;

    OV.tex = NULL;
    if (!t || !B.ready || t->compressed)
        return;
    w = t->level_w[0];
    h = t->level_h[0];
    if ((size_t)w * (size_t)h > B.decode_cap) {
        uint32_t *nb = (uint32_t *)realloc(B.decode, (size_t)w * (size_t)h * sizeof(uint32_t));
        if (!nb)
            return;
        B.decode = nb;
        B.decode_cap = (size_t)w * (size_t)h;
    }
    if (gdl_texfmt_decode(t->fmt, t->mem + t->level_off[0], w, h, t->level_pitch[0], NULL, B.decode) != 0)
        return;
    gdl_glb_flush();
    if (!OV.gl) {
        GLF(GenTextures)(1, &OV.gl);
        GLF(GenFramebuffers)(1, &OV.fbo);
    }
    if (B.gc.unit != 0) {
        GLF(ActiveTexture)(GL_TEXTURE0);
        B.gc.unit = 0;
    }
    GLF(BindTexture)(GL_TEXTURE_2D, OV.gl);
    B.gc.tex[0] = OV.gl;
    GLF(TexImage2D)(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, B.decode);
    if (OV.w != w || OV.h != h) {
        GLF(TexParameteri)(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 0);
        GLF(TexParameteri)(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        GLF(TexParameteri)(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        GLF(BindFramebuffer)(GL_FRAMEBUFFER, OV.fbo);
        GLF(FramebufferTexture2D)(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, OV.gl, 0);
        GLF(BindFramebuffer)(GL_FRAMEBUFFER, B.target ? B.target : B.fbo);
        B.bound = 0;
        OV.w = w;
        OV.h = h;
    }
    OV.tex = t;
    if (src) {
        OV.src = *src;
    } else {
        OV.src.left = OV.src.top = 0;
        OV.src.right = w;
        OV.src.bottom = h;
    }
    if (dst) {
        OV.dst = *dst;
    } else {
        OV.dst.left = OV.dst.top = 0;
        OV.dst.right = B.w;
        OV.dst.bottom = B.h;
    }
}

/* The overlay into the window, over the 4:3 picture at (x, y, w, h). */
static void show_overlay(int x, int y, int w, int h)
{
    int gw = B.w ? B.w : 640, gh = B.h ? B.h : 480;
    int x0 = x + (int)((long long)OV.dst.left * w / gw), x1 = x + (int)((long long)OV.dst.right * w / gw);
    int y0 = y + h - (int)((long long)OV.dst.top * h / gh), y1 = y + h - (int)((long long)OV.dst.bottom * h / gh);

    GLF(BindFramebuffer)(GL_READ_FRAMEBUFFER, OV.fbo);
    /* Texel row 0 is the picture's top, drawn at the top of the window:
     * the destination's y runs downwards. */
    GLF(BlitFramebuffer)(OV.src.left, OV.src.top, OV.src.right, OV.src.bottom, x0, y0, x1, y1,
                         GL_COLOR_BUFFER_BIT, gdl_config.filter_nearest ? GL_NEAREST : GL_LINEAR);
}

/* The picture in fbo to the window, letterboxed to its aspect; the height
 * it is shown at. */
static int show(GLuint fbo, int width, int height)
{
    int dw, dh, dx, dy;

    gdl_glb_flush();
    B.bound = 0;
    GLF(BindFramebuffer)(GL_DRAW_FRAMEBUFFER, 0);
    GLF(BindFramebuffer)(GL_READ_FRAMEBUFFER, fbo);
    if (B.gc.scissor != 0) {
        GLF(Disable)(GL_SCISSOR_TEST);
        B.gc.scissor = 0;
    }
    if (B.gc.color_mask != 15) {
        GLF(ColorMask)(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        B.gc.color_mask = 15;
    }
    fbo = resolved(fbo);
    GLF(BindFramebuffer)(GL_DRAW_FRAMEBUFFER, 0);
    GLF(BindFramebuffer)(GL_READ_FRAMEBUFFER, fbo);
    GLF(Viewport)(0, 0, width, height);
    GLF(ClearColor)(0.0f, 0.0f, 0.0f, 1.0f);
    GLF(Clear)(GL_COLOR_BUFFER_BIT);
    if (gdl_config.stretch) {
        dw = width;
        dh = height;
    } else if ((long long)width * B.h > (long long)height * B.vw) {
        dh = height;
        dw = (int)((long long)height * B.vw / B.h);
    } else {
        dw = width;
        dh = (int)((long long)width * B.h / B.vw);
    }
    dx = (width - dw) / 2;
    dy = (height - dh) / 2;
    if (OV.tex) {
        /* The overlay covers the picture; the back buffer isn't shown. */
        int ow = gdl_config.stretch ? dw : (int)((long long)dw * B.w / B.vw);
        show_overlay(dx + (dw - ow) / 2, dy, ow, dh);
    } else {
        GLF(BlitFramebuffer)(0, 0, B.vw * B.scale, B.h * B.scale, dx, dy, dx + dw, dy + dh, GL_COLOR_BUFFER_BIT,
                             gdl_config.filter_nearest ? GL_NEAREST : GL_LINEAR);
    }
    GLF(BindFramebuffer)(GL_FRAMEBUFFER, B.fbo);
    return dh;
}

/* GDL_INTERPOLATE: the game's frame held back at the last frame end, to
 * the window. 0 when there is none (shown already, or none held). */
int gdl_d3d_present_held(int width, int height)
{
    if (!B.ready || !B.held)
        return 0;
    B.held = 0;
    show(B.hfbo, width, height);
    gdl_glb_viewport(&gdl_d3d_device()->viewport);
    return 1;
}

/* LAN play's notice while a frame waits for another console
 * (src/game/net_screen.c): the game's last frame to the window again, with
 * a band of rgba (bw x bh, first row the top, R G B A bytes) over its
 * lower middle. The GL state the renderer keeps track of stays right. 0
 * when there is no frame to show. */
int gdl_d3d_show_notice(int width, int height, const uint32_t *rgba, int bw, int bh)
{
    static GLuint tex, fbo;
    int dh, dw, dx, dy;

    if (!B.ready || width <= 0 || height <= 0 || bw <= 0 || bh <= 0)
        return 0;
    show(B.fbo, width, height);
    if (!tex) {
        GLF(GenTextures)(1, &tex);
        GLF(GenFramebuffers)(1, &fbo);
    }
    GLF(BindTexture)(GL_TEXTURE_2D, tex);
    GLF(TexParameteri)(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    GLF(TexParameteri)(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    GLF(TexParameteri)(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 0);
    GLF(TexImage2D)(GL_TEXTURE_2D, 0, GL_RGBA8, bw, bh, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    /* That moved the active unit's binding behind the cache's back. */
    if (B.gc.unit >= 0 && B.gc.unit < GDL_MAX_STAGES)
        B.gc.tex[B.gc.unit] = (GLuint)-1;
    GLF(BindFramebuffer)(GL_READ_FRAMEBUFFER, fbo);
    GLF(FramebufferTexture2D)(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
    GLF(BindFramebuffer)(GL_DRAW_FRAMEBUFFER, 0);
    /* An eighth of the window's height, centred, a sixth up from the
     * bottom; never wider than the window. */
    dh = height / 8;
    dw = dh * bw / bh;
    if (dw > width) {
        dw = width;
        dh = dw * bh / bw;
    }
    dx = (width - dw) / 2;
    dy = height / 6;
    GLF(BlitFramebuffer)(0, 0, bw, bh, dx, dy + dh, dx + dw, dy, GL_COLOR_BUFFER_BIT, GL_LINEAR);
    GLF(BindFramebuffer)(GL_FRAMEBUFFER, B.fbo);
    B.bound = 0;
    gdl_glb_viewport(&gdl_d3d_device()->viewport);
    return 1;
}

/* Called by gdl_gl_begin_frame at each frame end: the back buffer to the
 * window, letterboxed to its aspect. With GDL_INTERPOLATE the in-between
 * frame (d3d_interp.c) goes to the window instead, if one could be made,
 * and the back buffer is copied aside to be shown half a frame later. */
int gdl_d3d_present(int width, int height)
{
    int dh, s;
    GLuint src = B.fbo;

    if (!B.ready)
        return 0;
    gdl_glb_flush();
    if (gdl_interp_on()) {
        /* A frame held at the last frame end and never shown means the
         * game didn't wait for this one (a load): no frame in between. */
        int ok = !B.held;
        B.held = 0;
        if (gdl_interp_frame_end(ok)) {
            int w = B.vw * B.scale, h = B.h * B.scale;
            GLF(BindFramebuffer)(GL_READ_FRAMEBUFFER, B.fbo);
            GLF(BindFramebuffer)(GL_DRAW_FRAMEBUFFER, B.hfbo);
            if (B.gc.scissor != 0) {
                GLF(Disable)(GL_SCISSOR_TEST);
                B.gc.scissor = 0;
            }
            GLF(BlitFramebuffer)(0, 0, w, h, 0, 0, w, h, GL_COLOR_BUFFER_BIT, GL_NEAREST);
            B.bound = 0;
            B.held = 1;
            src = B.ifbo;
        }
    }
    dh = show(src, width, height);
    /* A new scale takes effect from the next frame, which starts with a
     * clear like every frame. */
    /* GDL_ASPECT=auto: as wide as the window shows it (up to 32:9), never
     * narrower than the game's own 4:3. A fixed aspect is checked here
     * too, so a change from Options > Graphics (gdl_config_set_aspect)
     * takes effect from the next frame. */
    if (width > 0 && height > 0) {
        int vw = gdl_config.aspect_auto ? wide_width((float)width / (float)height, B.w, B.h)
                                        : wide_width(gdl_config.aspect, B.w, B.h);
        if (vw != B.vw) {
            B.vw = vw;
            alloc_storage();
            fprintf(stderr, "gdl: widescreen: %dx%d drawn %d wide%s\n", B.w, B.h, B.vw,
                    gdl_config.aspect_auto ? " (auto)" : "");
        }
    }
    s = want_scale(dh);
    if (s != B.scale) {
        B.scale = s;
        alloc_storage();
        fprintf(stderr, "gdl: internal resolution %dx%d (%dx)\n", B.vw * s, B.h * s, s);
    }
    gdl_glb_viewport(&gdl_d3d_device()->viewport);
    return 1;
}

void gdl_glb_viewport(const D3DVIEWPORT8 *vp)
{
    if (!B.ready)
        return;
    gdl_glb_flush();
    GLF(Viewport)(gx((LONG)vp->X), (B.h - (GLint)(vp->Y + vp->Height)) * B.scale,
                  gx((LONG)(vp->X + vp->Width)) - gx((LONG)vp->X), (GLsizei)vp->Height * B.scale);
    GLF(DepthRange)(vp->MinZ, vp->MaxZ);
}

static void set_cap(int *cached, GLenum cap, int on)
{
    if (*cached == on)
        return;
    if (on)
        GLF(Enable)(cap);
    else
        GLF(Disable)(cap);
    *cached = on;
}

static void set_color_mask(DWORD cw)
{
    int m = ((cw & 0x00010000) ? 1 : 0) | ((cw & 0x00000100) ? 2 : 0) | ((cw & 0x00000001) ? 4 : 0) |
            ((cw & 0x01000000) ? 8 : 0);
    if (B.gc.color_mask == m)
        return;
    GLF(ColorMask)((GLboolean)(m & 1), (GLboolean)((m >> 1) & 1), (GLboolean)((m >> 2) & 1),
                   (GLboolean)((m >> 3) & 1));
    B.gc.color_mask = m;
}

static void set_depth_mask(int on)
{
    if (B.gc.depth_mask == on)
        return;
    GLF(DepthMask)((GLboolean)on);
    B.gc.depth_mask = on;
}

static void set_stencil_wmask(GLuint m)
{
    if (B.gc.st_wmask == m)
        return;
    GLF(StencilMask)(m);
    B.gc.st_wmask = m;
}

void gdl_glb_clear(DWORD count, const D3DRECT *rects, DWORD flags, D3DCOLOR color, float z, DWORD stencil)
{
    const D3DVIEWPORT8 *vp = &gdl_d3d_device()->viewport;
    GLbitfield mask = 0;
    float c[4];
    DWORD i, n;

    if (!B.ready)
        return;
    gdl_glb_flush();
    B.bound = 0;
    GLF(BindFramebuffer)(GL_FRAMEBUFFER, B.target);
    if (flags & D3DCLEAR_TARGET) {
        DWORD cw = ((flags & D3DCLEAR_TARGET_R) ? 0x00010000u : 0) | ((flags & D3DCLEAR_TARGET_G) ? 0x100u : 0) |
                   ((flags & D3DCLEAR_TARGET_B) ? 1u : 0) | ((flags & D3DCLEAR_TARGET_A) ? 0x01000000u : 0);
        gdl_color_to_vec4(color, c);
        GLF(ClearColor)(c[0], c[1], c[2], c[3]);
        set_color_mask(cw);
        mask |= GL_COLOR_BUFFER_BIT;
    }
    if (flags & D3DCLEAR_ZBUFFER) {
        GLF(ClearDepth)(z);
        set_depth_mask(1);
        mask |= GL_DEPTH_BUFFER_BIT;
    }
    if (flags & D3DCLEAR_STENCIL) {
        GLF(ClearStencil)((GLint)stencil);
        set_stencil_wmask(0xFF);
        mask |= GL_STENCIL_BUFFER_BIT;
    }
    if (!mask)
        return;
    set_cap(&B.gc.scissor, GL_SCISSOR_TEST, 1);
    n = rects && count ? count : 1;
    for (i = 0; i < n; i++) {
        LONG x1 = (LONG)vp->X, y1 = (LONG)vp->Y, x2 = (LONG)(vp->X + vp->Width), y2 = (LONG)(vp->Y + vp->Height);
        if (rects && count) {
            x1 = rects[i].x1, y1 = rects[i].y1, x2 = rects[i].x2, y2 = rects[i].y2;
        }
        if (x2 <= x1 || y2 <= y1)
            continue;
        GLF(Scissor)(gx(x1), (B.h - y2) * B.scale, gx(x2) - gx(x1), (y2 - y1) * B.scale);
        GLF(Clear)(mask);
    }
}

/* ---- Programs ---- */

static GLuint compile(GLenum type, const char *src)
{
    GLuint s = GLF(CreateShader)(type);
    GLint ok = 0;

    GLF(ShaderSource)(s, 1, &src, NULL);
    GLF(CompileShader)(s);
    GLF(GetShaderiv)(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[2048];
        GLF(GetShaderInfoLog)(s, sizeof(log), NULL, log);
        fprintf(stderr, "gdl: %s shader failed:\n%s\n%s\n", type == GL_VERTEX_SHADER ? "vertex" : "fragment", log,
                src);
        GLF(DeleteShader)(s);
        return 0;
    }
    return s;
}

static void *make_prog(const GdlShaderKey *key, void *user)
{
    static char vs[16384], fs[16384];
    GLuint v, f, p;
    GLint ok = 0;
    Prog *pr;
    int s;

    (void)user;
    if (gdl_gen_glsl(key, vs, sizeof(vs), fs, sizeof(fs)) != 0)
        return NULL;
    v = compile(GL_VERTEX_SHADER, vs);
    f = compile(GL_FRAGMENT_SHADER, fs);
    if (!v || !f)
        return NULL;
    p = GLF(CreateProgram)();
    GLF(AttachShader)(p, v);
    GLF(AttachShader)(p, f);
    GLF(LinkProgram)(p);
    GLF(DeleteShader)(v);
    GLF(DeleteShader)(f);
    GLF(GetProgramiv)(p, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[2048];
        GLF(GetProgramInfoLog)(p, sizeof(log), NULL, log);
        fprintf(stderr, "gdl: program link failed: %s\n", log);
        GLF(DeleteProgram)(p);
        return NULL;
    }
    pr = (Prog *)calloc(1, sizeof(*pr));
    if (!pr)
        return NULL;
    pr->id = p;
#define LOC(name) pr->name = GLF(GetUniformLocation)(p, "u_" #name)
    LOC(mvp); LOC(mv); LOC(rhw); LOC(rhwz); LOC(fog); LOC(fogcolor); LOC(tfactor); LOC(alpharef);
    LOC(mat_d); LOC(mat_a); LOC(mat_s); LOC(mat_e); LOC(ambient); LOC(power);
    LOC(lpos); LOC(ldir); LOC(ldif); LOC(lspc); LOC(lamb); LOC(latt); LOC(lspot);
#undef LOC
    GLF(UseProgram)(p);
    B.gc.prog = p;
    for (s = 0; s < GDL_MAX_STAGES; s++) {
        char name[16];
        GLint loc;
        snprintf(name, sizeof(name), "u_tex%d", s);
        loc = GLF(GetUniformLocation)(p, name);
        if (loc >= 0)
            GLF(Uniform1i)(loc, s);
    }
    gdl_glb_program_count++;
    return pr;
}

static void set_uniforms(Prog *p, const GdlUniforms *u, int nlights)
{
    /* Most draws repeat the last draw's uniforms with this program. */
    if (p->have_u && p->last_nlights == nlights && memcmp(&p->last, u, sizeof(*u)) == 0)
        return;
    p->last = *u;
    p->last_nlights = nlights;
    p->have_u = 1;
#define V4(name) if (p->name >= 0) GLF(Uniform4fv)(p->name, 1, u->name)
    if (p->mvp >= 0) GLF(UniformMatrix4fv)(p->mvp, 1, GL_FALSE, u->mvp);
    if (p->mv >= 0) GLF(UniformMatrix4fv)(p->mv, 1, GL_FALSE, u->mv);
    V4(rhw); V4(rhwz); V4(fog); V4(fogcolor); V4(tfactor);
    V4(mat_d); V4(mat_a); V4(mat_s); V4(mat_e); V4(ambient);
#undef V4
    if (p->alpharef >= 0) GLF(Uniform1f)(p->alpharef, u->alpharef);
    if (p->power >= 0) GLF(Uniform1f)(p->power, u->power);
    if (nlights) {
#define VL(name) if (p->name >= 0) GLF(Uniform4fv)(p->name, nlights, u->name[0])
        VL(lpos); VL(ldir); VL(ldif); VL(lspc); VL(lamb); VL(latt); VL(lspot);
#undef VL
    }
}

/* ---- Textures ---- */

static GLenum wrap_mode(DWORD a)
{
    switch (a) {
    case D3DTADDRESS_MIRROR: return GL_MIRRORED_REPEAT;
    case D3DTADDRESS_CLAMP:
    case D3DTADDRESS_CLAMPTOEDGE: return GL_CLAMP_TO_EDGE;
    case D3DTADDRESS_BORDER: return GL_CLAMP_TO_BORDER;
    default: return GL_REPEAT;
    }
}

static uint64_t tex_uploads, tex_upload_pixels;

/* ---- HD texture packs (docs/hd-textures.md) ----
 * A texture whose top level, as decoded, is in the pack is uploaded from
 * the pack instead: its levels as stored (BC7), or decoded to RGBA8 on a
 * GPU without BC7. GDL_HD_TEXTURES: auto (hd-textures.gtp next to gdl.ini,
 * or on the Switch in the app's folder), off, or a pack's path.
 * GDL_TEX_DUMP=<dir> writes each texture's top level once, named by its
 * key, as <key>_<w>x<h>_<fmt>.tga (32-bit, alpha kept): for checking keys
 * and packs. */

#ifdef __SWITCH__
const char *gdl_nx_path(const char *leaf);
#endif

static struct {
    int tried, off;
    GdlTexPack *pack;
    int bc7; /* 1 the GPU takes BC7, -1 it doesn't, 0 not tried yet */
    unsigned char *buf;
    size_t cap;
    uint32_t *rgba;
    size_t rgba_cap;
    const char *dump;
    uint64_t *dumped;
    size_t ndumped, dumped_cap;
    uint64_t used, missed;
    /* For the log (gdl_hd_textures_report): the pack's textures on the GPU
     * now and at most, and the time spent reading and uploading them. */
    uint64_t gpu_bytes, gpu_peak;
    double ms_total, ms_max;
} HD;

static int hd_try(const char *path)
{
    if (!path || !*path)
        return 0;
    HD.pack = gdl_texpack_open(path);
    if (HD.pack) {
        const GdlTexPackHeader *h = gdl_texpack_header(HD.pack);
        printf("gdl: hd textures: %s (%u textures, %ux)\n", path, (unsigned)h->count, (unsigned)h->scale);
    }
    return HD.pack != NULL;
}

static void hd_open(void)
{
    const char *v = gdl_setting("GDL_HD_TEXTURES");
    const char *d = getenv("GDL_TEX_DUMP");

    HD.tried = 1;
    HD.dump = d && *d ? d : NULL;
    HD.off = v && SDL_strcasecmp(v, "off") == 0;
    if (HD.off)
        return;
    if (v && *v && SDL_strcasecmp(v, "auto") != 0) {
        if (!hd_try(v))
            printf("gdl: hd textures: %s is not a texture pack\n", v);
        return;
    }
    {
        char path[1024];
        const char *cfg = gdl_config_path();
        size_t n = cfg ? strlen(cfg) : 0;
        while (n > 0 && cfg[n - 1] != '/' && cfg[n - 1] != '\\')
            n--;
        if (n > 0 && n + sizeof GDL_TEXPACK_FILE < sizeof path) {
            snprintf(path, sizeof path, "%.*s%s", (int)n, cfg, GDL_TEXPACK_FILE);
            if (hd_try(path))
                return;
        }
    }
#ifdef __SWITCH__
    hd_try(gdl_nx_path("/" GDL_TEXPACK_FILE));
#endif
}

static void hd_dump(uint64_t key, int w, int h, uint32_t fmt, const uint32_t *rgba)
{
    char path[1024];
    unsigned char hdr[18];
    FILE *f;
    size_t i;

    for (i = 0; i < HD.ndumped; i++)
        if (HD.dumped[i] == key)
            return;
    if (HD.ndumped == HD.dumped_cap) {
        size_t nc = HD.dumped_cap ? HD.dumped_cap * 2 : 256;
        uint64_t *nd = (uint64_t *)realloc(HD.dumped, nc * sizeof(uint64_t));
        if (!nd)
            return;
        HD.dumped = nd;
        HD.dumped_cap = nc;
    }
    HD.dumped[HD.ndumped++] = key;
    snprintf(path, sizeof(path), "%s/%016llx_%dx%d_%s.tga", HD.dump, (unsigned long long)key, w, h,
             gdl_texfmt_name(fmt));
    f = fopen(path, "wb");
    if (!f)
        return;
    memset(hdr, 0, sizeof(hdr));
    hdr[2] = 2;
    hdr[12] = (unsigned char)w; hdr[13] = (unsigned char)(w >> 8);
    hdr[14] = (unsigned char)h; hdr[15] = (unsigned char)(h >> 8);
    hdr[16] = 32;
    hdr[17] = 0x28; /* top-left origin, 8 alpha bits */
    fwrite(hdr, 1, sizeof(hdr), f);
    for (i = 0; i < (size_t)w * (size_t)h; i++) {
        const unsigned char *s = (const unsigned char *)(rgba + i);
        unsigned char px[4];
        px[0] = s[2]; px[1] = s[1]; px[2] = s[0]; px[3] = s[3];
        fwrite(px, 1, 4, f);
    }
    fclose(f);
}

void gdl_hd_textures_report(void)
{
    if (!HD.pack)
        return;
    printf("gdl: hd textures: %llu from the pack, %llu not in it; %.1f MB on the GPU (%.1f MB at most); "
           "%.0f ms reading and uploading, %.1f ms at most\n",
           (unsigned long long)HD.used, (unsigned long long)HD.missed, HD.gpu_bytes / 1048576.0,
           HD.gpu_peak / 1048576.0, HD.ms_total, HD.ms_max);
}

int gdl_hd_textures_off(void)
{
    const char *v;

    if (HD.tried)
        return HD.off;
    v = gdl_setting("GDL_HD_TEXTURES");
    return v && SDL_strcasecmp(v, "off") == 0;
}

/* Uploads t from the pack if its top level (rgba) is there; 1 if it was. */
static int hd_upload(GdlTexture *t, const uint32_t *rgba)
{
    const GdlTexPackEntry *e;
    const unsigned char *p;
    uint64_t key, t0, gpu = 0;
    int w, h, l;
    double ms;

    if (!HD.tried)
        hd_open();
    if (!HD.pack && !HD.dump)
        return 0;
    key = gdl_texpack_key(rgba, t->level_w[0], t->level_h[0]);
    if (HD.dump)
        hd_dump(key, t->level_w[0], t->level_h[0], t->fmt, rgba);
    if (!HD.pack)
        return 0;
    e = gdl_texpack_find(HD.pack, key);
    if (!e || e->levels < 1 || e->levels > 16) {
        HD.missed++;
        return 0;
    }
    t0 = SDL_GetPerformanceCounter();
    if (e->size > HD.cap) {
        unsigned char *nb = (unsigned char *)realloc(HD.buf, e->size);
        if (!nb)
            return 0;
        HD.buf = nb;
        HD.cap = e->size;
    }
    if (gdl_texpack_read(HD.pack, e, HD.buf) != 0)
        return 0;
    p = HD.buf;
    w = e->width;
    h = e->height;
    for (l = 0; l < e->levels; l++) {
        uint32_t sz = gdl_texpack_level_size(e->format, w, h);
        if (p + sz > HD.buf + e->size)
            break;
        if (e->format == GDL_TEXPACK_BC7 && HD.bc7 >= 0) {
            int tries = 16;
            while (HD.bc7 == 0 && tries-- > 0 && GLF(GetError)() != GL_NO_ERROR) {
            }
            GLF(CompressedTexImage2D)(GL_TEXTURE_2D, l, GL_COMPRESSED_RGBA_BPTC_UNORM, w, h, 0, (GLsizei)sz, p);
            if (HD.bc7 == 0) {
                HD.bc7 = GLF(GetError)() == GL_NO_ERROR ? 1 : -1;
                if (HD.bc7 < 0)
                    printf("gdl: hd textures: the GPU has no BC7; decoding them instead\n");
            }
        }
        if (e->format == GDL_TEXPACK_BC7 && HD.bc7 < 0) {
            size_t need = (size_t)w * (size_t)h;
            if (need > HD.rgba_cap) {
                uint32_t *nb = (uint32_t *)realloc(HD.rgba, need * 4);
                if (!nb)
                    return 0;
                HD.rgba = nb;
                HD.rgba_cap = need;
            }
            gdl_texpack_bc7_to_rgba(p, w, h, HD.rgba);
            GLF(TexImage2D)(GL_TEXTURE_2D, l, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, HD.rgba);
        } else if (e->format == GDL_TEXPACK_RGBA8) {
            GLF(TexImage2D)(GL_TEXTURE_2D, l, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, p);
        }
        gpu += e->format == GDL_TEXPACK_BC7 && HD.bc7 >= 0 ? sz : (uint64_t)w * h * 4;
        p += sz;
        w = w > 1 ? w / 2 : 1;
        h = h > 1 ? h / 2 : 1;
    }
    if (l == 0)
        return 0;
    GLF(TexParameteri)(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, l - 1);
    t->hd = 1;
    HD.gpu_bytes += gpu;
    t->hd_bytes = (uint32_t)gpu;
    if (HD.gpu_bytes > HD.gpu_peak)
        HD.gpu_peak = HD.gpu_bytes;
    ms = (double)(SDL_GetPerformanceCounter() - t0) * 1000.0 / (double)SDL_GetPerformanceFrequency();
    HD.ms_total += ms;
    if (ms > HD.ms_max)
        HD.ms_max = ms;
    HD.used++;
    return 1;
}

static void upload_texture(GdlTexture *t, const GdlPalette *pal)
{
    uint32_t palette[256];
    int l, glyph = -1, piece = -1, face;

    tex_uploads++;
    tex_upload_pixels += (uint64_t)t->width * (uint64_t)t->height;
    size_t need = (size_t)t->width * (size_t)t->height;

    if (!t->gl_tex) {
        GLF(GenTextures)(1, &t->gl_tex);
        t->samp_wrap_s = t->samp_wrap_t = t->samp_min = t->samp_mag = t->samp_aniso = 0;
    }
    if (need > B.decode_cap) {
        uint32_t *nb = (uint32_t *)realloc(B.decode, need * sizeof(uint32_t));
        if (!nb)
            return;
        B.decode = nb;
        B.decode_cap = need;
    }
    memset(palette, 0, sizeof(palette));
    if (pal)
        memcpy(palette, pal->colors, (size_t)pal->count * sizeof(uint32_t));
    GLF(BindTexture)(GL_TEXTURE_2D, t->gl_tex);
    HD.gpu_bytes -= t->hd_bytes;
    t->hd_bytes = 0;
    t->hd = 0;
    for (l = 0; l < t->levels; l++) {
        int w = t->level_w[l], h = t->level_h[l];
        if (glyph >= 0) {
            gdl_button_glyph_level(glyph, l, w, h, B.decode);
        } else if (piece >= 0) {
            gdl_controller_piece_level(piece, l, w, h, B.decode);
        } else {
            if (gdl_texfmt_decode(t->fmt, t->mem + t->level_off[l], w, h, t->level_pitch[l],
                                  t->paletted ? palette : NULL, B.decode) != 0)
                memset(B.decode, 0xFF, (size_t)w * (size_t)h * 4);
            /* The game's face-button pictures, as the Switch's or as the
             * remapped buttons (button_glyphs.c), before an HD pack's copy,
             * which is the Xbox picture upscaled. */
            else if (l == 0 && t->paletted && (face = gdl_button_glyph_face(t, B.decode)) >= 0) {
                t->glyph_face = face + 1;
                gdl_button_glyph_keep(face, B.decode);
                t->glyph_sig = gdl_button_glyph_sig(face);
                if (gdl_button_glyph_swapped(face)) {
                    glyph = face;
                    gdl_button_glyph_level(glyph, 0, w, h, B.decode);
                } else if (hd_upload(t, B.decode)) {
                    t->dirty = 0;
                    t->upload_pal = pal;
                    t->upload_pal_ver = pal ? pal->version : 0;
                    return;
                }
            }
            /* And the controller picture, as a Pro Controller (controller_picture.c). */
            else if (l == 0 && t->paletted && gdl_button_glyphs_on() &&
                     (piece = gdl_controller_piece(t)) >= 0)
                gdl_controller_piece_level(piece, 0, w, h, B.decode);
            else if (l == 0 && hd_upload(t, B.decode)) {
                t->dirty = 0;
                t->upload_pal = pal;
                t->upload_pal_ver = pal ? pal->version : 0;
                return;
            }
        }
        GLF(TexImage2D)(GL_TEXTURE_2D, l, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, B.decode);
    }
    GLF(TexParameteri)(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, t->levels - 1);
    t->dirty = 0;
    t->upload_pal = pal;
    t->upload_pal_ver = pal ? pal->version : 0;
}

static void bind_stage(int s, GdlTexture *t, const GdlPalette *pal, const DWORD *ts)
{
    GLenum ws, wt, mag, min;

    if (B.gc.unit != s) {
        GLF(ActiveTexture)(GL_TEXTURE0 + (GLenum)s);
        B.gc.unit = s;
    }
    /* A face-button picture whose button was remapped since its upload. */
    if (t->glyph_face && t->glyph_sig != gdl_button_glyph_sig(t->glyph_face - 1))
        t->dirty = 1;
    if (t->dirty || (t->paletted && (t->upload_pal != pal || (pal && t->upload_pal_ver != pal->version)))) {
        upload_texture(t, pal);
        B.gc.tex[s] = t->gl_tex;
    }
    if (B.gc.tex[s] != t->gl_tex) {
        GLF(BindTexture)(GL_TEXTURE_2D, t->gl_tex);
        B.gc.tex[s] = t->gl_tex;
    }
    ws = wrap_mode(ts[D3DTSS_ADDRESSU]);
    wt = wrap_mode(ts[D3DTSS_ADDRESSV]);
    mag = ts[D3DTSS_MAGFILTER] == D3DTEXF_POINT ? GL_NEAREST : GL_LINEAR;
    min = ts[D3DTSS_MINFILTER] == D3DTEXF_POINT ? GL_NEAREST : GL_LINEAR;
    if (t->levels > 1 && ts[D3DTSS_MIPFILTER] != D3DTEXF_NONE) {
        int lin = ts[D3DTSS_MIPFILTER] != D3DTEXF_POINT;
        min = min == GL_NEAREST ? (lin ? GL_NEAREST_MIPMAP_LINEAR : GL_NEAREST_MIPMAP_NEAREST)
                                : (lin ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR_MIPMAP_NEAREST);
    }
    /* An HD texture is several times the game's size, so it is always
     * drawn through its mips, even where the game's own had none. */
    if (t->hd && (min == GL_LINEAR || min == GL_NEAREST))
        min = min == GL_LINEAR ? GL_LINEAR_MIPMAP_LINEAR : GL_NEAREST_MIPMAP_NEAREST;
    if (t->samp_wrap_s != ws) {
        GLF(TexParameteri)(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, (GLint)ws);
        t->samp_wrap_s = ws;
    }
    if (t->samp_wrap_t != wt) {
        GLF(TexParameteri)(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, (GLint)wt);
        t->samp_wrap_t = wt;
    }
    if (t->samp_mag != mag) {
        GLF(TexParameteri)(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, (GLint)mag);
        t->samp_mag = mag;
    }
    if (t->samp_min != min) {
        GLF(TexParameteri)(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, (GLint)min);
        t->samp_min = min;
    }
    /* GDL_ANISOTROPY on smoothed textures; point-sampled ones stay as the
     * game set them. */
    if (B.aniso > 1) {
        uint32_t a = min == GL_NEAREST || min == GL_NEAREST_MIPMAP_NEAREST ? 1u : (uint32_t)B.aniso;
        if (t->samp_aniso != a) {
            GLfloat f = (GLfloat)a;
            GLF(TexParameterfv)(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY, &f);
            t->samp_aniso = a;
        }
    }
    if (ws == GL_CLAMP_TO_BORDER) {
        float c[4];
        gdl_color_to_vec4(ts[D3DTSS_BORDERCOLOR], c);
        GLF(TexParameterfv)(GL_TEXTURE_2D, GL_TEXTURE_BORDER_COLOR, c);
    }
}

void gdl_glb_texture_free(GdlTexture *t)
{
    int s;

    if (OV.tex == t)
        OV.tex = NULL; /* its surface is gone: the overlay is off */
    HD.gpu_bytes -= t->hd_bytes;
    t->hd_bytes = 0;

    if (!B.ready || !t->gl_tex)
        return;
    gdl_glb_flush();
    for (s = 0; s < GDL_MAX_STAGES; s++)
        if (B.gc.tex[s] == t->gl_tex)
            B.gc.tex[s] = (GLuint)-1;
    GLF(DeleteTextures)(1, &t->gl_tex);
    t->gl_tex = 0;
}

/* ---- Draw ---- */

static void apply_render_state(const DWORD *rs)
{
    int blend = rs[D3DRS_ALPHABLENDENABLE] != 0;
    int depth = rs[D3DRS_ZENABLE] != D3DZB_FALSE;

    set_cap(&B.gc.scissor, GL_SCISSOR_TEST, 0);
    set_cap(&B.gc.blend, GL_BLEND, blend);
    if (blend) {
        GLenum s = (GLenum)rs[D3DRS_SRCBLEND], d = (GLenum)rs[D3DRS_DESTBLEND], eq = (GLenum)rs[D3DRS_BLENDOP];
        if (B.gc.blend_s != s || B.gc.blend_d != d) {
            GLF(BlendFunc)(s, d);
            B.gc.blend_s = s;
            B.gc.blend_d = d;
        }
        if (B.gc.blend_eq != eq) {
            GLF(BlendEquation)(eq);
            B.gc.blend_eq = eq;
        }
    }
    set_cap(&B.gc.depth_test, GL_DEPTH_TEST, depth);
    if (depth && B.gc.depth_func != (GLenum)rs[D3DRS_ZFUNC]) {
        GLF(DepthFunc)((GLenum)rs[D3DRS_ZFUNC]);
        B.gc.depth_func = (GLenum)rs[D3DRS_ZFUNC];
    }
    set_depth_mask(depth && rs[D3DRS_ZWRITEENABLE] != 0);
    set_color_mask(rs[D3DRS_COLORWRITEENABLE]);
    /* D3D culls faces wound like CULLMODE; call that winding GL's front. */
    set_cap(&B.gc.cull, GL_CULL_FACE, rs[D3DRS_CULLMODE] == D3DCULL_CW || rs[D3DRS_CULLMODE] == D3DCULL_CCW);
    if (B.gc.cull && B.gc.front_face != (GLenum)rs[D3DRS_CULLMODE]) {
        GLF(FrontFace)((GLenum)rs[D3DRS_CULLMODE]);
        GLF(CullFace)(GL_FRONT);
        B.gc.front_face = (GLenum)rs[D3DRS_CULLMODE];
    }
    set_cap(&B.gc.stencil, GL_STENCIL_TEST, rs[D3DRS_STENCILENABLE] != 0);
    if (B.gc.stencil) {
        GLenum f = (GLenum)rs[D3DRS_STENCILFUNC];
        GLint ref = (GLint)rs[D3DRS_STENCILREF];
        GLuint m = (GLuint)rs[D3DRS_STENCILMASK];
        if (B.gc.st_func != f || B.gc.st_ref != ref || B.gc.st_mask != m) {
            GLF(StencilFunc)(f, ref, m);
            B.gc.st_func = f, B.gc.st_ref = ref, B.gc.st_mask = m;
        }
        if (B.gc.st_fail != rs[D3DRS_STENCILFAIL] || B.gc.st_zfail != rs[D3DRS_STENCILZFAIL] ||
            B.gc.st_pass != rs[D3DRS_STENCILPASS]) {
            GLF(StencilOp)((GLenum)rs[D3DRS_STENCILFAIL], (GLenum)rs[D3DRS_STENCILZFAIL],
                           (GLenum)rs[D3DRS_STENCILPASS]);
            B.gc.st_fail = (GLenum)rs[D3DRS_STENCILFAIL];
            B.gc.st_zfail = (GLenum)rs[D3DRS_STENCILZFAIL];
            B.gc.st_pass = (GLenum)rs[D3DRS_STENCILPASS];
        }
        set_stencil_wmask((GLuint)rs[D3DRS_STENCILWRITEMASK]);
    }
}

/* Copies n bytes into the ring bound at target, at the next multiple of
 * align, and returns where; -1 if it can't. Past the end the ring starts
 * again on fresh storage (orphaned), so a draw never writes over bytes an
 * earlier draw may still be reading. */
static int stream_mode; /* 0 unset, 1 BufferSubData, 2 unsynchronized map */

static GLintptr stream(GLenum target, GLintptr *off, const void *data, size_t n, size_t align)
{
    GLintptr o = (GLintptr)((((size_t)*off + align - 1) / align) * align);
    int wrap;

    if (n == 0 || n > RING_BYTES)
        return -1;
    if (B.persistent) {
        int k = target == GL_ARRAY_BUFFER ? 0 : 1, q;
        if ((size_t)o + n > RING_BYTES)
            o = 0;
        /* Entering a new quarter: fence the one being left, and wait until
         * the GPU has finished with what was drawn from this one last time
         * round (the ring is 16 MB; a frame uses well under one). */
        q = (int)(((size_t)o + n - 1) / RING_QUARTER);
        if (q != B.ring[k].quarter) {
            int from = B.ring[k].quarter;
            if (B.ring[k].fence[from])
                GLF(DeleteSync)(B.ring[k].fence[from]);
            B.ring[k].fence[from] = GLF(FenceSync)(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
            while (from != q) {
                from = (from + 1) & 3;
                if (B.ring[k].fence[from]) {
                    GLF(ClientWaitSync)(B.ring[k].fence[from], GL_SYNC_FLUSH_COMMANDS_BIT, 1000000000ull);
                    GLF(DeleteSync)(B.ring[k].fence[from]);
                    B.ring[k].fence[from] = 0;
                }
            }
            B.ring[k].quarter = q;
        }
        memcpy(B.ring[k].map + o, data, n);
        *off = o + (GLintptr)n;
        return o;
    }
    if (!stream_mode) {
        /* GDL_GFX_STREAM=map or subdata. Mapping is cheap on Mesa (the
         * Switch) and costly on desktop drivers, where BufferSubData is. */
        const char *e = getenv("GDL_GFX_STREAM");
#ifdef __SWITCH__
        stream_mode = e && strcmp(e, "subdata") == 0 ? 1 : 2;
#else
        stream_mode = e && strcmp(e, "map") == 0 ? 2 : 1;
#endif
    }
    wrap = (size_t)o + n > RING_BYTES;
    if (wrap)
        o = 0;
    if (stream_mode == 2) {
        GLbitfield f = GL_MAP_WRITE_BIT | (wrap ? GL_MAP_INVALIDATE_BUFFER_BIT
                                                : GL_MAP_INVALIDATE_RANGE_BIT | GL_MAP_UNSYNCHRONIZED_BIT);
        void *p = GLF(MapBufferRange)(target, o, (GLsizeiptr)n, f);
        if (!p)
            return -1;
        memcpy(p, data, n);
        GLF(UnmapBuffer)(target);
    } else {
        if (wrap)
            GLF(BufferData)(target, RING_BYTES, NULL, GL_STREAM_DRAW);
        GLF(BufferSubData)(target, o, (GLsizeiptr)n, data);
    }
    *off = o + (GLintptr)n;
    return o;
}

static void set_attribs(const GdlFvfLayout *l)
{
    int i, stride = l->stride;

#define ATTR(loc, off, n, type, norm)                                                                  \
    do {                                                                                               \
        if ((off) >= 0) {                                                                              \
            GLF(EnableVertexAttribArray)(loc);                                                         \
            GLF(VertexAttribPointer)(loc, n, type, norm, stride, (const void *)(intptr_t)(off));       \
        } else {                                                                                       \
            GLF(DisableVertexAttribArray)(loc);                                                        \
        }                                                                                              \
    } while (0)
    ATTR(0, l->pos_off, l->pos_comps, GL_FLOAT, GL_FALSE);
    ATTR(1, l->normal_off, 3, GL_FLOAT, GL_FALSE);
    ATTR(2, l->diffuse_off, 4, GL_UNSIGNED_BYTE, GL_TRUE);
    ATTR(3, l->specular_off, 4, GL_UNSIGNED_BYTE, GL_TRUE);
    for (i = 0; i < 4; i++)
        ATTR((GLuint)(4 + i), i < l->ntex ? l->tex_off[i] : -1, l->tex_comps[i] ? l->tex_comps[i] : 2, GL_FLOAT,
             GL_FALSE);
#undef ATTR
}

/* The GL side of one draw, with the state it was made under: shader key,
 * uniforms, D3D render and texture state, textures and palettes. */
/* GL draws made, and the draws the game asked for (gdl_glb_report). */
static uint64_t gl_draws, game_draws, gl_ticks;
static uint64_t why_n[8]; /* GDL_GFX_WHY */

static void submit_gl(const GdlShaderKey *key, const GdlFvfLayout *layout, const GdlUniforms *u, const DWORD *rs,
                      const DWORD (*ts)[D3DTSS_MAX], GdlTexture *const *tex, const GdlPalette *const *pal,
                      unsigned gl_mode, const uint8_t *verts, size_t vbytes, const uint32_t *idx, int nidx,
                      int count);

static void submit(const GdlShaderKey *key, const GdlFvfLayout *layout, const GdlUniforms *u, const DWORD *rs,
                   const DWORD (*ts)[D3DTSS_MAX], GdlTexture *const *tex, const GdlPalette *const *pal,
                   unsigned gl_mode, const uint8_t *verts, size_t vbytes, const uint32_t *idx, int nidx, int count)
{
    uint64_t t0 = SDL_GetPerformanceCounter();
    submit_gl(key, layout, u, rs, ts, tex, pal, gl_mode, verts, vbytes, idx, nidx, count);
    gl_ticks += SDL_GetPerformanceCounter() - t0;
    gl_draws++;
}

/* Running totals, for the interpolation report's second-pass share. */
void gdl_glb_counts(uint64_t *game, uint64_t *gl, uint64_t *ticks)
{
    *game = game_draws;
    *gl = gl_draws;
    *ticks = gl_ticks;
}

void gdl_glb_report(void)
{
    if (!game_draws)
        return;
    if (why_n[7])
        fprintf(stderr, "gdl: gfx: of %llu state checks: key %llu, mvp %llu, other uniforms %llu, texture %llu, "
                        "palette %llu, render state %llu, texture state %llu\n",
                (unsigned long long)why_n[7], (unsigned long long)why_n[0], (unsigned long long)why_n[1],
                (unsigned long long)why_n[2], (unsigned long long)why_n[3], (unsigned long long)why_n[4],
                (unsigned long long)why_n[5], (unsigned long long)why_n[6]);
    fprintf(stderr, "gdl: gfx: %llu texture uploads, %llu pixels\n", (unsigned long long)tex_uploads,
            (unsigned long long)tex_upload_pixels);
    fprintf(stderr, "gdl: gfx: %llu draws from the game, %llu to GL (%.1f each), %.2f s in GL submits\n",
            (unsigned long long)game_draws, (unsigned long long)gl_draws, (double)game_draws / (gl_draws ? gl_draws : 1),
            (double)gl_ticks / (double)SDL_GetPerformanceFrequency());
}

static void submit_gl(const GdlShaderKey *key, const GdlFvfLayout *layout, const GdlUniforms *u, const DWORD *rs,
                      const DWORD (*ts)[D3DTSS_MAX], GdlTexture *const *tex, const GdlPalette *const *pal,
                      unsigned gl_mode, const uint8_t *verts, size_t vbytes, const uint32_t *idx, int nidx,
                      int count)
{
    size_t stride = (size_t)layout->stride;
    GLintptr vo, io;
    Prog *p;
    int s;

    p = (Prog *)gdl_prog_cache_get(&B.cache, key, make_prog, NULL);
    if (!p)
        return;
    /* The FBO, VAO and ring stay bound between draws; present, clear and
     * read-back clear B.bound when they bind something else. */
    if (!B.bound) {
        GLF(BindFramebuffer)(GL_FRAMEBUFFER, B.target);
        GLF(BindVertexArray)(B.vao);
        GLF(BindBuffer)(GL_ARRAY_BUFFER, B.vbo);
        B.bound = 1;
    }
    apply_render_state(rs);
    if (B.gc.prog != p->id) {
        GLF(UseProgram)(p->id);
        B.gc.prog = p->id;
    }
    set_uniforms(p, u, key->nlights);
    for (s = 0; s < GDL_MAX_STAGES; s++)
        if (key->stage[s].has_tex && tex[s])
            bind_stage(s, tex[s], pal[s], ts[s]);

    vo = stream(GL_ARRAY_BUFFER, &B.voff, verts, vbytes, stride);
    if (vo < 0)
        return;
    /* The pointers start at the ring's start; each draw's vertices sit at a
     * whole number of strides from it. */
    if (!B.have_layout || memcmp(&B.layout, layout, sizeof(B.layout)) != 0) {
        set_attribs(layout);
        B.layout = *layout;
        B.have_layout = 1;
    }
    if (idx) {
        io = stream(GL_ELEMENT_ARRAY_BUFFER, &B.ioff, idx, (size_t)nidx * 4, 4);
        if (io < 0)
            return;
        GLF(DrawElementsBaseVertex)(gl_mode, nidx, GL_UNSIGNED_INT, (const void *)io, (GLint)(vo / (GLintptr)stride));
    } else {
        GLF(DrawArrays)(gl_mode, (GLint)(vo / (GLintptr)stride), count);
    }
}

/* Batching. The game draws a few vertices at a time (about 4,800 draws a
 * frame of 4 to 5 vertices in the replays), most of them in the same state
 * as the draw before. Each GL draw has a fixed cost that dominates on the
 * Switch, so consecutive non-indexed triangle draws in identical state
 * (the shader key, uniforms, D3D render and texture state, textures and
 * palettes) are gathered into one indexed triangle list and drawn when the
 * state changes or something needs the picture (gdl_glb_flush). Draws keep
 * their order, so the picture is the same. GDL_GFX_BATCH=0 turns it off. */
#define BATCH_VERTS 65536
static struct {
    int n, on;
    GdlShaderKey key;
    GdlFvfLayout layout;
    GdlUniforms u;
    DWORD rs[D3DRS_MAX];
    DWORD ts[GDL_MAX_STAGES][D3DTSS_MAX];
    GdlTexture *tex[GDL_MAX_STAGES];
    const GdlPalette *pal[GDL_MAX_STAGES];
    uint8_t *v;
    size_t vlen, vcap;
    uint32_t nverts;
    uint32_t *idx;
    size_t ilen, icap;
} Q;

void gdl_glb_flush(void)
{
    if (!Q.n)
        return;
    Q.n = 0;
    if (!B.ready)
        return;
    submit(&Q.key, &Q.layout, &Q.u, Q.rs, (const DWORD(*)[D3DTSS_MAX])Q.ts, Q.tex, Q.pal, GL_TRIANGLES, Q.v,
           Q.vlen, Q.idx, (int)Q.ilen, 0);
}

/* GDL_GFX_WHY=1: which state broke each batch, for the report. */
static int why_on = -1;
static void why(const GdlDraw *d, const struct D3DDevice *dev)
{
    int s, t = 0, p = 0;
    for (s = 0; s < GDL_MAX_STAGES; s++)
        t |= Q.tex[s] != dev->texture[s], p |= Q.pal[s] != dev->palette[s];
    why_n[0] += memcmp(&Q.key, d->key, sizeof(Q.key)) != 0;
    why_n[1] += memcmp(Q.u.mvp, d->u->mvp, sizeof(Q.u.mvp)) != 0;
    why_n[2] += memcmp(&Q.u, d->u, sizeof(Q.u)) != 0 && memcmp(Q.u.mvp, d->u->mvp, sizeof(Q.u.mvp)) == 0;
    why_n[3] += t;
    why_n[4] += p;
    why_n[5] += memcmp(Q.rs, D3D__RenderState, sizeof(Q.rs)) != 0;
    why_n[6] += memcmp(Q.ts, D3D__TextureState, sizeof(Q.ts)) != 0;
    why_n[7]++;
    {
        /* Breaks where only stage 0's texture or palette differs, and how
         * many of those swap for a texture of the same size and format. */
        static uint64_t only, dims, sizes[10][10];
        int other = memcmp(&Q.key, d->key, sizeof(Q.key)) != 0 || memcmp(&Q.u, d->u, sizeof(Q.u)) != 0 ||
                    memcmp(Q.ts, D3D__TextureState, sizeof(Q.ts)) != 0 ||
                    memcmp(Q.rs, D3D__RenderState, D3DRS_CULLMODE * sizeof(DWORD)) != 0;
        for (s = 1; s < GDL_MAX_STAGES; s++)
            other |= Q.tex[s] != dev->texture[s] || Q.pal[s] != dev->palette[s];
        if (!other && (t || p) && Q.tex[0] && dev->texture[0]) {
            const GdlTexture *a = Q.tex[0], *b = dev->texture[0];
            int lw = 0, lh = 0;
            only++;
            dims += a->width == b->width && a->height == b->height && a->fmt == b->fmt && a->levels == b->levels;
            while ((1 << lw) < b->width && lw < 9)
                lw++;
            while ((1 << lh) < b->height && lh < 9)
                lh++;
            sizes[lw][lh]++;
        }
        if (why_n[7] % 1000000 == 0) {
            fprintf(stderr, "gdl: gfx: breaks on stage 0 texture or palette alone: %llu, same size and format: %llu\n",
                    (unsigned long long)only, (unsigned long long)dims);
            for (s = 0; s < 100; s++)
                if (sizes[s / 10][s % 10] > only / 50)
                    fprintf(stderr, "gdl: gfx:   %dx%d: %llu\n", 1 << (s / 10), 1 << (s % 10),
                            (unsigned long long)sizes[s / 10][s % 10]);
        }
    }
}

static int same_state(const GdlDraw *d, const struct D3DDevice *dev)
{
    int s;
    if (why_on < 0) {
        const char *e = getenv("GDL_GFX_WHY");
        why_on = e && *e == '1';
    }
    if (why_on)
        why(d, dev);
    if (memcmp(&Q.key, d->key, sizeof(Q.key)) != 0 || memcmp(&Q.layout, d->layout, sizeof(Q.layout)) != 0 ||
        memcmp(&Q.u, d->u, sizeof(Q.u)) != 0)
        return 0;
    for (s = 0; s < GDL_MAX_STAGES; s++)
        if (Q.tex[s] != dev->texture[s] || Q.pal[s] != dev->palette[s])
            return 0;
    /* The game flips CULLMODE between CW and CCW from one draw to the next
     * (about half of all draws); a draw culled the other way joins the
     * batch with its triangles reversed (batch_append). The shaders don't
     * read the facing, so only the culling sees the winding. */
    if (Q.rs[D3DRS_CULLMODE] != D3D__RenderState[D3DRS_CULLMODE] &&
        (Q.rs[D3DRS_CULLMODE] == D3DCULL_NONE || D3D__RenderState[D3DRS_CULLMODE] == D3DCULL_NONE))
        return 0;
    return memcmp(Q.rs, D3D__RenderState, D3DRS_CULLMODE * sizeof(DWORD)) == 0 &&
           memcmp(Q.rs + D3DRS_CULLMODE + 1, D3D__RenderState + D3DRS_CULLMODE + 1,
                  (D3DRS_MAX - D3DRS_CULLMODE - 1) * sizeof(DWORD)) == 0 &&
           memcmp(Q.ts, D3D__TextureState, sizeof(Q.ts)) == 0;
}

static int grow(void **buf, size_t *cap, size_t need)
{
    size_t n = *cap ? *cap : 4096;
    void *nb;
    if (need <= *cap)
        return 1;
    while (n < need)
        n *= 2;
    nb = realloc(*buf, n);
    if (!nb)
        return 0;
    *buf = nb;
    *cap = n;
    return 1;
}

/* Appends a non-indexed list, strip or fan as triangles; 0 if it can't. */
static int batch_append(const GdlDraw *d)
{
    size_t stride = (size_t)d->layout->stride, vb = stride * (size_t)d->count;
    int ntri = d->gl_mode == GL_TRIANGLES ? d->count / 3 : d->count - 2, i;
    uint32_t base = Q.nverts, *o;
    int flip = D3D__RenderState[D3DRS_CULLMODE] != Q.rs[D3DRS_CULLMODE];

    if (ntri <= 0)
        return 1;
    if (!grow((void **)&Q.v, &Q.vcap, Q.vlen + vb) ||
        !grow((void **)&Q.idx, &Q.icap, (Q.ilen + (size_t)ntri * 3) * sizeof(uint32_t)))
        return 0;
    memcpy(Q.v + Q.vlen, d->vertices + stride * (size_t)d->first, vb);
    Q.vlen += vb;
    Q.nverts += (uint32_t)d->count;
    o = Q.idx + Q.ilen;
    for (i = 0; i < ntri; i++, o += 3) {
        uint32_t a, b, c;
        if (d->gl_mode == GL_TRIANGLES)
            a = 3u * (uint32_t)i, b = a + 1, c = a + 2;
        else if (d->gl_mode == GL_TRIANGLE_FAN)
            a = 0, b = (uint32_t)i + 1, c = (uint32_t)i + 2;
        else if (i & 1) /* strips alternate winding, as GL draws them */
            a = (uint32_t)i + 1, b = (uint32_t)i, c = (uint32_t)i + 2;
        else
            a = (uint32_t)i, b = (uint32_t)i + 1, c = (uint32_t)i + 2;
        if (flip)
            o[0] = base + a, o[1] = base + c, o[2] = base + b;
        else
            o[0] = base + a, o[1] = base + b, o[2] = base + c;
    }
    Q.ilen += (size_t)ntri * 3;
    return 1;
}

void gdl_glb_draw(const GdlDraw *d)
{
    struct D3DDevice *dev = gdl_d3d_device();
    GdlTexture *tex[GDL_MAX_STAGES];
    const GdlPalette *pal[GDL_MAX_STAGES];
    size_t stride;
    int s;

    if (!B.ready)
        return;
    game_draws++;
    if (!Q.on) {
        const char *e = getenv("GDL_GFX_BATCH");
        Q.on = e && *e == '0' ? -1 : 1;
    }
    if (Q.on > 0 && !d->indices &&
        (d->gl_mode == GL_TRIANGLES || d->gl_mode == GL_TRIANGLE_STRIP || d->gl_mode == GL_TRIANGLE_FAN)) {
        /* Like the draw before, which is in the batch: only the culling
         * may need a look (same_state allows CW against CCW). */
        int like = d->same_as_last ||
                   (d->same_but_cull && Q.rs[D3DRS_CULLMODE] != D3DCULL_NONE &&
                    D3D__RenderState[D3DRS_CULLMODE] != D3DCULL_NONE);
        if (Q.n && ((!like && !same_state(d, dev)) || Q.nverts + (uint32_t)d->count > BATCH_VERTS))
            gdl_glb_flush();
        if (!Q.n) {
            Q.key = *d->key;
            Q.layout = *d->layout;
            Q.u = *d->u;
            memcpy(Q.rs, D3D__RenderState, sizeof(Q.rs));
            memcpy(Q.ts, D3D__TextureState, sizeof(Q.ts));
            for (s = 0; s < GDL_MAX_STAGES; s++)
                Q.tex[s] = dev->texture[s], Q.pal[s] = dev->palette[s];
            Q.vlen = Q.ilen = 0;
            Q.nverts = 0;
        }
        if (batch_append(d)) {
            Q.n++;
            return;
        }
    }
    gdl_glb_flush();
    stride = (size_t)d->layout->stride;
    for (s = 0; s < GDL_MAX_STAGES; s++)
        tex[s] = dev->texture[s], pal[s] = dev->palette[s];
    if (d->indices)
        submit(d->key, d->layout, d->u, D3D__RenderState, (const DWORD(*)[D3DTSS_MAX])D3D__TextureState, tex, pal,
               d->gl_mode, d->vertices, d->vertex_bytes, d->indices, d->nindices, 0);
    else
        submit(d->key, d->layout, d->u, D3D__RenderState, (const DWORD(*)[D3DTSS_MAX])D3D__TextureState, tex, pal,
               d->gl_mode, d->vertices + stride * (size_t)d->first, stride * (size_t)d->count, NULL, 0, d->count);
}

/* In game pixels: above 1x or widened, each takes the GL pixel at its
 * top-left corner. */
int gdl_glb_read_back(int x, int y, int w, int h, uint8_t *rgba)
{
    uint32_t *big, *out = (uint32_t *)rgba;
    int s = B.scale, bw, i, j;

    if (!B.ready)
        return -1;
    gdl_glb_flush();
    B.bound = 0;
    GLF(BindFramebuffer)(GL_READ_FRAMEBUFFER, resolved(B.fbo));
    if (s == 1 && B.vw == B.w) {
        GLF(ReadPixels)(x, y, w, h, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
        return 0;
    }
    bw = gx(x + w) - gx(x);
    big = (uint32_t *)malloc((size_t)bw * h * s * 4);
    if (!big)
        return -1;
    GLF(ReadPixels)(gx(x), y * s, bw, h * s, GL_RGBA, GL_UNSIGNED_BYTE, big);
    for (j = 0; j < h; j++)
        for (i = 0; i < w; i++)
            out[j * w + i] = big[(size_t)j * s * bw + (size_t)(gx(x + i) - gx(x))];
    free(big);
    return 0;
}

int gdl_gl_back_buffer_size(int *w, int *h)
{
    if (!B.ready)
        return 0;
    gdl_glb_flush(); /* the caller reads the back buffer next (GDL_SHOT) */
    B.bound = 0;
    GLF(BindFramebuffer)(GL_READ_FRAMEBUFFER, resolved(B.fbo));
    *w = B.vw * B.scale;
    *h = B.h * B.scale;
    return 1;
}
