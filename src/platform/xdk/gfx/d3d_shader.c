/* GLSL 330 generator for the fixed-function pipeline: one program per
 * GdlShaderKey (d3d_internal.h). Pure text; the GL backend compiles it.
 * With GDL_GLES (Android) the same programs as GLSL ES 3.20, whose only
 * differences here are the version line and the default precisions.
 *
 * Attributes: 0 position, 1 normal, 2 diffuse, 3 specular, 4-7 texture
 * coordinate sets 0-3. D3DCOLOR is B,G,R,A in memory, so colors are read as
 * normalized bytes and swizzled.
 */
#include "d3d_internal.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

typedef struct Buf {
    char *p;
    size_t size, len;
    int overflow;
} Buf;

static void put(Buf *b, const char *fmt, ...)
{
    va_list ap;
    int n;

    if (b->overflow)
        return;
    va_start(ap, fmt);
    n = vsnprintf(b->p + b->len, b->size - b->len, fmt, ap);
    va_end(ap);
    if (n < 0 || (size_t)n >= b->size - b->len) {
        b->overflow = 1;
        return;
    }
    b->len += (size_t)n;
}

/* The version line, and with GDL_GLES full precision throughout: the
 * fragment shader has no default float precision there, and lowp or
 * mediump samplers and ints may round what the desktop computes exactly. */
#ifdef GDL_GLES
int gdl_glsl_es_version = 320;
#endif

static void head(Buf *b)
{
#ifdef GDL_GLES
    put(b, "#version %d es\nprecision", gdl_glsl_es_version);
    put(b, " highp float;\nprecision highp int;\nprecision highp sampler2D;\n");
#else
    put(b, "#version 330 core\n");
#endif
}

static const char *material_src(int src, const char *material)
{
    /* D3DMCS_MATERIAL, COLOR1 (vertex diffuse), COLOR2 (vertex specular) */
    return src == D3DMCS_COLOR1 ? "dif" : src == D3DMCS_COLOR2 ? "spc" : material;
}

static void gen_vs(Buf *b, const GdlShaderKey *k)
{
    GdlFvfLayout lay;
    int i, ntex;

    gdl_fvf_layout(k->fvf, &lay);
    ntex = lay.ntex < 4 ? lay.ntex : 4;
    head(b);
    put(b, "layout(location=0) in vec4 a_pos;\n");
    if (lay.normal_off >= 0)
        put(b, "layout(location=1) in vec3 a_nrm;\n");
    if (lay.diffuse_off >= 0)
        put(b, "layout(location=2) in vec4 a_dif;\n");
    if (lay.specular_off >= 0)
        put(b, "layout(location=3) in vec4 a_spc;\n");
    for (i = 0; i < ntex; i++)
        put(b, "layout(location=%d) in vec4 a_t%d;\n", 4 + i, i);
    put(b, "uniform mat4 u_mvp, u_mv;\nuniform vec4 u_rhw, u_rhwz, u_fog;\n");
    put(b, "uniform vec4 u_mat_d, u_mat_a, u_mat_s, u_mat_e, u_ambient;\nuniform float u_power;\n");
    if (k->nlights)
        put(b, "uniform vec4 u_lpos[8], u_ldir[8], u_ldif[8], u_lspc[8], u_lamb[8], u_latt[8], u_lspot[8];\n");
    put(b, "out vec4 v_dif, v_spc;\nout float v_fog;\n");
    for (i = 0; i < ntex; i++)
        put(b, "out vec4 v_t%d;\n", i);
    if (k->tex0_slots)
        put(b, "uniform int u_vbase;\nuniform int u_rstart[%d], u_rslot[%d];\nflat out int v_slot;\n", GDL_TEX0_RUNS,
            GDL_TEX0_RUNS);
    put(b, "void main() {\n");
    if (k->tex0_slots) {
        /* the run this vertex's draw is in, and its texture's slot */
        put(b, "  int vid = gl_VertexID - u_vbase;\n  v_slot = u_rslot[0];\n");
        put(b, "  for (int i = 1; i < %d; i++)\n    if (vid >= u_rstart[i]) v_slot = u_rslot[i];\n", GDL_TEX0_RUNS);
    }
    put(b, "  vec4 dif = %s;\n", lay.diffuse_off >= 0 ? "a_dif.zyxw" : "vec4(1.0)");
    put(b, "  vec4 spc = %s;\n", lay.specular_off >= 0 ? "a_spc.zyxw" : "vec4(0.0)");
    put(b, "  vec3 ep = vec3(0.0);\n");
    if (lay.rhw) {
        /* Screen-space vertices: x, y in pixels of the render target, z in
         * the depth buffer's range (u_rhwz.x = 1 / its maximum), w = 1/rhw. */
        put(b, "  float w = a_pos.w != 0.0 ? 1.0 / a_pos.w : 1.0;\n");
        put(b, "  vec2 ndc = vec2((a_pos.x - u_rhw.x) * u_rhw.z - 1.0, 1.0 - (a_pos.y - u_rhw.y) * u_rhw.w);\n");
        put(b, "  float z = (a_pos.z * u_rhwz.x - u_rhwz.y) * u_rhwz.z * 2.0 - 1.0;\n");
        put(b, "  gl_Position = vec4(ndc * w, z * w, w);\n  ep.z = w;\n");
    } else {
        put(b, "  vec4 p = vec4(a_pos.xyz, 1.0);\n  gl_Position = u_mvp * p;\n");
        /* D3D clip z is 0..w, GL's is -w..w. */
        put(b, "  gl_Position.z = 2.0 * gl_Position.z - gl_Position.w;\n  ep = (u_mv * p).xyz;\n");
    }
    if (k->lighting) {
        put(b, "  vec4 md = %s, ma = %s, ms = %s, me = %s;\n", material_src(k->diffuse_src, "u_mat_d"),
            material_src(k->ambient_src, "u_mat_a"), material_src(k->specular_src, "u_mat_s"),
            material_src(k->emissive_src, "u_mat_e"));
        if (lay.normal_off >= 0) {
            put(b, "  vec3 N = mat3(u_mv) * a_nrm;\n");
            if (k->normalize)
                put(b, "  N = normalize(N);\n");
        } else {
            put(b, "  vec3 N = vec3(0.0);\n");
        }
        put(b, "  vec3 accA = vec3(0.0), accD = vec3(0.0), accS = vec3(0.0);\n");
        put(b, "  vec3 V = %s;\n", k->localviewer ? "normalize(-ep)" : "vec3(0.0, 0.0, -1.0)");
        for (i = 0; i < k->nlights; i++) {
            put(b, "  {\n    vec3 L; float att = 1.0;\n");
            if (k->light_type[i] == D3DLIGHT_DIRECTIONAL) {
                put(b, "    L = -u_ldir[%d].xyz;\n", i);
            } else {
                put(b, "    vec3 d = u_lpos[%d].xyz - ep; float dist = length(d); L = d / max(dist, 1e-6);\n", i);
                put(b, "    att = dist > u_lpos[%d].w ? 0.0 : 1.0 / max(u_latt[%d].x + u_latt[%d].y * dist + "
                       "u_latt[%d].z * dist * dist, 1e-6);\n", i, i, i, i);
                if (k->light_type[i] == D3DLIGHT_SPOT)
                    put(b, "    float rho = dot(-L, u_ldir[%d].xyz);\n"
                           "    att *= rho > u_lspot[%d].x ? 1.0 : rho <= u_lspot[%d].y ? 0.0 : "
                           "pow((rho - u_lspot[%d].y) / max(u_lspot[%d].x - u_lspot[%d].y, 1e-6), u_ldir[%d].w);\n",
                        i, i, i, i, i, i, i);
            }
            put(b, "    float nl = max(dot(N, L), 0.0);\n");
            put(b, "    accA += u_lamb[%d].rgb * att;\n    accD += u_ldif[%d].rgb * nl * att;\n", i, i);
            if (k->specular)
                put(b, "    if (nl > 0.0) accS += u_lspc[%d].rgb * pow(max(dot(N, normalize(L + V)), 0.0), "
                       "u_power) * att;\n", i);
            put(b, "  }\n");
        }
        put(b, "  dif = vec4(me.rgb + ma.rgb * (u_ambient.rgb + accA) + md.rgb * accD, md.a);\n");
        put(b, "  spc = vec4(ms.rgb * accS, spc.a);\n");
    }
    put(b, "  v_dif = clamp(dif, 0.0, 1.0);\n  v_spc = clamp(spc, 0.0, 1.0);\n");
    switch (k->fog_mode) {
    case 0: put(b, "  v_fog = 1.0;\n"); break;
    case 1 + D3DFOG_NONE: put(b, "  v_fog = spc.a;\n"); break; /* vertex fog in specular alpha */
    case 1 + D3DFOG_EXP: put(b, "  v_fog = exp(-u_fog.z * abs(ep.z));\n"); break;
    case 1 + D3DFOG_EXP2: put(b, "  v_fog = exp(-pow(u_fog.z * abs(ep.z), 2.0));\n"); break;
    default:
        put(b, "  v_fog = clamp((u_fog.y - abs(ep.z)) / max(u_fog.y - u_fog.x, 1e-6), 0.0, 1.0);\n");
        break;
    }
    for (i = 0; i < ntex; i++)
        put(b, "  v_t%d = a_t%d;\n", i, i);
    put(b, "}\n");
}

/* An argument as a vec4 expression. */
static void arg_expr(char *out, size_t n, int a, int stage)
{
    const char *src;
    char t[16];

    switch (a & D3DTA_SELECTMASK) {
    case D3DTA_DIFFUSE: src = "v_dif"; break;
    case D3DTA_CURRENT: src = "cur"; break;
    case D3DTA_TEXTURE:
        snprintf(t, sizeof(t), "t%d", stage);
        src = t;
        break;
    case D3DTA_TFACTOR: src = "u_tfactor"; break;
    case D3DTA_SPECULAR: src = "v_spc"; break;
    case D3DTA_TEMP: src = "tmp"; break;
    default: src = "vec4(1.0)"; break;
    }
    if (a & D3DTA_ALPHAREPLICATE) {
        if (a & D3DTA_COMPLEMENT)
            snprintf(out, n, "vec4(1.0 - %s.a)", src);
        else
            snprintf(out, n, "vec4(%s.a)", src);
    } else if (a & D3DTA_COMPLEMENT) {
        snprintf(out, n, "(vec4(1.0) - %s)", src);
    } else {
        snprintf(out, n, "%s", src);
    }
}

/* The op as an expression of a0, a1, a2 with swizzle `c` (".rgb" or ".a"). */
static void op_expr(Buf *b, int op, const char *c, int stage, int alpha)
{
    switch (op) {
    case D3DTOP_SELECTARG2: put(b, "a2%s", c); break;
    case D3DTOP_MODULATE: put(b, "a1%s * a2%s", c, c); break;
    case D3DTOP_MODULATE2X: put(b, "a1%s * a2%s * 2.0", c, c); break;
    case D3DTOP_MODULATE4X: put(b, "a1%s * a2%s * 4.0", c, c); break;
    case D3DTOP_ADD: put(b, "a1%s + a2%s", c, c); break;
    case D3DTOP_ADDSIGNED: put(b, "a1%s + a2%s - 0.5", c, c); break;
    case D3DTOP_ADDSIGNED2X: put(b, "(a1%s + a2%s - 0.5) * 2.0", c, c); break;
    case D3DTOP_SUBTRACT: put(b, "a1%s - a2%s", c, c); break;
    case D3DTOP_ADDSMOOTH: put(b, "a1%s + a2%s - a1%s * a2%s", c, c, c, c); break;
    case D3DTOP_BLENDDIFFUSEALPHA: put(b, "mix(a2%s, a1%s, v_dif.a)", c, c); break;
    case D3DTOP_BLENDTEXTUREALPHA: put(b, "mix(a2%s, a1%s, t%d.a)", c, c, stage); break;
    case D3DTOP_BLENDFACTORALPHA: put(b, "mix(a2%s, a1%s, u_tfactor.a)", c, c); break;
    case D3DTOP_BLENDTEXTUREALPHAPM: put(b, "a1%s + a2%s * (1.0 - t%d.a)", c, c, stage); break;
    case D3DTOP_BLENDCURRENTALPHA: put(b, "mix(a2%s, a1%s, cur.a)", c, c); break;
    case D3DTOP_MODULATEALPHA_ADDCOLOR:
        if (alpha) put(b, "a1.a"); else put(b, "a1.rgb + a1.a * a2.rgb");
        break;
    case D3DTOP_MODULATECOLOR_ADDALPHA:
        if (alpha) put(b, "a1.a"); else put(b, "a1.rgb * a2.rgb + a1.a");
        break;
    case D3DTOP_MODULATEINVALPHA_ADDCOLOR:
        if (alpha) put(b, "a1.a"); else put(b, "(1.0 - a1.a) * a2.rgb + a1.rgb");
        break;
    case D3DTOP_MODULATEINVCOLOR_ADDALPHA:
        if (alpha) put(b, "a1.a"); else put(b, "(vec3(1.0) - a1.rgb) * a2.rgb + a1.a");
        break;
    case D3DTOP_DOTPRODUCT3:
        if (alpha) put(b, "4.0 * dot(a1.rgb - 0.5, a2.rgb - 0.5)");
        else put(b, "vec3(4.0 * dot(a1.rgb - 0.5, a2.rgb - 0.5))");
        break;
    case D3DTOP_MULTIPLYADD: put(b, "a0%s + a1%s * a2%s", c, c, c); break;
    case D3DTOP_LERP: put(b, "mix(a2%s, a1%s, a0%s)", c, c, c); break;
    default: put(b, "a1%s", c); break; /* SELECTARG1, PREMODULATE and bump ops for now */
    }
}

static void gen_fs(Buf *b, const GdlShaderKey *k)
{
    GdlFvfLayout lay;
    int i, s, ntex;
    char e0[48], e1[48], e2[48];
    static const char *const funcs[8] = {"false", "<", "==", "<=", ">", "!=", ">=", "true"};

    gdl_fvf_layout(k->fvf, &lay);
    ntex = lay.ntex < 4 ? lay.ntex : 4;
    head(b);
    put(b, "in vec4 v_dif, v_spc;\nin float v_fog;\n");
    for (i = 0; i < ntex; i++)
        put(b, "in vec4 v_t%d;\n", i);
    put(b, "uniform vec4 u_tfactor, u_fogcolor;\nuniform float u_alpharef;\n");
    for (s = 0; s < GDL_MAX_STAGES; s++)
        if (k->stage[s].has_tex)
            put(b, "uniform sampler2D u_tex%d;\n", s);
    if (k->tex0_slots) {
        put(b, "flat in int v_slot;\n");
        for (i = 1; i < GDL_TEX0_SLOTS; i++)
            put(b, "uniform sampler2D u_tex0s%d;\n", i);
    }
    put(b, "out vec4 o_color;\nvoid main() {\n  vec4 cur = v_dif, tmp = vec4(0.0), a0, a1, a2, r;\n");
    for (s = 0; s < GDL_MAX_STAGES; s++) {
        const GdlStageKey *st = &k->stage[s];
        if (!st->colorop)
            break;
        if (st->has_tex && s == 0 && k->tex0_slots) {
            /* derivatives outside the branches: the slot can differ
             * between neighbouring pixels, and the mip choice must not */
            put(b, "  vec2 uv0 = v_t%d.xy, gx0 = dFdx(uv0), gy0 = dFdy(uv0);\n  vec4 t0;\n", st->texcoord);
            put(b, "  if (v_slot == 0) t0 = textureGrad(u_tex0, uv0, gx0, gy0);\n");
            for (i = 1; i < GDL_TEX0_SLOTS; i++)
                put(b, "  else if (v_slot == %d) t0 = textureGrad(u_tex0s%d, uv0, gx0, gy0);\n", i, i);
            put(b, "  else t0 = vec4(1.0);\n");
        } else if (st->has_tex)
            put(b, "  vec4 t%d = texture(u_tex%d, v_t%d.xy);\n", s, s, st->texcoord);
        else
            put(b, "  vec4 t%d = vec4(1.0);\n", s);
        arg_expr(e0, sizeof(e0), st->colorarg0, s);
        arg_expr(e1, sizeof(e1), st->colorarg1, s);
        arg_expr(e2, sizeof(e2), st->colorarg2, s);
        put(b, "  a0 = %s; a1 = %s; a2 = %s;\n  r.rgb = ", e0, e1, e2);
        op_expr(b, st->colorop, ".rgb", s, 0);
        put(b, ";\n");
        if (st->alphaop && st->alphaop != D3DTOP_DISABLE) {
            arg_expr(e0, sizeof(e0), st->alphaarg0, s);
            arg_expr(e1, sizeof(e1), st->alphaarg1, s);
            arg_expr(e2, sizeof(e2), st->alphaarg2, s);
            put(b, "  a0 = %s; a1 = %s; a2 = %s;\n  r.a = ", e0, e1, e2);
            op_expr(b, st->alphaop, ".a", s, 1);
            put(b, ";\n");
        } else {
            put(b, "  r.a = cur.a;\n");
        }
        put(b, "  %s = clamp(r, 0.0, 1.0);\n", st->resultarg == D3DTA_TEMP ? "tmp" : "cur");
    }
    if (k->specular)
        put(b, "  cur.rgb = clamp(cur.rgb + v_spc.rgb, 0.0, 1.0);\n");
    if (k->fog_mode)
        put(b, "  cur.rgb = mix(u_fogcolor.rgb, cur.rgb, clamp(v_fog, 0.0, 1.0));\n");
    if (k->alpha_func) {
        /* The NV2A compares 8-bit alpha against the 8-bit reference. */
        put(b, "  float aq = floor(cur.a * 255.0 + 0.5);\n");
        if (k->alpha_func == 1)
            put(b, "  discard;\n");
        else
            put(b, "  if (!(aq %s u_alpharef)) discard;\n", funcs[k->alpha_func - 1]);
    }
    put(b, "  o_color = cur;\n}\n");
}

int gdl_gen_glsl(const GdlShaderKey *key, char *vs, size_t vs_size, char *fs, size_t fs_size)
{
    Buf a = {vs, vs_size, 0, 0}, b = {fs, fs_size, 0, 0};

    if (vs_size)
        vs[0] = 0;
    if (fs_size)
        fs[0] = 0;
    gen_vs(&a, key);
    gen_fs(&b, key);
    return a.overflow || b.overflow ? -1 : 0;
}
