/* Private to the gfx module: the port's D3D objects, the shadowed state and
 * the fixed-function shader key. The CPU parts (state key, program cache,
 * FVF math, primitive expansion, refcounts) never touch GL, so the tests
 * run them without a context. */
#ifndef GDL_D3D_INTERNAL_H
#define GDL_D3D_INTERNAL_H

#include "xdk/d3d8.h"

#include <stddef.h>
#include <stdint.h>

#define GDL_MAX_STAGES 4
/* Stage 0's textures one batch may hold (gl_d3d.c): slot 0 on unit 0, the
 * others on the units after the stages'; and the runs of draws it may
 * switch between them. */
#define GDL_TEX0_SLOTS 8
#define GDL_TEX0_RUNS 16
#define GDL_MAX_LIGHTS 8
#define GDL_MAX_LEVELS 13

/* ---- Objects: the Xbox header first, host fields after ---- */

typedef struct GdlTexture {
    D3DPixelContainer h;
    uint32_t fmt;
    int width, height, levels;
    int bpp, swizzled, compressed, paletted;
    uint8_t *mem;
    uint32_t level_off[GDL_MAX_LEVELS];
    uint32_t level_size[GDL_MAX_LEVELS];
    int level_w[GDL_MAX_LEVELS], level_h[GDL_MAX_LEVELS], level_pitch[GDL_MAX_LEVELS];
    struct GdlSurface *surfaces[GDL_MAX_LEVELS];
    /* GL side */
    unsigned gl_tex;
    int dirty;              /* bits changed since the last upload */
    const void *upload_pal; /* palette the last upload used */
    uint32_t upload_pal_ver;
    uint32_t samp_wrap_s, samp_wrap_t, samp_min, samp_mag, samp_aniso; /* last applied */
    int hd;                 /* uploaded from the HD texture pack (gl_d3d.c) */
    uint32_t hd_bytes;      /* what that upload holds on the GPU */
    int immut;              /* 1: its GL storage is immutable (an HD upload); 2: was, not again */
    int glyph_face;         /* 1-4: one of the game's A/B/X/Y pictures (button_glyphs.c) */
    uint32_t glyph_sig;     /* what it showed at that upload */
    uint32_t writes;        /* write locks so far (d3d_resource.c) */
    uint32_t ident_at;      /* writes + 1 when ident was taken, 0 never */
    uint64_t ident;         /* the top level's bits, hashed (d3d_interp.c) */
    /* GDL_INTERP_TEXCHECK (d3d_interp.c), the drawing thread's: the frame
     * a draw last sampled it, and its last upload's bits and palette. */
    uint32_t tc_frame;
    uint64_t tc_bits, tc_pal;
} GdlTexture;

typedef struct GdlSurface {
    D3DSurface h;
    GdlTexture *tex; /* level of a texture, or NULL for the device's own */
    int level;
    int width, height;
    uint32_t fmt;
} GdlSurface;

typedef struct GdlBuffer {
    D3DResource h;
    uint8_t *mem;
    uint32_t length;
    DWORD fvf;
} GdlBuffer;

typedef struct GdlPalette {
    D3DResource h;
    uint32_t colors[256]; /* D3DCOLOR, A8R8G8B8 */
    int count;
    uint32_t version; /* bumped on every lock */
    uint32_t ident_at; /* version + 1 when ident was taken, 0 never */
    uint64_t ident;    /* the colours, hashed (d3d_interp.c) */
} GdlPalette;

/* Common type of a resource. */
#define GDL_RES_TYPE(r) (((const D3DResource *)(r))->Common & D3DCOMMON_TYPE_MASK)

/* ---- Fixed-function shader key ---- */

typedef struct GdlStageKey {
    uint8_t colorop, colorarg0, colorarg1, colorarg2;
    uint8_t alphaop, alphaarg0, alphaarg1, alphaarg2;
    uint8_t resultarg, texcoord, texcomps, has_tex;
} GdlStageKey;

typedef struct GdlShaderKey {
    uint32_t fvf; /* position, normal, colors, texture count and sizes */
    uint8_t lighting, specular, colorvertex, normalize;
    uint8_t localviewer, nlights, diffuse_src, ambient_src;
    uint8_t specular_src, emissive_src, fog_mode, alpha_func; /* alpha_func: 0 = off, else 1 + GL func - 0x200 */
    uint8_t light_type[GDL_MAX_LIGHTS];
    GdlStageKey stage[GDL_MAX_STAGES];
    /* 1: stage 0 samples one of GDL_TEX0_SLOTS textures, by the vertex's
     * run (a batch across texture changes); 0 for every key the device
     * makes */
    uint8_t tex0_slots, pad_[3];
} GdlShaderKey;

/* Shadow state the key is built from (filled from D3D__RenderState and
 * D3D__TextureState plus the device's lights and textures). */
typedef struct GdlKeyInput {
    DWORD fvf;
    const DWORD *rs;                     /* D3DRS_MAX */
    const DWORD (*ts)[D3DTSS_MAX];       /* GDL_MAX_STAGES */
    int light_enabled[GDL_MAX_LIGHTS];
    DWORD light_type[GDL_MAX_LIGHTS];
    int has_texture[GDL_MAX_STAGES];
} GdlKeyInput;

void gdl_build_shader_key(const GdlKeyInput *in, GdlShaderKey *key);
uint32_t gdl_shader_key_hash(const GdlShaderKey *key);

/* Program cache: open-addressed table keyed by GdlShaderKey. `make` builds
 * a program for a new key (GL compile in the device, a counter in tests)
 * and returns its handle, 0 on failure (cached too, so a bad key fails
 * once). */
typedef struct GdlProgEntry {
    GdlShaderKey key;
    uint32_t hash;
    int used;
    void *prog;
} GdlProgEntry;

typedef struct GdlProgCache {
    GdlProgEntry *entries;
    int cap, count;
    uint64_t hits, misses;
} GdlProgCache;

typedef void *(*GdlProgMake)(const GdlShaderKey *key, void *user);
void *gdl_prog_cache_get(GdlProgCache *c, const GdlShaderKey *key, GdlProgMake make, void *user);
/* Calls `destroy` on every program and empties the cache. */
void gdl_prog_cache_clear(GdlProgCache *c, void (*destroy)(void *prog, void *user), void *user);

/* GLSL 330 sources for a key. Returns 0, or -1 if a buffer is too small. */
int gdl_gen_glsl(const GdlShaderKey *key, char *vs, size_t vs_size, char *fs, size_t fs_size);
#ifdef GDL_GLES
/* The GLSL ES version the shaders say: 320, or 300 on an ES 3.0 context
 * (the Android emulator on a Mac; gl.c sets it). */
extern int gdl_glsl_es_version;
#endif

/* ---- Vertex formats and primitives ---- */

typedef struct GdlFvfLayout {
    int stride;
    int pos_off, pos_comps; /* 3 for XYZ (and blend weights skipped), 4 for XYZRHW */
    int rhw;
    int normal_off;         /* -1 when absent, likewise below */
    int psize_off;
    int diffuse_off, specular_off;
    int ntex;
    int tex_off[8], tex_comps[8];
} GdlFvfLayout;

/* Fills the layout and returns the stride in bytes. */
int gdl_fvf_layout(DWORD fvf, GdlFvfLayout *out);
int gdl_fvf_stride(DWORD fvf);

/* GL primitive for an Xbox one, and the index list that turns quads, quad
 * strips and polygons into triangles. gdl_prim_expand writes up to
 * gdl_prim_expanded_count() indices into out (from `in` when non-NULL,
 * otherwise 0..count-1) and returns how many it wrote, or -1 for an
 * unknown type. Types GL has (points, lines, triangles) write nothing
 * and return 0: draw them directly with *gl_mode. */
int gdl_prim_gl_mode(DWORD prim, unsigned *gl_mode, int *needs_expand);
int gdl_prim_expanded_count(DWORD prim, int count);
int gdl_prim_expand(DWORD prim, int count, const uint32_t *in, uint32_t *out);

/* ---- Render-state shadow ---- */

/* The NV2A Kelvin method that SetRenderState_Simple was handed, mapped to
 * the render state it sets. -1 if unknown. */
int gdl_simple_method_state(DWORD method);
/* Puts D3D__RenderState and D3D__TextureState back to the device defaults. */
void gdl_state_reset_defaults(void);

/* ---- Resources ---- */

void gdl_resource_init(D3DResource *r, DWORD type);
void gdl_resource_destroy(D3DResource *r); /* frees by type */
void gdl_texture_destroy(GdlTexture *t);
GdlTexture *gdl_texture_create(UINT w, UINT h, UINT levels, DWORD usage, uint32_t fmt);
int gdl_texture_level_pitch(uint32_t fmt, int w, int h, uint32_t size);

/* Counters for tests. */
extern int gdl_d3d_live_resources;

/* ---- Device (d3d_device.c) ---- */

struct D3DDevice {
    ULONG refs;
    int created;
    D3DPRESENT_PARAMETERS pp;
    GdlSurface *backbuffer, *depth;
    D3DVIEWPORT8 viewport;
    D3DMATRIX transform[D3DTS_MAX];
    D3DLIGHT8 light[GDL_MAX_LIGHTS];
    int light_enabled[GDL_MAX_LIGHTS];
    D3DMATERIAL8 material;
    GdlBuffer *stream;
    UINT stream_stride;
    DWORD fvf;
    GdlBuffer *indices;
    UINT base_vertex;
    GdlTexture *texture[GDL_MAX_STAGES];
    GdlPalette *palette[GDL_MAX_STAGES];
    int overlay_enabled;
    uint64_t draws, swaps;
    unsigned gen; /* bumped when the viewport, a transform, light or the material changes */
};

struct D3DDevice *gdl_d3d_device(void);

/* Per-draw uniforms, computed on the CPU from the device and the shadow. */
typedef struct GdlUniforms {
    float mvp[16], mv[16];
    float rhw[4], rhwz[4], fog[4], fogcolor[4];
    float tfactor[4], alpharef;
    float mat_d[4], mat_a[4], mat_s[4], mat_e[4], ambient[4], power;
    float lpos[8][4], ldir[8][4], ldif[8][4], lspc[8][4], lamb[8][4], latt[8][4], lspot[8][4];
} GdlUniforms;

void gdl_color_to_vec4(D3DCOLOR c, float out[4]);
void gdl_mat_mul(const D3DMATRIX *a, const D3DMATRIX *b, D3DMATRIX *out);

/* ---- GL backend (src/platform/gl/gl_d3d.c); every call is a no-op
 * without a GL context ---- */

/* Whose the draws are: the object of the game's they are pieces of, rigid,
 * placed by one matrix (gdl_draw_owner). The in-between picture moves its
 * vertices by it (d3d_interp.c). Matrices take a column (x, y, z, 1). */
#define GDL_FLAT (~(uint64_t)0)
#define GDL_PARTICLE (GDL_FLAT - 1)
#define GDL_LOOSE(model) ((model) >= GDL_PARTICLE) /* either: matched by its id, corner by corner */
typedef struct GdlOwner {
    uint64_t id, parent, model; /* the object, the joint it is on, its shape; GDL_FLAT: on the screen, only id counts;
                               * GDL_PARTICLE: world doesn't */
    float world[3][4];        /* the object's place in the world */
    float cam[3][4];          /* from the world to the positions drawn */
    uint64_t through;         /* drawn with the see-through things (gdl_draw_through) */
} GdlOwner;

/* A joint: something objects are on (gdl_draw_joint). */
typedef struct GdlJoint {
    uint64_t id, parent;
    float on_parent[3][4];
    uint64_t left; /* not 0: no joint, but an object of this shape that is there still and that the view
                    * left behind since the last frame (gdl_draw_left); on_parent: its place in the world.
                    * GDL_PARTICLE: a particle that lives on but wasn't drawn; only id counts */
    uint64_t before; /* the draw it was told of before (d3d_interp.c fills it in) */
} GdlJoint;

typedef struct GdlDraw {
    const GdlOwner *owner;   /* or NULL */
    const GdlJoint *joints;  /* told since the draw before */
    int njoints;
    const GdlShaderKey *key;
    const GdlFvfLayout *layout;
    const GdlUniforms *u;
    const uint8_t *vertices; /* first vertex the indices count from */
    uint32_t vertex_bytes;
    unsigned gl_mode;
    int first, count;        /* non-indexed */
    const uint32_t *indices; /* or NULL */
    int nindices;
    int same_as_last;        /* key, uniforms, state, textures as the draw before */
    int same_but_cull;       /* the same, except perhaps CULLMODE */
} GdlDraw;

int gdl_glb_available(void);
int gdl_glb_device_init(int width, int height);
void gdl_glb_device_shutdown(void);
void gdl_glb_viewport(const D3DVIEWPORT8 *vp);
void gdl_glb_clear(DWORD count, const D3DRECT *rects, DWORD flags, D3DCOLOR color, float z, DWORD stencil);
void gdl_glb_draw(const GdlDraw *d);
/* Draws what gdl_glb_draw has batched. Anything that changes or reads
 * what batched draws use (the picture, viewport, a texture or palette's
 * contents, a resource's life) calls it first. */
void gdl_glb_flush(void);
/* At the end, after the render thread (rt.c's gdl_rt_stop): the HD pack's
 * read-ahead helper joined. */
void gdl_glb_stop(void);
/* Running totals: draws from the game, draws sent to GL, and the
 * performance-counter ticks spent in GL submits. */
void gdl_glb_counts(uint64_t *game, uint64_t *gl, uint64_t *ticks);
/* Prints draw counts and the time in GL submits to stderr. */
void gdl_glb_report(void);
void gdl_glb_texture_free(GdlTexture *t);
/* The video overlay: level 0 of t shown over the frame from src (its
 * texels) at dst (the game's 640x480), copied now; NULL turns it off. */
void gdl_glb_overlay(const GdlTexture *t, const RECT *src, const RECT *dst);
/* Reads the back buffer, bottom row first, as RGBA bytes (tests). */
int gdl_glb_read_back(int x, int y, int w, int h, uint8_t *rgba);
/* GDL_ASPECT: game x over drawn x (1 at 4:3). Clip-space x is multiplied by
 * it, so a wider back buffer shows more scene, not a stretched one. */
float gdl_glb_x_squeeze(void);
extern int gdl_glb_program_count;
/* GDL_INTERPOLATE: draws and clears go to the in-between frame's
 * framebuffer (1) or the back buffer (0); -1 if that can't be made. */
int gdl_glb_set_target(int interp);

/* The state a draw is made under: the device's own (gdl_state_now), or a
 * copy of it (the render thread's, an interpolated frame's). */
typedef struct GdlStateView {
    const DWORD *rs;                /* D3DRS_MAX */
    const DWORD *ts;                /* GDL_MAX_STAGES * D3DTSS_MAX */
    GdlTexture *const *tex;         /* GDL_MAX_STAGES */
    GdlPalette *const *pal;         /* GDL_MAX_STAGES */
    const D3DVIEWPORT8 *vp;
} GdlStateView;
void gdl_state_now(GdlStateView *sv);
/* gdl_glb_draw and gdl_glb_clear in the given state and viewport, not the
 * device's: on the thread that draws (interpolation). */
void gdl_glb_draw_in(const GdlDraw *d, const GdlStateView *sv);
void gdl_glb_clear_in(const D3DVIEWPORT8 *vp, DWORD count, const D3DRECT *rects, DWORD flags, D3DCOLOR color,
                      float z, DWORD stencil);

/* ---- Frame interpolation (d3d_interp.c) ---- */

int gdl_interp_on(void);
/* Recording: each draw as gdl_glb_draw gets it (`same`: in the state of the
 * draw before, as draw_common found), and clears, in the state given. With
 * GDL_RENDER_THREAD the render thread records, from its copies. */
void gdl_interp_record_draw(const GdlDraw *d, int same, const GdlStateView *sv);
void gdl_interp_record_clear(const D3DVIEWPORT8 *vp, DWORD count, const D3DRECT *rects, DWORD flags,
                             D3DCOLOR color, float z, DWORD stencil);
/* A texture or palette is being freed. */
void gdl_interp_forget(const void *res);
/* At a frame end: 1 if the in-between frame was drawn (into the target
 * gdl_glb_set_target(1) selects); then recording starts on the next frame.
 * ok = 0 makes none. */
int gdl_interp_frame_end(int ok, const D3DVIEWPORT8 *now_vp);
/* Forgets both recorded frames (the back buffer changed size). */
void gdl_interp_reset(void);
void gdl_interp_report(void);
void gdl_interp_report_period(void); /* GDL_FRAME_STATS=2 */
void gdl_interp_stop(void);          /* at the end: its helper thread joined (rt.c) */
/* GDL_INTERP_TEXCHECK=1, on the drawing thread: a draw sampled t (bound
 * it, after any upload), and t is uploaded again. -1 until read, then 0
 * or 1. */
extern int gdl_interp_tc;
void gdl_interp_tc_bound(GdlTexture *t);
void gdl_interp_tc_upload(GdlTexture *t, const GdlPalette *pal);

/* ---- Button glyphs (button_glyphs.c) ---- */

/* Whether the face-button pictures show the Switch's buttons
 * ([controller] glyphs); _set overrides the setting, for tests. */
int gdl_button_glyphs_on(void);
void gdl_button_glyphs_set(int on);
/* Which Xbox face button (0-3: A B X Y) a texture's picture is, given its
 * decoded level 0, or -1 for any other texture. */
int gdl_button_glyph_face(const GdlTexture *t, const uint32_t *decoded);
/* The same by colour alone: green A, red B, blue X, yellow Y, else -1. */
int gdl_button_glyph_face_by_colour(const uint32_t *decoded32x32);
/* The Switch button in that face's place, w x h for mip level l, as RGBA
 * bytes; _pixels is the 32 x 32 level 0. */
void gdl_button_glyph_level(int face, int level, int w, int h, uint32_t *out);
const uint32_t *gdl_button_glyph_pixels(int face);
/* Remapped buttons (gdl_buttons.h): whether the face's picture is drawn
 * here rather than the game's (the Switch's glyphs, or a remap), and a
 * number for what it shows, which changes when a remap does, so the
 * texture is uploaded again. _keep holds the game's own decoded picture of
 * the face, for a remap that puts that Xbox button elsewhere. */
int gdl_button_glyph_swapped(int face);
uint32_t gdl_button_glyph_sig(int face);
void gdl_button_glyph_keep(int face, const uint32_t *decoded32x32);
/* 1 if (x, y), in a 32 x 32 box, is within half of a stroke of the letter
 * c (A B X Y Z L R + -) as the glyphs draw it. */
int gdl_button_letter_hit(char c, float x, float y, float half);

/* ---- The controller picture (controller_picture.c) ---- */

/* Which piece (0-2) of the Options controller picture a texture is, or -1.
 * The picture is three textures, CONTROLER_1 to _3 in the game's data. */
int gdl_controller_piece(const GdlTexture *t);
/* The piece as the Switch's Pro Controller, w x h for mip level l, as RGBA
 * bytes. Level 0 takes the game's own decoded piece in out, keeps its
 * leader lines and replaces it; the other levels come from that level 0. */
void gdl_controller_piece_level(int piece, int level, int w, int h, uint32_t *out);

#endif /* GDL_D3D_INTERNAL_H */
